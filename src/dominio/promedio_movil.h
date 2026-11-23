#pragma once

#include <stdint.h>

#include "../config.h"

// Ventana deslizante de tamaño fijo para el promedio móvil de ruido.
// El llamador es dueño de la instancia; iniciar en cero antes de usar.
struct PromedioMovil {
  uint8_t  datos[N_VENTANAS_RUIDO] = {};
  uint16_t idx                     = 0;
  uint16_t n                       = 0;
  uint32_t suma                    = 0;
};

void    pmAgregar(PromedioMovil& pm, uint8_t valor);
uint8_t pmPromedio(const PromedioMovil& pm);  // devuelve 0 si n == 0
bool    pmLleno(const PromedioMovil& pm);     // true cuando n == N_VENTANAS_RUIDO
