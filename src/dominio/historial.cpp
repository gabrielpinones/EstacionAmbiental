#include "historial.h"

#include <math.h>

#include "../config.h"

static Muestra  muestras[N_HISTORIAL];
static uint16_t siguiente = 0;
static uint16_t cantidad  = 0;

static uint8_t limitarByte(int v) {
  if (v < 0) return 0;
  if (v > 255) return 255;
  return static_cast<uint8_t>(v);
}

void historialGuardar(const Mediciones& m) {
  Muestra& dst = muestras[siguiente];
  dst.temp10 = isnan(m.temperatura)
                   ? TEMP_SIN_DATO
                   : static_cast<int16_t>(lroundf(m.temperatura * 10.0f));
  dst.luz    = limitarByte(m.luz);
  dst.ruido  = limitarByte(m.ruido);
  dst.indice = limitarByte(m.indice);
  siguiente  = static_cast<uint16_t>((siguiente + 1) % N_HISTORIAL);
  if (cantidad < N_HISTORIAL) cantidad++;
}

uint16_t historialCantidad() {
  return cantidad;
}

const Muestra& historialMuestra(uint16_t i) {
  uint16_t inicio = static_cast<uint16_t>((siguiente + N_HISTORIAL - cantidad) % N_HISTORIAL);
  return muestras[(inicio + i) % N_HISTORIAL];
}

void historialReiniciar() {
  siguiente = 0;
  cantidad  = 0;
}
