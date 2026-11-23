#include "matriz_ht16k33.h"

#include <stdint.h>
#include <string.h>

#include "../config.h"
#include "i2c_bus.h"

// Una fila por byte; bit 7 = columna izquierda. Orden igual a EstadoConfort.
static constexpr uint8_t CARAS[3][8] = {
  {0b00111100, 0b01000010, 0b10100101, 0b10000001,   // INCOMODO (triste)
   0b10011001, 0b10100101, 0b01000010, 0b00111100},
  {0b00111100, 0b01000010, 0b10100101, 0b10000001,   // ACEPTABLE (neutra)
   0b10111101, 0b10000001, 0b01000010, 0b00111100},
  {0b00111100, 0b01000010, 0b10100101, 0b10000001,   // CONFORTABLE (contenta)
   0b10100101, 0b10011001, 0b01000010, 0b00111100},
};

bool matrizIniciar() {
  if (!i2cPresente(DIR_HT16K33)) return false;
  return i2cEscribirByte(DIR_HT16K33, 0x21) &&  // oscilador encendido
         i2cEscribirByte(DIR_HT16K33, 0x81) &&  // display encendido, sin parpadeo
         i2cEscribirByte(DIR_HT16K33, static_cast<uint8_t>(0xE0U | (BRILLO_MATRIZ & 0x0FU)));
}

void matrizMostrarCara(EstadoConfort e) {
  const uint8_t idx = static_cast<uint8_t>(e);
  if (idx >= 3) return;

  uint8_t filas[8];
  for (uint8_t f = 0; f < 8; ++f) {
    const uint8_t origen = MATRIZ_INVERTIR_FILAS ? static_cast<uint8_t>(7 - f) : f;
    filas[f] = CARAS[idx][origen];
  }

  if constexpr (MATRIZ_TRANSPONER) {
    uint8_t t[8] = {};
    for (uint8_t f = 0; f < 8; ++f) {
      for (uint8_t c = 0; c < 8; ++c) {
        if ((filas[f] & static_cast<uint8_t>(0x80U >> c)) != 0) {
          t[c] |= static_cast<uint8_t>(0x80U >> f);
        }
      }
    }
    memcpy(filas, t, sizeof filas);
  }

  // Dirección inicial 0x00 seguida de los 16 bytes de RAM en una sola transacción.
  uint8_t ram[17] = {};
  for (uint8_t fila = 0; fila < 8; ++fila) {
    uint8_t f = filas[fila];
    if constexpr (MATRIZ_CORREGIR_COLUMNA) {
      f = static_cast<uint8_t>((static_cast<unsigned>(f) >> 1) | (static_cast<unsigned>(f) << 7));
    }
    ram[1 + 2 * fila] = f;  // el byte alto de cada fila no se usa en 8x8
  }
  i2cEscribir(DIR_HT16K33, ram, sizeof ram);
}
