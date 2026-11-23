#include "actuadores.h"

#include <Arduino.h>

#include "../config.h"

#if USAR_RGB_6812
#include <Adafruit_NeoPixel.h>

static Adafruit_NeoPixel rgb(RGB_N_LEDS, PIN_RGB, NEO_GRB + NEO_KHZ800);
#endif

static constexpr uint8_t NIVEL_BUZZER_ACTIVO   = (NIVEL_BUZZER_ON != 0) ? HIGH : LOW;
static constexpr uint8_t NIVEL_BUZZER_INACTIVO = (NIVEL_BUZZER_ON != 0) ? LOW : HIGH;
static constexpr int     NIVEL_BOTON_ACTIVO    = (NIVEL_BOTON_PRESIONADO != 0) ? HIGH : LOW;

static bool     botonLectura    = false;
static bool     botonEstable    = false;
static bool     botonLargaHecha = false;
static uint32_t botonTCambio    = 0;
static uint32_t botonTPresion   = 0;

void actuadoresIniciar() {
  pinMode(PIN_BOTON, INPUT_PULLUP);
  pinMode(PIN_BUZZER, OUTPUT);
  buzzerEscribir(false);
#if USAR_RGB_6812
  rgb.begin();
#else
  pinMode(PIN_ROJO, OUTPUT);
  pinMode(PIN_AMARILLO, OUTPUT);
  pinMode(PIN_VERDE, OUTPUT);
  digitalWrite(PIN_ROJO, LOW);
  digitalWrite(PIN_AMARILLO, LOW);
  digitalWrite(PIN_VERDE, LOW);
#endif
  botonLectura    = false;
  botonEstable    = false;
  botonLargaHecha = false;
  botonTCambio    = 0;
  botonTPresion   = 0;
}

void semaforoMostrar(EstadoConfort e) {
#if USAR_RGB_6812
  const uint32_t color = (e == CONFORTABLE) ? rgb.Color(0, 150, 0)
                       : (e == ACEPTABLE)   ? rgb.Color(150, 90, 0)
                                            : rgb.Color(150, 0, 0);
  for (uint8_t i = 0; i < RGB_N_LEDS; ++i) rgb.setPixelColor(i, color);
  rgb.show();
#else
  digitalWrite(PIN_ROJO,     (e == INCOMODO)    ? HIGH : LOW);
  digitalWrite(PIN_AMARILLO, (e == ACEPTABLE)   ? HIGH : LOW);
  digitalWrite(PIN_VERDE,    (e == CONFORTABLE) ? HIGH : LOW);
#endif
}

void buzzerEscribir(bool sonar) {
  digitalWrite(PIN_BUZZER, sonar ? NIVEL_BUZZER_ACTIVO : NIVEL_BUZZER_INACTIVO);
}

// Antirrebote y detección de pulsación corta (al soltar) y larga (una sola vez al cumplir el tiempo).
EventoBoton botonLeer(uint32_t ahora) {
  const bool presionado = (digitalRead(PIN_BOTON) == NIVEL_BOTON_ACTIVO);
  if (presionado != botonLectura) {
    botonLectura = presionado;
    botonTCambio = ahora;
  }
  if (ahora - botonTCambio < T_ANTIRREBOTE_MS) return BOTON_NADA;

  if (botonLectura != botonEstable) {
    botonEstable = botonLectura;
    if (botonEstable) {
      botonTPresion   = ahora;
      botonLargaHecha = false;
    } else if (!botonLargaHecha) {
      return BOTON_CORTO;
    }
  }
  if (botonEstable && !botonLargaHecha && (ahora - botonTPresion >= T_PULSACION_LARGA_MS)) {
    botonLargaHecha = true;
    return BOTON_LARGO;
  }
  return BOTON_NADA;
}
