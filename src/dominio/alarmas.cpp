#include "alarmas.h"

#include <math.h>

#include "../config.h"

// El ruido ya llega filtrado por el promedio móvil, por eso no espera confirmación.
static Alarma alarmas[AL_TOTAL] = {
  {"alarma_ruido_sostenido", "ruido_sostenido",            0,                     false, 0},
  {"alarma_temperatura",     "temperatura_fuera_de_rango", T_CONFIRMAR_ALARMA_MS, false, 0},
  {"alarma_poca_luz",        "poca_iluminacion",           T_CONFIRMAR_ALARMA_MS, false, 0},
};

// Máscara de bits (1 << AL_x) con las alarmas activas al momento de silenciar.
static uint8_t mascaraSilencio = 0;

bool evaluarAlarma(Alarma& a, bool activar, bool desactivar, uint32_t ahora) {
  if (!a.activa) {
    if (!activar) {
      a.tCondicion = ahora;
      return false;
    }
    if (ahora - a.tCondicion < a.confirmarMs) return false;
    a.activa = true;
    return true;
  }
  if (!desactivar) return false;
  a.activa = false;
  a.tCondicion = ahora;
  return true;
}

void alarmasIniciar(uint32_t ahora) {
  for (uint8_t i = 0; i < AL_TOTAL; i++) {
    alarmas[i].activa     = false;
    alarmas[i].tCondicion = ahora;
  }
  mascaraSilencio = 0;
}

uint8_t alarmasEvaluar(const Mediciones& m, const Umbrales& u, bool ruidoListo, uint32_t ahora) {
  uint8_t cambios = 0;

  if (ruidoListo && evaluarAlarma(
          alarmas[AL_RUIDO],
          static_cast<float>(m.ruido) > u.ruidoMax,
          static_cast<float>(m.ruido) <= u.ruidoMax - HIST_RUIDO,
          ahora)) {
    cambios |= static_cast<uint8_t>(1u << AL_RUIDO);
  }

  bool tValida = !isnan(m.temperatura);
  if (evaluarAlarma(
          alarmas[AL_TEMPERATURA],
          tValida && (m.temperatura < u.tempMin || m.temperatura > u.tempMax),
          !tValida || (m.temperatura >= u.tempMin + HIST_TEMP &&
                       m.temperatura <= u.tempMax - HIST_TEMP),
          ahora)) {
    cambios |= static_cast<uint8_t>(1u << AL_TEMPERATURA);
  }

  if (evaluarAlarma(
          alarmas[AL_LUZ],
          static_cast<float>(m.luz) < u.luzMin,
          static_cast<float>(m.luz) >= u.luzMin + HIST_LUZ,
          ahora)) {
    cambios |= static_cast<uint8_t>(1u << AL_LUZ);
  }

  const uint8_t activas = alarmasMascaraActivas();
  if ((cambios & activas) != 0) {
    // Una alarma recién activada siempre vuelve a hacer sonar el buzzer.
    mascaraSilencio = 0;
  }
  // Si se apagan todas las alarmas silenciadas, el silencio se levanta solo.
  mascaraSilencio &= activas;

  return cambios;
}

uint8_t alarmasMascaraActivas() {
  uint8_t mascara = 0;
  for (uint8_t i = 0; i < AL_TOTAL; i++) {
    if (alarmas[i].activa) mascara |= static_cast<uint8_t>(1u << i);
  }
  return mascara;
}

bool alarmasHayActiva() {
  return alarmasMascaraActivas() != 0;
}

const Alarma& alarma(uint8_t i) {
  return alarmas[i];
}

bool silencioPedir(bool silenciar) {
  if (!silenciar) {
    mascaraSilencio = 0;
    return false;
  }
  uint8_t activas = alarmasMascaraActivas();
  if (activas == 0) return false;
  mascaraSilencio = activas;
  return true;
}

bool silencioActivo() {
  return mascaraSilencio != 0;
}

bool buzzerDebeSonar(uint32_t ahora) {
  return alarmasHayActiva() && !silencioActivo() &&
         (ahora % BUZZER_PERIODO_MS) < BUZZER_ENCENDIDO_MS;
}
