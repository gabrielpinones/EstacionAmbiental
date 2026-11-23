#include "umbrales.h"

#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "../config.h"

// Invariantes entre límites de umbrales e histéresis: aseguran que toda alarma pueda apagarse.
static_assert(UMBRAL_LUZ_MAX <= 100.0f - HIST_LUZ,
              "UMBRAL_LUZ_MAX debe ser <= 100 - HIST_LUZ");
static_assert(UMBRAL_RUIDO_MIN >= HIST_RUIDO,
              "UMBRAL_RUIDO_MIN debe ser >= HIST_RUIDO");
static_assert(UMBRAL_TEMP_SEPARACION >= 2.0f * HIST_TEMP,
              "UMBRAL_TEMP_SEPARACION debe ser >= 2 * HIST_TEMP");
static_assert(UMBRAL_TEMP_MIN + UMBRAL_TEMP_SEPARACION <= UMBRAL_TEMP_MAX,
              "UMBRAL_TEMP_MIN + UMBRAL_TEMP_SEPARACION debe ser <= UMBRAL_TEMP_MAX");

// Sincronización entre las constantes y los números escritos en los mensajes de validarUmbrales().
static_assert(UMBRAL_TEMP_MIN == 0.0f && UMBRAL_TEMP_MAX == 50.0f,
              "actualizar el mensaje de validarUmbrales");
static_assert(UMBRAL_TEMP_SEPARACION == 2.0f,
              "actualizar el mensaje de validarUmbrales");
static_assert(UMBRAL_LUZ_MIN == 0.0f && UMBRAL_LUZ_MAX == 95.0f,
              "actualizar el mensaje de validarUmbrales");
static_assert(UMBRAL_RUIDO_MIN == 5.0f && UMBRAL_RUIDO_MAX == 100.0f,
              "actualizar el mensaje de validarUmbrales");

const CampoUmbral CAMPOS_UMBRAL[4] = {
  {"temp_min",  &Umbrales::tempMin},
  {"temp_max",  &Umbrales::tempMax},
  {"luz_min",   &Umbrales::luzMin},
  {"ruido_max", &Umbrales::ruidoMax},
};

const char* validarUmbrales(const Umbrales& u) {
  if (!isfinite(u.tempMin) || !isfinite(u.tempMax) ||
      !isfinite(u.luzMin) || !isfinite(u.ruidoMax)) {
    return "valor no numerico";
  }
  if (u.tempMin < UMBRAL_TEMP_MIN || u.tempMax > UMBRAL_TEMP_MAX) {
    return "temperatura fuera de 0-50 C";
  }
  if (u.tempMax - u.tempMin < UMBRAL_TEMP_SEPARACION) {
    return "temp_max debe superar a temp_min en al menos 2 C";
  }
  if (u.luzMin < UMBRAL_LUZ_MIN || u.luzMin > UMBRAL_LUZ_MAX) {
    return "luz_min fuera de 0-95";
  }
  if (u.ruidoMax < UMBRAL_RUIDO_MIN || u.ruidoMax > UMBRAL_RUIDO_MAX) {
    return "ruido_max fuera de 5-100";
  }
  return nullptr;
}

static float redondearPaso(float v, float paso) {
  // Un valor no finito se deja tal cual para que validarUmbrales() lo rechace.
  if (!isfinite(v)) return v;
  float r = roundf(v / paso) * paso;
  return (r == 0.0f) ? 0.0f : r;
}

Umbrales redondearUmbrales(const Umbrales& u) {
  return {
    redondearPaso(u.tempMin, PASO_TEMP),
    redondearPaso(u.tempMax, PASO_TEMP),
    redondearPaso(u.luzMin, PASO_LUZ_RUIDO),
    redondearPaso(u.ruidoMax, PASO_LUZ_RUIDO),
  };
}

bool parsearFloatEstricto(const char* txt, float& valor) {
  if (txt == nullptr) return false;
  while (*txt == ' ' || *txt == '\t') ++txt;
  if (*txt == '\0') return false;

  char* fin = nullptr;
  const float numero = strtof(txt, &fin);
  while (fin != nullptr && (*fin == ' ' || *fin == '\t')) ++fin;
  if (fin == txt || (fin != nullptr && *fin != '\0') || !isfinite(numero)) {
    // Texto no numérico: dejar NAN para que validarUmbrales() responda "valor no numerico".
    valor = NAN;
    return true;
  }
  valor = numero;
  return true;
}

Umbrales umbralesDesdeCampos(const Umbrales& base, LectorCampo leer, void* contexto) {
  Umbrales resultado = base;
  if (leer == nullptr) return resultado;
  for (const CampoUmbral& c : CAMPOS_UMBRAL) {
    float valor = 0.0f;
    if (leer(c.clave, valor, contexto)) {
      resultado.*(c.campo) = valor;
    }
  }
  return resultado;
}

uint32_t crc32(const uint8_t* datos, size_t n) {
  if (datos == nullptr || n == 0) return 0u;
  uint32_t crc = 0xFFFFFFFFu;
  for (size_t i = 0; i < n; i++) {
    crc ^= datos[i];
    for (int bit = 0; bit < 8; bit++) {
      if (crc & 1u) {
        crc = (crc >> 1) ^ 0xEDB88320u;
      } else {
        crc >>= 1;
      }
    }
  }
  return crc ^ 0xFFFFFFFFu;
}

BlobUmbrales crearBlob(const Umbrales& u) {
  BlobUmbrales blob;
  memset(&blob, 0, sizeof(blob));
  blob.version   = UMBRALES_VERSION_BLOB;
  blob.reservado = 0;
  blob.umbrales  = u;
  blob.crc       = crc32(reinterpret_cast<const uint8_t*>(&blob), offsetof(BlobUmbrales, crc));
  return blob;
}

bool blobValido(const BlobUmbrales& blob, size_t largoLeido) {
  if (largoLeido != sizeof(BlobUmbrales)) return false;
  if (blob.version != UMBRALES_VERSION_BLOB) return false;
  if (blob.reservado != 0) return false;
  uint32_t esperado = crc32(reinterpret_cast<const uint8_t*>(&blob), offsetof(BlobUmbrales, crc));
  if (blob.crc != esperado) return false;
  return validarUmbrales(blob.umbrales) == nullptr;
}
