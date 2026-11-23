#include "termistor.h"

#include <math.h>

static_assert(NTC_R_FIJA > 0.0f && NTC_R0 > 0.0f && NTC_T0_K > 0.0f && NTC_BETA > 0.0f,
              "Constantes NTC invalidas");
static_assert(VCC_SENSORES_MV > 2.0f * NTC_MV_MARGEN && NTC_MV_MARGEN > 0.0f,
              "Margenes de tension NTC invalidos");

float ntcTemperaturaDesdeMv(float mv, bool ntcHaciaVcc) {
  if (!isfinite(mv) || mv < NTC_MV_MARGEN || mv > VCC_SENSORES_MV - NTC_MV_MARGEN) {
    return NAN;
  }

  const float r = ntcHaciaVcc ? NTC_R_FIJA * (VCC_SENSORES_MV / mv - 1.0f)
                              : NTC_R_FIJA * mv / (VCC_SENSORES_MV - mv);
  if (r <= 0.0f) return NAN;

  const float t = 1.0f / (1.0f / NTC_T0_K + logf(r / NTC_R0) / NTC_BETA) - 273.15f;
  return (!isfinite(t) || t < TEMP_VALIDA_MIN || t > TEMP_VALIDA_MAX) ? NAN : t;
}
