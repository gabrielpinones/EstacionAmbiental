#pragma once

#include "../config.h"

// Convierte tensión del divisor del NTC (mV) a °C mediante la ecuación Beta.
// Devuelve NAN si mv no es finito, cae en los márgenes de falla (circuito abierto/corto)
// o la temperatura resultante sale de [TEMP_VALIDA_MIN, TEMP_VALIDA_MAX].
float ntcTemperaturaDesdeMv(float mv, bool ntcHaciaVcc = NTC_HACIA_VCC);
