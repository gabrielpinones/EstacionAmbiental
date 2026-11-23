#include "display_tm1650.h"

#include <stdint.h>
#include <string.h>

#include "../config.h"
#include "../dominio/formato_display.h"
#include "i2c_bus.h"

static uint8_t cacheSeg[4] = {};
static bool    cacheValida = false;

bool displayIniciar() {
  cacheValida = false;
  // En el TM1650 el brillo 8 (máximo) se codifica como 000 en los bits 6..4; 1..7 coinciden tal cual.
  const uint8_t control = static_cast<uint8_t>(((BRILLO_DISPLAY & 0x07U) << 4) | 0x01U);
  return i2cEscribirByte(DIR_TM1650_CTRL, control);
}

void displayMostrarTexto(const char* txt) {
  if (txt == nullptr) return;

  uint8_t seg[4] = {};
  int pos = -1;
  for (const char* p = txt; *p != '\0'; ++p) {
    if (*p == '.') {
      if (pos >= 0) seg[pos] |= 0x80U;
      continue;
    }
    if (++pos >= 4) break;
    seg[pos] = segmentoDe(*p);
  }

  if (cacheValida && memcmp(seg, cacheSeg, sizeof seg) == 0) return;

  for (uint8_t i = 0; i < 4; ++i) {
    if (!i2cEscribirByte(static_cast<uint8_t>(DIR_TM1650_DIG0 + i), seg[i])) {
      // Invalida la caché para reintentar en la próxima llamada tras un fallo I2C.
      cacheValida = false;
      return;
    }
  }
  memcpy(cacheSeg, seg, sizeof cacheSeg);
  cacheValida = true;
}
