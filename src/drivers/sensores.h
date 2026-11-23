#pragma once

#include <stdint.h>

// Dueño del estado de muestreo de sonido (ventanas, promedio móvil y pico; static en sensores.cpp).

// Configura la resolución del ADC para los sensores analógicos.
void sensoresIniciar();

// Devuelve °C según la ecuación Beta del NTC, o NAN si el sensor está desconectado o fuera de rango.
float sensorTemperatura();

// Devuelve el nivel de luz en % (0-100), respetando LUZ_INVERTIDA.
int sensorLuz();

// Llamar en cada vuelta de loop(): muestrea el micrófono y cierra ventanas de T_VENTANA_SONIDO_MS.
void sonidoMuestrear(uint32_t ahoraMs);

// Promedio móvil del ruido en % (0-100) sobre las ventanas acumuladas.
int sonidoPromedio();

// True cuando el promedio móvil de 10 s (N_VENTANAS_RUIDO ventanas) está completo.
bool sonidoListo();

// Devuelve el pico en % (0-100) registrado desde la última llamada y lo reinicia a 0.
int sonidoPicoYReiniciar();
