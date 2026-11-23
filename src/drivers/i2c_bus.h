#pragma once

#include <stddef.h>
#include <stdint.h>

// Inicializa el bus I2C en PIN_SDA y PIN_SCL. Llamar antes que cualquier periférico I2C.
void i2cIniciar();

// dir es la dirección I2C de 7 bits; devuelven true si el dispositivo respondió con ACK.
bool i2cEscribir(uint8_t dir, const uint8_t* datos, size_t n);
bool i2cEscribirByte(uint8_t dir, uint8_t dato);

// Escribe el byte de registro y lee exactamente n bytes en destino.
bool i2cLeer(uint8_t dir, uint8_t registro, uint8_t* destino, size_t n);

bool i2cPresente(uint8_t dir);
