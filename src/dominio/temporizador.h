#pragma once

#include <stdint.h>

// Temporizador no bloqueante seguro ante desbordamiento de uint32_t.
// Devuelve true una vez por período y actualiza ultimo a ahora.
inline bool cada(uint32_t& ultimo, uint32_t periodo, uint32_t ahora) {
  if (ahora - ultimo < periodo) return false;
  ultimo = ahora;
  return true;
}
