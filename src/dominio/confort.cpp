#include "confort.h"

#include <math.h>

#include "../config.h"

static float limitar(float v, float lo, float hi) {
  if (v < lo) return lo;
  if (v > hi) return hi;
  return v;
}

static float menor(float a, float b) {
  return (a < b) ? a : b;
}

float puntajeMinimo(float v, float minimo, float margen) {
  if (v >= minimo) return 100.0f;
  if (margen <= 0.0f) return 0.0f;
  return limitar(100.0f * (1.0f - (minimo - v) / margen), 0.0f, 100.0f);
}

float puntajeMaximo(float v, float maximo, float margen) {
  if (v <= maximo) return 100.0f;
  if (margen <= 0.0f) return 0.0f;
  return limitar(100.0f * (1.0f - (v - maximo) / margen), 0.0f, 100.0f);
}

int calcularIndice(const Mediciones& m, const Umbrales& u) {
  float pTemp = isnan(m.temperatura)
                    ? 0.0f
                    : menor(puntajeMinimo(m.temperatura, u.tempMin, MARGEN_TEMP),
                            puntajeMaximo(m.temperatura, u.tempMax, MARGEN_TEMP));
  // La luz llega a 0 en oscuridad total (margen = luz_min).
  float pLuz   = puntajeMinimo(static_cast<float>(m.luz), u.luzMin, u.luzMin);
  float pRuido = puntajeMaximo(static_cast<float>(m.ruido), u.ruidoMax, MARGEN_RUIDO);
  return static_cast<int>(lroundf(PESO_TEMP * pTemp + PESO_LUZ * pLuz + PESO_RUIDO * pRuido));
}

EstadoConfort estadoDeIndice(int indice) {
  if (indice >= LIMITE_CONFORTABLE) return CONFORTABLE;
  if (indice >= LIMITE_ACEPTABLE) return ACEPTABLE;
  return INCOMODO;
}

// Para subir de estado el índice debe superar la frontera por HISTERESIS_ESTADO
// puntos, y para bajar debe quedar esa misma cantidad por debajo. Así la cara
// y el semáforo no parpadean cuando el índice ronda un límite.
EstadoConfort estadoConHisteresis(int indice, EstadoConfort actual) {
  EstadoConfort alSubir = estadoDeIndice(indice - HISTERESIS_ESTADO);
  EstadoConfort alBajar = estadoDeIndice(indice + HISTERESIS_ESTADO);
  if (alSubir > actual) return alSubir;
  if (alBajar < actual) return alBajar;
  return actual;
}

EstadoConfort estadoConAlarmas(EstadoConfort estadoIndice, bool hayAlarma) {
  if (hayAlarma && estadoIndice == CONFORTABLE) return ACEPTABLE;
  return estadoIndice;
}
