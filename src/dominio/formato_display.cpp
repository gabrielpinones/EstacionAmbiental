#include "formato_display.h"

#include <math.h>
#include <stdio.h>

uint8_t segmentoDe(char c) {
  static constexpr uint8_t DIGITOS[10] = {
    0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F
  };
  if (c >= '0' && c <= '9') return DIGITOS[static_cast<size_t>(c - '0')];
  switch (c) {
    case '-': return 0x40;
    case 't': return 0x78;
    case 'L': return 0x38;
    case 'r': return 0x50;
    case 'C': return 0x39;
    case 'E': return 0x79;
    default:  return 0x00;
  }
}

void formatearDisplay(char* txt, size_t n, VarDisplay v, const Mediciones& m,
                      bool hayMedicion, const struct tm* horaLocal, bool puntoEncendido) {
  if (txt == nullptr || n == 0) return;

  if (v == VD_HORA) {
    if (horaLocal == nullptr) {
      snprintf(txt, n, "--.--");
    } else if (puntoEncendido) {
      snprintf(txt, n, "%02d.%02d", horaLocal->tm_hour, horaLocal->tm_min);
    } else {
      snprintf(txt, n, "%02d%02d", horaLocal->tm_hour, horaLocal->tm_min);
    }
    return;
  }

  if (!hayMedicion) {
    snprintf(txt, n, "----");
    return;
  }

  switch (v) {
    case VD_TEMPERATURA:
      if (isnan(m.temperatura)) {
        snprintf(txt, n, "t---");
      } else {
        snprintf(txt, n, "t%4.1f", static_cast<double>(m.temperatura));
      }
      break;
    case VD_LUZ:
      snprintf(txt, n, "L%3d", m.luz);
      break;
    case VD_RUIDO:
      snprintf(txt, n, "r%3d", m.ruido);
      break;
    case VD_CONFORT:
    default:
      snprintf(txt, n, "C%3d", m.indice);
      break;
  }
}
