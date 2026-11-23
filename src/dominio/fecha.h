#pragma once

#include <stdint.h>
#include <time.h>

// True si ambos nibbles de v son dígitos decimales válidos (0-9).
bool bcdValido(uint8_t v);

// Convierte BCD a decimal; precondición: bcdValido(v) (0x00..0x99).
uint8_t bcdADec(uint8_t v);

// Convierte decimal a BCD; precondición: v <= 99.
uint8_t decABcd(uint8_t v);

// Días transcurridos desde 1970-01-01 para una fecha gregoriana válida.
int32_t diasDesdeEpoch(int anio, unsigned mes, unsigned dia);

// Comprueba 2024 <= anio <= 2099 y rangos válidos de calendario y reloj (incluyendo años bisiestos).
bool fechaValida(int anio, int mes, int dia, int hora, int min, int seg);

// Convierte una fecha/hora UTC válida a segundos desde 1970-01-01 00:00:00 UTC.
time_t epochDesdeFecha(int anio, int mes, int dia, int hora, int min, int seg);
