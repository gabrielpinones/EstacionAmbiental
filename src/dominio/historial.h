#pragma once

#include <stdint.h>

#include "../tipos.h"

// Dueño del búfer circular de N_HISTORIAL muestras (estado static en historial.cpp).

// Registra una nueva muestra; sobrescribe la más antigua cuando el búfer está lleno.
void historialGuardar(const Mediciones& m);

// Cantidad de muestras válidas almacenadas (0..N_HISTORIAL).
uint16_t historialCantidad();

// Devuelve la muestra en orden cronológico: i = 0 es la más antigua (precondición: i < historialCantidad()).
const Muestra& historialMuestra(uint16_t i);

// Vacía el historial (para pruebas).
void historialReiniciar();
