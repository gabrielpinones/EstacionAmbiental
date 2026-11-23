#include "i2c_bus.h"

#include <Wire.h>

#include "../config.h"

#ifdef I2C_BUFFER_LENGTH
static constexpr size_t I2C_TX_MAX = static_cast<size_t>(I2C_BUFFER_LENGTH);
#else
static constexpr size_t I2C_TX_MAX = 128u;
#endif

void i2cIniciar() {
  Wire.begin(PIN_SDA, PIN_SCL);
}

bool i2cEscribir(uint8_t dir, const uint8_t* datos, size_t n) {
  if (n > I2C_TX_MAX) return false;
  if (n > 0 && datos == nullptr) return false;

  // En arduino-esp32 3.x beginTransmission toma un mutex que solo libera endTransmission.
  Wire.beginTransmission(dir);
  const size_t  escritos = (n > 0) ? Wire.write(datos, n) : 0u;
  const uint8_t estado   = Wire.endTransmission();
  return (escritos == n) && (estado == 0);
}

bool i2cEscribirByte(uint8_t dir, uint8_t dato) {
  return i2cEscribir(dir, &dato, 1);
}

bool i2cLeer(uint8_t dir, uint8_t registro, uint8_t* destino, size_t n) {
  if (n > 0 && destino == nullptr) return false;
  // TwoWire::requestFrom(uint8_t, uint8_t) limita a 255 bytes (el búfer por defecto de ESP32 es 128 B).
  if (n > static_cast<size_t>(UINT8_MAX)) return false;

  Wire.beginTransmission(dir);
  Wire.write(registro);
  if (Wire.endTransmission() != 0) return false;
  if (n == 0) return true;

  if (static_cast<size_t>(Wire.requestFrom(dir, static_cast<uint8_t>(n))) != n) return false;
  for (size_t i = 0; i < n; ++i) {
    const int b = Wire.read();
    if (b < 0) return false;
    destino[i] = static_cast<uint8_t>(b);
  }
  return true;
}

bool i2cPresente(uint8_t dir) {
  Wire.beginTransmission(dir);
  return Wire.endTransmission() == 0;
}
