#pragma once

#include <stddef.h>
#include <stdint.h>

#include "../tipos.h"

// Anexa texto formateado al final de buf (terminado en '\0'); devuelve false si se truncó.
bool jsonAgregar(char* buf, size_t n, const char* fmt, ...) __attribute__((format(printf, 3, 4)));

// Formatea v en tmp con 1 decimal, o devuelve "null" si v es NAN/no finito.
const char* jsonNumero(float v, char* tmp, size_t n);

const char* jsonBool(bool v);

// Anexa los pares clave-valor de mediciones y de cada alarma_* (leyendo dominio/alarmas.h),
// sin llaves exteriores. Mismas claves en panel web y telemetría MQTT. False si se truncó.
bool jsonMediciones(char* buf, size_t n, const Mediciones& m);

// Anexa los pares clave-valor de los cuatro umbrales, sin llaves exteriores. False si se truncó.
bool jsonUmbrales(char* buf, size_t n, const Umbrales& u);

// Escribe el objeto JSON completo de telemetría desde el inicio de buf.
// Con tsMs == 0 omite "ts" (formato plano de ThingsBoard); con evento == nullptr omite "evento".
// Devuelve false si se truncó.
bool jsonTelemetria(char* buf, size_t n, const Mediciones& m, uint64_t tsMs, const char* evento);
