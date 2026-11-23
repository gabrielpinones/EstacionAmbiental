#include "json_estado.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>

#include "../dominio/alarmas.h"

static size_t largoSeguro(const char* buf, size_t n) {
  size_t i = 0;
  while (i < n && buf[i] != '\0') i++;
  return i;
}

static const char* nombreEstadoSeguro(EstadoConfort e) {
  size_t idx = static_cast<size_t>(e);
  if (idx >= (sizeof(NOMBRE_ESTADO) / sizeof(NOMBRE_ESTADO[0]))) return "desconocido";
  return NOMBRE_ESTADO[idx];
}

bool jsonAgregar(char* buf, size_t n, const char* fmt, ...) {
  if (buf == nullptr || n == 0 || fmt == nullptr) return false;
  size_t largo = largoSeguro(buf, n);
  if (largo >= n - 1) return false;

  size_t restante = n - largo;
  va_list args;
  va_start(args, fmt);
  int escritos = vsnprintf(buf + largo, restante, fmt, args);
  va_end(args);
  return escritos >= 0 && static_cast<size_t>(escritos) < restante;
}

// JSON no admite NaN ni infinito: un valor no finito se serializa como null.
const char* jsonNumero(float v, char* tmp, size_t n) {
  if (!isfinite(v) || tmp == nullptr || n == 0) return "null";
  snprintf(tmp, n, "%.1f", static_cast<double>(v));
  return tmp;
}

const char* jsonBool(bool v) {
  return v ? "true" : "false";
}

// Mismos nombres y formatos en /api/estado y en la telemetría MQTT.
bool jsonMediciones(char* buf, size_t n, const Mediciones& m) {
  char tmp[24];
  bool ok = jsonAgregar(
      buf, n,
      "\"temperatura\":%s,\"luz\":%d,\"ruido\":%d,\"ruido_inst\":%d,"
      "\"indice_confort\":%d,\"estado\":\"%s\"",
      jsonNumero(m.temperatura, tmp, sizeof(tmp)),
      m.luz, m.ruido, m.ruidoInst, m.indice,
      nombreEstadoSeguro(m.estado));
  for (uint8_t i = 0; ok && i < AL_TOTAL; i++) {
    const Alarma& a = alarma(i);
    ok = jsonAgregar(buf, n, ",\"%s\":%s", a.clave, jsonBool(a.activa));
  }
  return ok;
}

bool jsonUmbrales(char* buf, size_t n, const Umbrales& u) {
  return jsonAgregar(
      buf, n,
      "\"temp_min\":%.1f,\"temp_max\":%.1f,\"luz_min\":%.0f,\"ruido_max\":%.0f",
      static_cast<double>(u.tempMin),
      static_cast<double>(u.tempMax),
      static_cast<double>(u.luzMin),
      static_cast<double>(u.ruidoMax));
}

bool jsonTelemetria(char* buf, size_t n, const Mediciones& m, uint64_t tsMs, const char* evento) {
  if (buf == nullptr || n == 0) return false;
  buf[0] = '\0';

  bool ok = jsonAgregar(buf, n, "{");
  if (ok && tsMs != 0) {
    ok = jsonAgregar(buf, n, "\"ts\":%llu,\"values\":{", static_cast<unsigned long long>(tsMs));
  }
  if (ok) {
    ok = jsonMediciones(buf, n, m);
  }
  if (ok && evento != nullptr) {
    ok = jsonAgregar(buf, n, ",\"evento\":\"%s\"", evento);
  }
  if (ok) {
    ok = (tsMs != 0) ? jsonAgregar(buf, n, "}}") : jsonAgregar(buf, n, "}");
  }
  return ok;
}
