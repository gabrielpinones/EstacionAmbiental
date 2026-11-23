#pragma once

// Requiere i2cIniciar() previo. Devuelve true si el TM1650 respondió en el bus.
bool displayIniciar();

// Muestra hasta 4 caracteres; '.' enciende el punto decimal del carácter previo.
// Convierte con segmentoDe() (dominio/formato_display.h) y solo escribe por I2C si cambió.
void displayMostrarTexto(const char* txt);
