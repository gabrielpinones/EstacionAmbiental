#include "comandos.h"

#include <Arduino.h>
#include <string.h>

#include "../dominio/alarmas.h"
#include "almacen.h"

static Umbrales        umbrales           = UMBRALES_FABRICA;
static VarDisplay      varDisplay         = VD_TEMPERATURA;
static AlCambiarConfig notificarCambio    = nullptr;
static bool            silencioNotificado = false;

static void notificar() {
  if (notificarCambio != nullptr) notificarCambio();
}

static bool umbralesIguales(const Umbrales& a, const Umbrales& b) {
  // Todos los campos son múltiplos exactos de 0.5 o 1.0 (exactos en IEEE 754).
  return a.tempMin == b.tempMin &&
         a.tempMax == b.tempMax &&
         a.luzMin == b.luzMin &&
         a.ruidoMax == b.ruidoMax;
}

static void sincronizarSilencioNotificado() {
  const bool ahora = silencioActivo();
  if (ahora != silencioNotificado) {
    silencioNotificado = ahora;
    Serial.printf("Buzzer %s\n", ahora ? "silenciado" : "activo");
    notificar();
  }
}

void comandosIniciar(AlCambiarConfig alCambiar) {
  notificarCambio = alCambiar;
  almacenIniciar();
  Umbrales cargados;
  umbrales           = almacenCargarUmbrales(cargados) ? cargados : UMBRALES_FABRICA;
  varDisplay         = almacenCargarDisplay();
  silencioNotificado = silencioActivo();
}

const Umbrales& comandosUmbrales() {
  return umbrales;
}

VarDisplay comandosDisplay() {
  return varDisplay;
}

bool comandosSilencio() {
  return silencioActivo();
}

bool comandosCambiarUmbrales(const Umbrales& propuestos, const char** error) {
  Umbrales redondeados = redondearUmbrales(propuestos);
  const char* motivo   = validarUmbrales(redondeados);
  if (motivo != nullptr) {
    if (error != nullptr) *error = motivo;
    return false;
  }

  if (umbralesIguales(redondeados, umbrales)) {
    if (error != nullptr) *error = nullptr;
    return true;
  }

  // Se persiste en NVS antes de tocar la RAM para mantener consistencia si la flash falla.
  if (!almacenGuardarUmbrales(redondeados)) {
    if (error != nullptr) *error = "no se pudo guardar";
    return false;
  }

  umbrales = redondeados;
  if (error != nullptr) *error = nullptr;
  Serial.printf("Umbrales: T %.1f-%.1f C, luz >= %.0f %%, ruido <= %.0f %%\n",
                static_cast<double>(umbrales.tempMin),
                static_cast<double>(umbrales.tempMax),
                static_cast<double>(umbrales.luzMin),
                static_cast<double>(umbrales.ruidoMax));
  notificar();
  return true;
}

bool comandosCambiarUmbralesDesde(LectorCampo leer, void* contexto, const char** error) {
  Umbrales propuestos = umbralesDesdeCampos(comandosUmbrales(), leer, contexto);
  return comandosCambiarUmbrales(propuestos, error);
}

bool comandosCambiarSilencio(bool silenciar) {
  const bool ahora = silencioPedir(silenciar);
  sincronizarSilencioNotificado();
  return ahora;
}

void comandosTrasEvaluarAlarmas() {
  sincronizarSilencioNotificado();
}

void comandosCambiarDisplay(VarDisplay v) {
  if (v >= VD_TOTAL || v == varDisplay) return;
  varDisplay = v;
  if (!almacenGuardarDisplay(v)) {
    Serial.println("Display: no se pudo guardar en NVS");
  }
  Serial.printf("Display: %s\n", NOMBRE_VAR[v]);
  notificar();
}

void comandosSiguienteDisplay() {
  VarDisplay siguiente = static_cast<VarDisplay>(
      (static_cast<uint8_t>(varDisplay) + 1u) % static_cast<uint8_t>(VD_TOTAL));
  comandosCambiarDisplay(siguiente);
}

int comandosIndiceVariable(const char* nombre) {
  if (nombre == nullptr) return -1;
  for (int i = 0; i < static_cast<int>(VD_TOTAL); i++) {
    if (strcmp(nombre, NOMBRE_VAR[i]) == 0) return i;
  }
  return -1;
}
