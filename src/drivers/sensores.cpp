#include "sensores.h"

#include <Arduino.h>

#include "../config.h"
#include "../dominio/promedio_movil.h"
#include "../dominio/termistor.h"

static_assert(MUESTRAS_ADC > 0, "MUESTRAS_ADC debe ser > 0");
static_assert(ADC_BITS > 0, "ADC_BITS debe ser > 0");
static_assert(ADC_MAX > 0, "ADC_MAX debe ser > 0");
static_assert(SONIDO_PP_MAX > 0, "SONIDO_PP_MAX debe ser > 0");

static PromedioMovil pmRuido         = {};
static int           sonidoMin       = ADC_MAX;
static int           sonidoMax       = 0;
static uint8_t       picoRuido       = 0;
static uint32_t      tMuestraUs      = 0;
static uint32_t      tVentanaMs      = 0;
static bool          ventanaIniciada = false;

static float leerMilivoltiosPromedio(uint8_t pin, uint8_t n) {
  uint32_t suma = 0;
  for (uint8_t i = 0; i < n; ++i) suma += analogReadMilliVolts(pin);
  return static_cast<float>(suma) / static_cast<float>(n);
}

static int leerCuentasPromedio(uint8_t pin, uint8_t n) {
  uint32_t suma = 0;
  for (uint8_t i = 0; i < n; ++i) suma += static_cast<uint32_t>(analogRead(pin));
  return static_cast<int>(suma / n);
}

void sensoresIniciar() {
  analogReadResolution(ADC_BITS);
  pmRuido         = PromedioMovil{};
  sonidoMin       = ADC_MAX;
  sonidoMax       = 0;
  picoRuido       = 0;
  tMuestraUs      = 0;
  tVentanaMs      = 0;
  ventanaIniciada = false;
}

// Temperatura con la ecuación Beta del termistor. NAN si está desconectado o fuera de rango.
float sensorTemperatura() {
  return ntcTemperaturaDesdeMv(leerMilivoltiosPromedio(PIN_NTC, MUESTRAS_ADC));
}

int sensorLuz() {
  int pct = (leerCuentasPromedio(PIN_LUZ, MUESTRAS_ADC) * 100) / ADC_MAX;
  if (pct < 0) pct = 0;
  if (pct > 100) pct = 100;
  return LUZ_INVERTIDA ? (100 - pct) : pct;
}

// Toma una muestra cada T_MUESTRA_SONIDO_US y, al cerrar cada ventana de T_VENTANA_SONIDO_MS,
// registra la amplitud pico a pico en el promedio móvil. Un aplauso aislado ocupa una o dos
// ventanas de cien, por eso no alcanza a disparar la alarma de ruido sostenido.
void sonidoMuestrear(uint32_t ahoraMs) {
  const uint32_t us = micros();
  if (!ventanaIniciada) {
    // Evita cerrar una ventana espuria de 1 muestra si setup() superó T_VENTANA_SONIDO_MS.
    ventanaIniciada = true;
    tVentanaMs      = ahoraMs;
    tMuestraUs      = us;
    const int v     = static_cast<int>(analogRead(PIN_SONIDO));
    sonidoMin       = v;
    sonidoMax       = v;
    return;
  }

  if (us - tMuestraUs >= T_MUESTRA_SONIDO_US) {
    tMuestraUs  = us;
    const int v = static_cast<int>(analogRead(PIN_SONIDO));
    if (v < sonidoMin) sonidoMin = v;
    if (v > sonidoMax) sonidoMax = v;
  }
  if (ahoraMs - tVentanaMs < T_VENTANA_SONIDO_MS) return;
  tVentanaMs = ahoraMs;

  const int picoAPico = (sonidoMax >= sonidoMin) ? (sonidoMax - sonidoMin) : 0;
  sonidoMin = ADC_MAX;
  sonidoMax = 0;

  int pct = (picoAPico * 100) / SONIDO_PP_MAX;
  if (pct < 0) pct = 0;
  if (pct > 100) pct = 100;
  const uint8_t nivel = static_cast<uint8_t>(pct);

  pmAgregar(pmRuido, nivel);
  if (nivel > picoRuido) picoRuido = nivel;
}

int sonidoPromedio() {
  return static_cast<int>(pmPromedio(pmRuido));
}

bool sonidoListo() {
  return pmLleno(pmRuido);
}

int sonidoPicoYReiniciar() {
  const int pico = static_cast<int>(picoRuido);
  picoRuido = 0;
  return pico;
}
