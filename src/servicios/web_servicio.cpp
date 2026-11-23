#include "web_servicio.h"

#include <Arduino.h>
#include <WebServer.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "../config.h"
#include "../dominio/historial.h"
#include "../dominio/umbrales.h"
#include "comandos.h"
#include "json_estado.h"
#include "mqtt_servicio.h"
#include "panel_web.h"
#include "red.h"
#include "reloj.h"

static WebServer         server(PUERTO_HTTP);
static const Mediciones* medicionRef    = nullptr;
static const bool*       hayMedicionRef = nullptr;

static void enviarJson(int codigo, const char* json) {
  server.sendHeader("Cache-Control", "no-store");
  server.send(codigo, "application/json", json);
}

// Exige CABECERA_PANEL en todos los POST para bloquear envíos cross-site (CSRF).
static bool verificarCsrf() {
  if (server.hasHeader(CABECERA_PANEL)) return true;
  char resp[96];
  snprintf(resp, sizeof(resp), "{\"ok\":false,\"error\":\"falta cabecera %s\"}", CABECERA_PANEL);
  enviarJson(403, resp);
  return false;
}

static void webPanel() {
  server.send_P(200, "text/html; charset=utf-8", PANEL_HTML);
}

static void webEstado() {
  static char buf[JSON_ESTADO_MAX];
  char hora[24];
  char ip[24];
  relojTexto(hora, sizeof(hora));
  redTextoIp(ip, sizeof(ip));

  const Mediciones sinDatos = {NAN, 0, 0, 0, 0, ACEPTABLE};
  const Mediciones& m       = (medicionRef != nullptr) ? *medicionRef : sinDatos;
  bool listo                = (hayMedicionRef != nullptr) && *hayMedicionRef;

  buf[0] = '\0';
  bool ok = jsonAgregar(buf, sizeof(buf),
                        "{\"hora\":\"%s\",\"ts\":%llu,\"listo\":%s,",
                        hora, static_cast<unsigned long long>(relojEpochMs()),
                        jsonBool(listo));
  if (ok) ok = jsonMediciones(buf, sizeof(buf), m);
  if (ok) ok = jsonAgregar(buf, sizeof(buf), ",");
  if (ok) ok = jsonUmbrales(buf, sizeof(buf), comandosUmbrales());
  if (ok) {
    ok = jsonAgregar(
        buf, sizeof(buf),
        ",\"luz_min_max\":%.0f,\"indice_aceptable\":%d,\"indice_confortable\":%d,"
        "\"display\":\"%s\",\"silencio\":%s,\"wifi\":%s,"
        "\"rssi\":%d,\"ip\":\"%s\",\"mqtt\":%s,\"rtc\":%s,\"uptime_s\":%lu}",
        static_cast<double>(UMBRAL_LUZ_MAX),
        LIMITE_ACEPTABLE,
        LIMITE_CONFORTABLE,
        NOMBRE_VAR[comandosDisplay()],
        jsonBool(comandosSilencio()),
        jsonBool(redConectada()),
        redRssi(),
        ip,
        jsonBool(mqttConectado()),
        jsonBool(relojRtcOk()),
        static_cast<unsigned long>(millis() / 1000UL));
  }
  if (!ok) {
    enviarJson(500, "{\"ok\":false,\"error\":\"respuesta truncada\"}");
    return;
  }
  enviarJson(200, buf);
}

static float serieTemperatura(const Muestra& m) {
  return (m.temp10 == TEMP_SIN_DATO) ? NAN : (static_cast<float>(m.temp10) / 10.0f);
}

static float serieLuz(const Muestra& m) {
  return static_cast<float>(m.luz);
}

static float serieRuido(const Muestra& m) {
  return static_cast<float>(m.ruido);
}

static float serieIndice(const Muestra& m) {
  return static_cast<float>(m.indice);
}

// Agrega "nombre":[...] con las muestras del historial, de la más antigua a la más reciente.
static void agregarSerie(String& s, uint16_t cantidad, const char* nombre,
                         float (*valor)(const Muestra&), uint8_t decimales) {
  s += ",\"";
  s += nombre;
  s += "\":[";
  char tmp[16];
  for (uint16_t i = 0; i < cantidad; i++) {
    float v = valor(historialMuestra(i));
    if (i > 0) s += ',';
    if (!isfinite(v)) {
      s += "null";
    } else {
      snprintf(tmp, sizeof(tmp), "%.*f", static_cast<int>(decimales), static_cast<double>(v));
      s += tmp;
    }
  }
  s += ']';
}

static void webHistorial() {
  uint16_t cantidad = historialCantidad();
  // Único lugar donde se permite String; reserve evita realocaciones durante la serialización.
  String s;
  s.reserve(96u + static_cast<size_t>(cantidad) * 18u);
  s = "{\"periodo_s\":";
  s += static_cast<unsigned long>(T_HISTORIAL_MS / 1000u);
  s += ",\"max\":";
  s += static_cast<unsigned int>(N_HISTORIAL);
  agregarSerie(s, cantidad, "temperatura", serieTemperatura, 1);
  agregarSerie(s, cantidad, "luz",         serieLuz,         0);
  agregarSerie(s, cantidad, "ruido",       serieRuido,       0);
  agregarSerie(s, cantidad, "indice",      serieIndice,      0);
  s += '}';
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", s);
}

static bool leerArgumentoWeb(const char* clave, float& valor, void*) {
  if (!server.hasArg(clave)) return false;
  return parsearFloatEstricto(server.arg(clave).c_str(), valor);
}

static void webUmbrales() {
  if (!verificarCsrf()) return;
  const char* error = nullptr;
  if (!comandosCambiarUmbralesDesde(leerArgumentoWeb, nullptr, &error)) {
    char resp[128];
    snprintf(resp, sizeof(resp), "{\"ok\":false,\"error\":\"%s\"}",
             (error != nullptr) ? error : "error desconocido");
    enviarJson(400, resp);
    return;
  }
  enviarJson(200, "{\"ok\":true}");
}

static void webDisplay() {
  if (!verificarCsrf()) return;
  int i = comandosIndiceVariable(server.arg("var").c_str());
  if (i < 0) {
    enviarJson(400, "{\"ok\":false,\"error\":\"variable desconocida\"}");
    return;
  }
  comandosCambiarDisplay(static_cast<VarDisplay>(i));
  enviarJson(200, "{\"ok\":true}");
}

static void webSilencio() {
  if (!verificarCsrf()) return;
  bool estado = comandosCambiarSilencio(server.arg("valor") == "1");
  char resp[48];
  snprintf(resp, sizeof(resp), "{\"ok\":true,\"silencio\":%s}", jsonBool(estado));
  enviarJson(200, resp);
}

static void webNoEncontrado() {
  server.send(404, "text/plain", "No encontrado");
}

void webIniciar(const Mediciones* med, const bool* hayMedicion) {
  medicionRef    = med;
  hayMedicionRef = hayMedicion;

  // WebServer hace delay(1) en cada handleClient() sin clientes, lo que bajaba
  // el muestreo del micrófono de 4 kHz a ~1 kHz.
  server.enableDelay(false);

  const char* cabeceras[] = {CABECERA_PANEL};
  server.collectHeaders(cabeceras, sizeof(cabeceras) / sizeof(cabeceras[0]));

  server.on("/", HTTP_GET, webPanel);
  server.on("/api/estado", HTTP_GET, webEstado);
  server.on("/api/historial", HTTP_GET, webHistorial);
  server.on("/api/umbrales", HTTP_POST, webUmbrales);
  server.on("/api/display", HTTP_POST, webDisplay);
  server.on("/api/silencio", HTTP_POST, webSilencio);
  server.onNotFound(webNoEncontrado);
  server.begin();
}

void webAtender() {
  server.handleClient();
}
