#pragma once

#include "../tipos.h"

// Requiere i2cIniciar() previo. Devuelve true si el HT16K33 respondió en el bus.
bool matrizIniciar();

// Dibuja la cara correspondiente al estado aplicando la orientación de config.h.
void matrizMostrarCara(EstadoConfort e);
