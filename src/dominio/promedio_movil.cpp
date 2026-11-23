#include "promedio_movil.h"

void pmAgregar(PromedioMovil& pm, uint8_t valor) {
  if (pm.n == N_VENTANAS_RUIDO) {
    pm.suma -= pm.datos[pm.idx];
  } else {
    pm.n++;
  }
  pm.datos[pm.idx] = valor;
  pm.suma += valor;
  pm.idx = static_cast<uint16_t>((pm.idx + 1) % N_VENTANAS_RUIDO);
}

uint8_t pmPromedio(const PromedioMovil& pm) {
  if (pm.n == 0) return 0;
  return static_cast<uint8_t>(pm.suma / static_cast<uint32_t>(pm.n));
}

bool pmLleno(const PromedioMovil& pm) {
  return pm.n == N_VENTANAS_RUIDO;
}
