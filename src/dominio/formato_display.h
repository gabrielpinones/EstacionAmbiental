#pragma once

#include <stddef.h>
#include <stdint.h>
#include <time.h>

#include "../tipos.h"

// Mapa de carácter a máscara de 7 segmentos (sin punto decimal) para el TM1650.
uint8_t segmentoDe(char c);

// Formatea hasta 4 dígitos (más '.' opcional) en txt:
// "t23.5", "L 45", "r 30", "C 82", "14.05"/"1405", "----", "t---", "--.--".
// Pasar horaLocal == nullptr cuando no hay hora válida.
void formatearDisplay(char* txt, size_t n, VarDisplay v, const Mediciones& m,
                      bool hayMedicion, const struct tm* horaLocal, bool puntoEncendido);
