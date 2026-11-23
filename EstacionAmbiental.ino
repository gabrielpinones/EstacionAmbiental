/*
 * =============================================================================
 *  Proyecto 4 · Estación ambiental de sala de clases u oficina
 *  Internet de las Cosas · DISC · Universidad Católica del Norte
 * -----------------------------------------------------------------------------
 *  Mide temperatura (NTC), iluminación (LDR) y ruido sostenido (micrófono),
 *  calcula un índice de confort (0-100) y lo muestra en matriz 8x8 HT16K33,
 *  semáforo (o RGB 6812), display TM1650, panel web local y ThingsBoard (MQTT).
 *
 *  Arquitectura en capas (dominio (puro) <- drivers <- servicios <- app):
 *    src/config.h, src/tipos.h  constantes, pines y tipos compartidos
 *    src/dominio/               núcleo puro C++17 sin dependencias de hardware
 *                               (confort, umbrales, alarmas, historial, termistor, fecha, display)
 *    src/drivers/               I2C, HT16K33, TM1650, DS1307, sensores y actuadores
 *                               (usan dominio: segmentos, BCD, promedio móvil, termistor)
 *    src/servicios/             NVS, comandos, WiFi, reloj NTP/RTC, HTTP, MQTT y RPC
 *                               (usan drivers y dominio)
 *    EstacionAmbiental.ino      app: setup(), loop() y orquestación general
 *
 *  Concurrencia:
 *    Núcleo 1 (loop): sensores, lógica, salidas, botón, reloj y panel HTTP.
 *      Es el único dueño del estado mutable.
 *    Núcleo 0 (tareaMqtt): conexión y envíos MQTT. Se comunica con loop()
 *      mediante colas FIFO FreeRTOS (colaNormal, colaUrgente y colaRpc).
 *
 *  Conexiones (placa de expansión: S = señal, V = alimentación, G = GND)
 *    I2C SDA 21 / SCL 22 ... HT16K33 (0x70), TM1650 (0x24, 0x34-0x37), DS1307 (0x68)
 *    GPIO 36 ............... NTC MF52AT (analógico, ADC1, 3,3 V)
 *    GPIO 34 ............... fotorresistencia (analógico, ADC1, 3,3 V)
 *    GPIO 35 ............... sensor de sonido (salida analógica, ADC1, 3,3 V)
 *    GPIO 32 ............... pulsador (INPUT_PULLUP)
 *    GPIO 25 / 26 / 27 ..... semáforo rojo / amarillo / verde
 *    GPIO 27 ............... DIN del módulo RGB 6812 (si USAR_RGB_6812 = 1)
 *    GPIO 13 ............... buzzer activo
 *    Los sensores analógicos usan ADC1 (ADC2 no opera con WiFi) a 3,3 V; el DS1307 usa 5 V.
 * =============================================================================
 */

#include <Arduino.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>

#include "src/config.h"
#include "src/tipos.h"
#include "src/dominio/alarmas.h"
#include "src/dominio/confort.h"
#include "src/dominio/formato_display.h"
#include "src/dominio/historial.h"
#include "src/dominio/temporizador.h"
#include "src/drivers/actuadores.h"
#include "src/drivers/display_tm1650.h"
#include "src/drivers/i2c_bus.h"
#include "src/drivers/matriz_ht16k33.h"
#include "src/drivers/sensores.h"
#include "src/servicios/comandos.h"
#include "src/servicios/json_estado.h"
#include "src/servicios/mqtt_servicio.h"
#include "src/servicios/red.h"
#include "src/servicios/reloj.h"
#include "src/servicios/web_servicio.h"

static Mediciones    med          = {NAN, 0, 0, 0, 0, ACEPTABLE};
static bool          hayMedicion  = false;
static EstadoConfort estadoIndice = ACEPTABLE;
static uint32_t tMedir = 0, tHistorial = 0, tTelemetria = 0, tDisplay = 0, tLog = 0;

static void medir(uint32_t ahora) {
  const bool primeraMedicion = !hayMedicion;
  const Umbrales& u          = comandosUmbrales();

  med.temperatura = sensorTemperatura();
  med.luz         = sensorLuz();
  med.ruido       = sonidoPromedio();
  med.ruidoInst   = sonidoPicoYReiniciar();
  med.indice      = calcularIndice(med, u);
  hayMedicion     = true;

  const uint8_t cambios = alarmasEvaluar(med, u, sonidoListo(), ahora);
  comandosTrasEvaluarAlarmas();

  // El estado se recalcula antes de publicar para que los mensajes de alarma lo incluyan.
  estadoIndice = estadoConHisteresis(med.indice, estadoIndice);
  const EstadoConfort nuevo = estadoConAlarmas(estadoIndice, alarmasHayActiva());
  if (primeraMedicion || nuevo != med.estado) {
    med.estado = nuevo;
    matrizMostrarCara(nuevo);
    semaforoMostrar(nuevo);
  }

  if (cambios != 0) {
    // ThingsBoard indexa por ts y dos mensajes del mismo milisegundo se pisaban;
    // todos los cambios de este ciclo se envían en un único mensaje urgente.
    char eventos[EVENTO_MAX];
    eventos[0] = '\0';
    size_t pos = 0;

    for (uint8_t i = 0; i < AL_TOTAL; ++i) {
      if ((cambios & static_cast<uint8_t>(1u << i)) == 0) continue;
      const Alarma& a = alarma(i);
      char uno[48];
      snprintf(uno, sizeof uno, "%s_%s", a.evento, a.activa ? "activa" : "normal");
      Serial.printf("ALARMA %s\n", uno);

      if (pos < sizeof(eventos) - 1) {
        const size_t restante = sizeof(eventos) - pos;
        const int escritos    = snprintf(eventos + pos, restante, "%s%s",
                                         (pos > 0) ? "," : "", uno);
        if (escritos > 0) {
          const size_t n = static_cast<size_t>(escritos);
          pos += (n < restante) ? n : (restante - 1);
        }
      }
    }
    if (eventos[0] != '\0') {
      mqttPublicarTelemetria(med, eventos, true);
    }
  }
}

static void actualizarDisplay(uint32_t ahora) {
  char txt[12];
  struct tm hora = {};
  const bool punto = ((ahora / T_PARPADEO_PUNTO_MS) % 2u) == 0u;
  formatearDisplay(txt, sizeof txt, comandosDisplay(), med, hayMedicion,
                   relojHoraLocal(hora) ? &hora : nullptr, punto);
  displayMostrarTexto(txt);
}

static void imprimirResumen() {
  char tmp[16];
  Serial.printf("T=%s C  Luz=%d %%  Ruido=%d %% (pico %d)  Indice=%d %s  WiFi=%d MQTT=%d\n",
                jsonNumero(med.temperatura, tmp, sizeof tmp), med.luz, med.ruido, med.ruidoInst,
                med.indice, NOMBRE_ESTADO[med.estado],
                static_cast<int>(redConectada()), static_cast<int>(mqttConectado()));
}

void setup() {
  Serial.begin(115200);
  Serial.println("\nEstacion ambiental del aula");

  i2cIniciar();
  Serial.printf("I2C: HT16K33 %s, TM1650 %s, DS1307 %s\n",
                i2cPresente(DIR_HT16K33) ? "ok" : "NO",
                i2cPresente(DIR_TM1650_CTRL) ? "ok" : "NO",
                i2cPresente(DIR_DS1307) ? "ok" : "NO");
  matrizIniciar();
  displayIniciar();
  displayMostrarTexto("----");
  actuadoresIniciar();
  matrizMostrarCara(ACEPTABLE);
  semaforoMostrar(ACEPTABLE);
  sensoresIniciar();

  comandosIniciar(mqttPublicarAtributos);
  // redIniciar() debe ejecutarse antes que relojIniciar(): configTzTime necesita WiFi.mode().
  redIniciar();
  relojIniciar();
  webIniciar(&med, &hayMedicion);
  if (!mqttIniciar()) {
    Serial.println("MQTT: no se pudo iniciar el servicio; el panel local sigue funcionando");
  }
  alarmasIniciar(millis());
}

void loop() {
  const uint32_t ahora = millis();

  sonidoMuestrear(ahora);
  const EventoBoton ev = botonLeer(ahora);
  if (ev == BOTON_CORTO) comandosSiguienteDisplay();
  else if (ev == BOTON_LARGO) comandosCambiarSilencio(!comandosSilencio());

  if (cada(tMedir, T_SENSORES_MS, ahora)) medir(ahora);
  if (cada(tHistorial, T_HISTORIAL_MS, ahora) && hayMedicion) historialGuardar(med);
  if (cada(tTelemetria, T_TELEMETRIA_MS, ahora) && hayMedicion) mqttPublicarTelemetria(med, nullptr, false);
  if (cada(tDisplay, T_DISPLAY_MS, ahora)) actualizarDisplay(ahora);
  if (cada(tLog, T_LOG_MS, ahora)) imprimirResumen();

  buzzerEscribir(buzzerDebeSonar(ahora));
  mqttAtender();
  relojAtender();
  redAtender(ahora);
  webAtender();
}
