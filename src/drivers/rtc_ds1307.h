#pragma once

#include <time.h>

// El DS1307 almacena la hora en UTC. Requiere i2cIniciar() previo.

// Lee el reloj y valida los campos con fechaValida(); solo modifica epochUtc si devuelve true.
bool rtcLeer(time_t& epochUtc);

// Escribe epochUtc en formato 24 h (CH = 0), relee el DS1307 y compara para confirmar.
bool rtcEscribir(time_t epochUtc);
