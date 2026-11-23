#include "almacen.h"

#include <Preferences.h>
#include <stddef.h>
#include <stdint.h>

#include "../dominio/umbrales.h"

static constexpr const char* ESPACIO_NVS    = "estacion";
static constexpr const char* CLAVE_UMBRALES = "umb";
static constexpr const char* CLAVE_DISPLAY  = "disp";

static Preferences prefs;
static bool        iniciado = false;

void almacenIniciar() {
  if (iniciado) return;
  iniciado = prefs.begin(ESPACIO_NVS, false);
}

bool almacenCargarUmbrales(Umbrales& destino) {
  if (!iniciado) return false;
  if (prefs.getBytesLength(CLAVE_UMBRALES) != sizeof(BlobUmbrales)) return false;

  BlobUmbrales blob{};
  size_t leidos = prefs.getBytes(CLAVE_UMBRALES, &blob, sizeof(blob));
  if (!blobValido(blob, leidos)) return false;

  destino = blob.umbrales;
  return true;
}

// Atomicidad: guardar todos los umbrales en una única clave NVS garantiza que
// ESP-IDF escribe primero la entrada nueva con su CRC interno y recién después
// borra la entrada anterior, evitando estados mezclados ante un corte de energía.
bool almacenGuardarUmbrales(const Umbrales& u) {
  if (!iniciado) return false;
  BlobUmbrales blob = crearBlob(u);
  return prefs.putBytes(CLAVE_UMBRALES, &blob, sizeof(blob)) == sizeof(blob);
}

VarDisplay almacenCargarDisplay() {
  if (!iniciado) return VD_TEMPERATURA;
  uint8_t d = prefs.getUChar(CLAVE_DISPLAY, static_cast<uint8_t>(VD_TEMPERATURA));
  return (d < static_cast<uint8_t>(VD_TOTAL)) ? static_cast<VarDisplay>(d) : VD_TEMPERATURA;
}

bool almacenGuardarDisplay(VarDisplay v) {
  if (!iniciado || v >= VD_TOTAL) return false;
  return prefs.putUChar(CLAVE_DISPLAY, static_cast<uint8_t>(v)) == sizeof(uint8_t);
}
