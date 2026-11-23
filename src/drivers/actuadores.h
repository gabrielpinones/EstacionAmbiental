#pragma once

#include <stdint.h>

#include "../tipos.h"

// Configura pines de botón, buzzer (apagado) y semáforo o RGB según USAR_RGB_6812.
void actuadoresIniciar();

// La selección por #if USAR_RGB_6812 vive exclusivamente en actuadores.cpp.
void semaforoMostrar(EstadoConfort e);

void buzzerEscribir(bool sonar);

enum EventoBoton : uint8_t { BOTON_NADA, BOTON_CORTO, BOTON_LARGO };

// Lectura con antirrebote (estado static en actuadores.cpp):
// BOTON_CORTO al soltar si no fue pulsación larga; BOTON_LARGO una sola vez al cumplir T_PULSACION_LARGA_MS.
EventoBoton botonLeer(uint32_t ahora);
