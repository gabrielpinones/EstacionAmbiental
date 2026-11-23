#pragma once

#include <stddef.h>
#include <stdint.h>

#include "../tipos.h"

// Devuelve nullptr si u es válido; si no, el motivo en texto ASCII sin tildes apto para JSON.
const char* validarUmbrales(const Umbrales& u);

// Redondea temperatura a PASO_TEMP y luz/ruido a PASO_LUZ_RUIDO.
Umbrales redondearUmbrales(const Umbrales& u);

// Parsea un número en punto flotante saltando espacios y tabs al inicio y al final (sin coma decimal).
// Devuelve false si txt es nullptr, vacío o solo espacios (campo ausente).
// En otro caso devuelve true con valor igual al número o NAN si el texto no es numérico.
bool parsearFloatEstricto(const char* txt, float& valor);

// Mapeo entre clave JSON/HTTP y campo de Umbrales, compartido por el panel web y las RPC.
struct CampoUmbral {
  const char*       clave;
  float Umbrales::* campo;
};

// Claves: "temp_min", "temp_max", "luz_min", "ruido_max" (definida en umbrales.cpp).
extern const CampoUmbral CAMPOS_UMBRAL[4];

// Callback que intenta leer el valor de clave; devuelve true solo si el campo estuvo presente.
typedef bool (*LectorCampo)(const char* clave, float& valor, void* contexto);

// Parte de base y reemplaza únicamente los campos que leer entregue.
Umbrales umbralesDesdeCampos(const Umbrales& base, LectorCampo leer, void* contexto);

// Contenedor versionado y protegido por CRC-32 para persistencia atómica en NVS.
struct BlobUmbrales {
  uint16_t version;
  uint16_t reservado;  // debe ser 0; hace explícita la alineación de umbrales a 4 bytes
  Umbrales umbrales;
  uint32_t crc;
};

static_assert(sizeof(BlobUmbrales) == 2u + 2u + sizeof(Umbrales) + 4u,
              "BlobUmbrales no debe tener relleno implicito");

// CRC-32 IEEE (polinomio reflejado 0xEDB88320) por software, portable a pruebas en PC.
uint32_t crc32(const uint8_t* datos, size_t n);

// Empaqueta u con UMBRALES_VERSION_BLOB, reservado = 0 y su CRC-32.
BlobUmbrales crearBlob(const Umbrales& u);

// Valida largoLeido == sizeof(BlobUmbrales), versión, reservado == 0, CRC-32 y validarUmbrales().
bool blobValido(const BlobUmbrales& blob, size_t largoLeido);
