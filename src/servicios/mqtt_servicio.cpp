#include "mqtt_servicio.h"

#include <Arduino.h>
#include <PubSubClient.h>
#include <WiFi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../config.h"
#include "../../secrets.h"
#include "comandos.h"
#include "json_estado.h"
#include "red.h"
#include "reloj.h"
#include "rpc.h"

static_assert(MQTT_CARGA_MAX + MQTT_TOPICO_MAX + MQTT_BUFFER_EXTRA <= UINT16_MAX,
              "Bufer MQTT excede uint16_t");

struct MensajeMqtt {
  char topico[MQTT_TOPICO_MAX];
  char carga[MQTT_CARGA_MAX];
};

struct ComandoRpc {
  char id[RPC_ID_MAX];
  char carga[RPC_CARGA_MAX];
};

// clienteTcp y mqtt pertenecen exclusivamente a tareaMqtt (núcleo MQTT_NUCLEO_TAREA).
static WiFiClient    clienteTcp;
static PubSubClient  mqtt(clienteTcp);
static QueueHandle_t colaNormal      = nullptr;
static QueueHandle_t colaUrgente     = nullptr;
static QueueHandle_t colaRpc         = nullptr;
static bool          conectado       = false;
static bool          recienConectado = false;

// =============================================================================
//  Productor de mensajes y despacho en loop()
// =============================================================================

// Seguro con un único búfer estático porque todas las funciones que preparan y encolan
// mensajes corren exclusivamente en loop() y encolar() copia por valor a la cola FreeRTOS.
static MensajeMqtt& nuevoMensaje(const char* topico) {
  static MensajeMqtt m;
  strlcpy(m.topico, topico, sizeof m.topico);
  m.carga[0] = '\0';
  return m;
}

// Productor único (loop()): nunca bloquea ni usa SendToFront.
static void encolar(const MensajeMqtt& m, bool urgente) {
  if (urgente) {
    if (colaUrgente == nullptr) return;
    if (xQueueSendToBack(colaUrgente, &m, 0) != pdTRUE) {
      Serial.printf("MQTT: cola urgente llena, se descarta mensaje a %s\n", m.topico);
    }
    return;
  }

  if (colaNormal == nullptr) return;
  static MensajeMqtt descartado;
  // Como loop() es el único productor y tareaMqtt solo consume, descartar el frente
  // termina siempre y preserva el orden FIFO.
  while (xQueueSendToBack(colaNormal, &m, 0) != pdTRUE) {
    xQueueReceive(colaNormal, &descartado, 0);
  }
}

static void responderRpc(const char* id, const char* json) {
  char topico[MQTT_TOPICO_MAX];
  snprintf(topico, sizeof topico, "%s%s", PREFIJO_RPC_RESPUESTA, id);
  MensajeMqtt& msg = nuevoMensaje(topico);
  strlcpy(msg.carga, json, sizeof msg.carga);
  encolar(msg, true);
}

void mqttPublicarTelemetria(const Mediciones& m, const char* evento, bool urgente) {
  MensajeMqtt& msg = nuevoMensaje(TOPICO_TELEMETRIA);
  if (!jsonTelemetria(msg.carga, sizeof msg.carga, m, relojEpochMs(), evento)) {
    Serial.println("MQTT: telemetria truncada, se omite envio");
    return;
  }
  encolar(msg, urgente);
}

void mqttPublicarAtributos() {
  char ip[16];
  redTextoIp(ip, sizeof ip);

  MensajeMqtt& msg = nuevoMensaje(TOPICO_ATRIBUTOS);
  bool ok = jsonAgregar(msg.carga, sizeof msg.carga, "{");
  ok = ok && jsonUmbrales(msg.carga, sizeof msg.carga, comandosUmbrales());
  ok = ok && jsonAgregar(msg.carga, sizeof msg.carga,
                         ",\"display\":\"%s\",\"silencio\":%s,\"ip\":\"%s\"}",
                         NOMBRE_VAR[comandosDisplay()],
                         jsonBool(comandosSilencio()),
                         ip);
  if (!ok) {
    Serial.println("MQTT: atributos truncados, se omite envio");
    return;
  }
  encolar(msg, false);
}

void mqttAtender() {
  if (__atomic_exchange_n(&recienConectado, false, __ATOMIC_ACQ_REL)) {
    mqttPublicarAtributos();
  }

  if (colaRpc == nullptr) return;
  static ComandoRpc c;
  static char       resp[JSON_RPC_RESPUESTA_MAX];
  for (size_t i = 0; i < RPC_MAX_POR_VUELTA && xQueueReceive(colaRpc, &c, 0) == pdTRUE; ++i) {
    rpcEjecutar(c.carga, resp, sizeof resp);
    Serial.printf("RPC %s -> %s\n", c.id, resp);
    responderRpc(c.id, resp);
  }
}

bool mqttConectado() {
  return __atomic_load_n(&conectado, __ATOMIC_ACQUIRE);
}

// =============================================================================
//  Tarea MQTT (núcleo MQTT_NUCLEO_TAREA)
// =============================================================================

// Corre dentro de tareaMqtt (invocado por mqtt.loop()): copia la petición a colaRpc
// y responde de inmediato si la cola está llena para evitar el timeout de ThingsBoard.
static void alRecibirMqtt(char* topico, uint8_t* carga, unsigned int largo) {
  if (topico == nullptr || colaRpc == nullptr) return;
  const size_t nPrefijo = strlen(PREFIJO_RPC_PETICION);
  if (strncmp(topico, PREFIJO_RPC_PETICION, nPrefijo) != 0) return;

  ComandoRpc c;
  strlcpy(c.id, topico + nPrefijo, sizeof c.id);
  size_t n = static_cast<size_t>(largo);
  if (n >= sizeof c.carga) n = sizeof c.carga - 1;
  if (carga != nullptr && n > 0) {
    memcpy(c.carga, carga, n);
  }
  c.carga[n] = '\0';

  if (xQueueSendToBack(colaRpc, &c, 0) != pdTRUE) {
    // c.id ya se copió fuera del búfer interno de PubSubClient, así que publish() es seguro.
    char topicoResp[MQTT_TOPICO_MAX];
    snprintf(topicoResp, sizeof topicoResp, "%s%s", PREFIJO_RPC_RESPUESTA, c.id);
    mqtt.publish(topicoResp, "{\"error\":\"estacion ocupada\"}");
  }
}

static void conectarMqtt() {
  char idCliente[32];
  snprintf(idCliente, sizeof idCliente, "%s-%012llx",
           NOMBRE_HOST, static_cast<unsigned long long>(ESP.getEfuseMac()));
  const char* const claveCfg = MQTT_CLAVE;
  const char* const clave    = (claveCfg[0] != '\0') ? claveCfg : nullptr;

  if (!mqtt.connect(idCliente, MQTT_USUARIO, clave)) {
    Serial.printf("MQTT: sin conexion (codigo %d), reintento en %lu s\n",
                  mqtt.state(), static_cast<unsigned long>(T_REINTENTO_MQTT_MS / 1000u));
    return;
  }

  if (!mqtt.subscribe(TOPICO_RPC_SUSCRIPCION)) {
    clienteTcp.stop();
    __atomic_store_n(&conectado, false, __ATOMIC_RELEASE);
    Serial.printf("MQTT: fallo suscripcion RPC, reintento en %lu s\n",
                  static_cast<unsigned long>(T_REINTENTO_MQTT_MS / 1000u));
    return;
  }

  __atomic_store_n(&conectado, true, __ATOMIC_RELEASE);
  __atomic_store_n(&recienConectado, true, __ATOMIC_RELEASE);
  Serial.printf("MQTT conectado a %s\n", MQTT_SERVIDOR);
}

static void tareaMqtt(void*) {
  mqtt.setServer(MQTT_SERVIDOR, static_cast<uint16_t>(MQTT_PUERTO));
  mqtt.setCallback(alRecibirMqtt);
  const uint16_t tamBuffer =
      static_cast<uint16_t>(MQTT_CARGA_MAX + MQTT_TOPICO_MAX + MQTT_BUFFER_EXTRA);
  if (!mqtt.setBufferSize(tamBuffer)) {
    Serial.printf("MQTT: no se pudo ajustar el bufer a %u B (actual %u B)\n",
                  static_cast<unsigned>(tamBuffer),
                  static_cast<unsigned>(mqtt.getBufferSize()));
  }
  mqtt.setKeepAlive(MQTT_KEEPALIVE_S);
  mqtt.setSocketTimeout(MQTT_SOCKET_TIMEOUT_S);

  // Slot local de reintento: si publish() falla, el mensaje queda aquí y se conserva
  // incluso si cae la conexión, sin volver a encolarse nunca.
  static MensajeMqtt pendiente;
  bool     hayPendiente  = false;
  bool     primerIntento = true;
  uint32_t tIntento      = 0;

  for (;;) {
    if (!redConectada()) {
      __atomic_store_n(&conectado, false, __ATOMIC_RELEASE);
      if (clienteTcp.connected()) {
        // Evita un socket zombi que al volver el WiFi aparente seguir conectado y trague envíos.
        clienteTcp.stop();
      }
    } else if (!mqtt.connected()) {
      __atomic_store_n(&conectado, false, __ATOMIC_RELEASE);
      if (primerIntento || (millis() - tIntento) >= T_REINTENTO_MQTT_MS) {
        primerIntento = false;
        conectarMqtt();
        // Se marca después del intento porque un timeout TCP puede superar T_REINTENTO_MQTT_MS.
        tIntento = millis();
      }
    } else {
      __atomic_store_n(&conectado, true, __ATOMIC_RELEASE);
      mqtt.loop();
      while (mqtt.connected()) {
        if (!hayPendiente) {
          if (xQueueReceive(colaUrgente, &pendiente, 0) == pdTRUE ||
              xQueueReceive(colaNormal, &pendiente, 0) == pdTRUE) {
            hayPendiente = true;
          } else {
            break;
          }
        }
        if (mqtt.publish(pendiente.topico, pendiente.carga)) {
          hayPendiente = false;
        } else {
          const size_t necesario =
              strlen(pendiente.topico) + strlen(pendiente.carga) + MQTT_BUFFER_EXTRA;
          const size_t capBufer = static_cast<size_t>(mqtt.getBufferSize());
          if (necesario > capBufer) {
            Serial.printf("MQTT: mensaje excede bufer (%u > %u B), se descarta (%s)\n",
                          static_cast<unsigned>(necesario),
                          static_cast<unsigned>(capBufer),
                          pendiente.topico);
            hayPendiente = false;
          } else {
            // Una escritura parcial puede corromper la trama MQTT; se reinicia el socket
            // conservando el pendiente para reenviarlo tras reconectar.
            clienteTcp.stop();
            break;
          }
        }
      }
      if (!mqtt.connected()) {
        __atomic_store_n(&conectado, false, __ATOMIC_RELEASE);
      }
    }
    vTaskDelay(pdMS_TO_TICKS(MQTT_PAUSA_TAREA_MS));
  }
}

bool mqttIniciar() {
  __atomic_store_n(&conectado, false, __ATOMIC_RELEASE);
  __atomic_store_n(&recienConectado, false, __ATOMIC_RELEASE);

  colaNormal  = xQueueCreate(static_cast<UBaseType_t>(COLA_NORMAL_LARGO),
                             static_cast<UBaseType_t>(sizeof(MensajeMqtt)));
  colaUrgente = xQueueCreate(static_cast<UBaseType_t>(COLA_URGENTE_LARGO),
                             static_cast<UBaseType_t>(sizeof(MensajeMqtt)));
  colaRpc     = xQueueCreate(static_cast<UBaseType_t>(COLA_RPC_LARGO),
                             static_cast<UBaseType_t>(sizeof(ComandoRpc)));

  if (colaNormal == nullptr || colaUrgente == nullptr || colaRpc == nullptr) {
    if (colaNormal != nullptr)  { vQueueDelete(colaNormal);  colaNormal  = nullptr; }
    if (colaUrgente != nullptr) { vQueueDelete(colaUrgente); colaUrgente = nullptr; }
    if (colaRpc != nullptr)     { vQueueDelete(colaRpc);     colaRpc     = nullptr; }
    return false;
  }

  const BaseType_t ok = xTaskCreatePinnedToCore(
      tareaMqtt,
      "mqtt",
      MQTT_PILA_TAREA,
      nullptr,
      static_cast<UBaseType_t>(MQTT_PRIORIDAD_TAREA),
      nullptr,
      static_cast<BaseType_t>(MQTT_NUCLEO_TAREA));
  if (ok != pdPASS) {
    vQueueDelete(colaNormal);  colaNormal  = nullptr;
    vQueueDelete(colaUrgente); colaUrgente = nullptr;
    vQueueDelete(colaRpc);     colaRpc     = nullptr;
    return false;
  }
  return true;
}
