#pragma once

#include <stddef.h>
#include <stdint.h>
#include <time.h>

// Dueño del estado de sincronización SNTP (bandera atómica) y de rtcOk (static en reloj.cpp).

// Configura ZONA_HORARIA y SNTP (callback mínimo que solo levanta una bandera atómica)
// e intenta cargar la hora inicial desde el DS1307.
void relojIniciar();

// Si llegó una sincronización NTP, actualiza el DS1307 y rtcOk. Llamar desde loop().
void relojAtender();

bool relojHoraValida();

// Marca de tiempo en milisegundos UTC (formato ThingsBoard), o 0 si no hay hora válida.
uint64_t relojEpochMs();

// Rellena destino con la hora local y devuelve true si hay hora válida; false si no.
bool relojHoraLocal(struct tm& destino);

// Escribe "YYYY-MM-DD HH:MM:SS" en hora local o "sin hora" si no hay hora válida.
void relojTexto(char* buf, size_t n);

bool relojRtcOk();
