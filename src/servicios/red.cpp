#include "red.h"

#include <Arduino.h>
#include <ESPmDNS.h>
#include <WiFi.h>
#include <stdio.h>

#include "../config.h"
#include "../../secrets.h"

static bool     conectado    = false;
static bool     mdnsIniciado = false;
static uint32_t tIntento     = 0;

void redIniciar() {
  conectado    = false;
  mdnsIniciado = false;
  tIntento     = millis();

  WiFi.mode(WIFI_STA);
  WiFi.setHostname(NOMBRE_HOST);
  WiFi.setSleep(false);  // respuesta más rápida del panel web
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_CLAVE);
}

void redAtender(uint32_t ahora) {
  const wl_status_t estado = WiFi.status();
  const bool estaConectado = (estado == WL_CONNECTED);

  if (estaConectado != conectado) {
    conectado = estaConectado;
    if (conectado) {
      char ip[16];
      redTextoIp(ip, sizeof ip);
      Serial.printf("WiFi conectado. Panel: http://%s/ (http://%s.local/)\n", ip, NOMBRE_HOST);
      if (!mdnsIniciado && MDNS.begin(NOMBRE_HOST)) {
        MDNS.addService("http", "tcp", PUERTO_HTTP);
        mdnsIniciado = true;
      }
    } else {
      Serial.println("WiFi desconectado");
      tIntento = ahora;
    }
  }

  if (estaConectado) return;

  // Nunca se llama a WiFi.disconnect(): cortaría un intento de asociación en curso
  // y anula el auto-reconnect interno de la pila WiFi del ESP32.
  const bool reintentable = (estado == WL_DISCONNECTED) ||
                            (estado == WL_CONNECT_FAILED) ||
                            (estado == WL_NO_SSID_AVAIL);
  if (reintentable && (ahora - tIntento) >= T_REINTENTO_WIFI_MS) {
    tIntento = ahora;
    Serial.println("WiFi: reintentando");
    WiFi.begin(WIFI_SSID, WIFI_CLAVE);
  }
}

bool redConectada() {
  // Consulta directa a WiFi.status() para que tareaMqtt en el núcleo 0 pueda llamarla sin carreras.
  return WiFi.status() == WL_CONNECTED;
}

void redTextoIp(char* buf, size_t n) {
  if (buf == nullptr || n == 0) return;
  // Formatea los octetos de WiFi.localIP() sin construir un String temporal en el heap.
  const IPAddress ip = WiFi.localIP();
  snprintf(buf, n, "%u.%u.%u.%u",
           static_cast<unsigned>(ip[0]),
           static_cast<unsigned>(ip[1]),
           static_cast<unsigned>(ip[2]),
           static_cast<unsigned>(ip[3]));
}

int redRssi() {
  return redConectada() ? static_cast<int>(WiFi.RSSI()) : 0;
}
