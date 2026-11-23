#include "reloj.h"

#include <Arduino.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

#include "esp_sntp.h"

#include "../config.h"
#include "../drivers/rtc_ds1307.h"

static bool ntpPendiente = false;
static bool rtcOk        = false;

// Lo invoca la tarea de SNTP: solo levanta la bandera atómica para que loop() actualice el DS1307
// sin tocar el bus I2C desde otra tarea.
static void alSincronizarNtp(struct timeval*) {
  __atomic_store_n(&ntpPendiente, true, __ATOMIC_RELEASE);
}

// Precondición: redIniciar() ya llamó a WiFi.mode() (configTzTime requiere la pila de red activa)
// e i2cIniciar() ya configuró el bus I2C para poder leer el DS1307.
void relojIniciar() {
  __atomic_store_n(&ntpPendiente, false, __ATOMIC_RELEASE);

  // Primero se inicia SNTP y zona horaria; luego se carga el DS1307 para disponer de hora válida
  // sin Internet hasta que NTP responda.
  sntp_set_time_sync_notification_cb(alSincronizarNtp);
  configTzTime(ZONA_HORARIA, SERVIDOR_NTP1, SERVIDOR_NTP2);

  time_t epochRtc = 0;
  rtcOk = rtcLeer(epochRtc);
  if (rtcOk) {
    struct timeval tv = {};
    tv.tv_sec  = epochRtc;
    tv.tv_usec = 0;
    settimeofday(&tv, nullptr);
  }

  char hora[24];
  relojTexto(hora, sizeof hora);
  Serial.printf("Hora inicial (%s): %s\n", rtcOk ? "DS1307" : "sin RTC, se espera NTP", hora);
}

void relojAtender() {
  if (!__atomic_exchange_n(&ntpPendiente, false, __ATOMIC_ACQ_REL)) return;
  rtcOk = rtcEscribir(time(nullptr));
  Serial.printf("Hora NTP recibida%s\n", rtcOk ? "; DS1307 actualizado" : "; DS1307 no responde");
}

bool relojHoraValida() {
  return time(nullptr) >= EPOCH_MINIMA;
}

uint64_t relojEpochMs() {
  struct timeval tv = {};
  gettimeofday(&tv, nullptr);
  if (tv.tv_sec < EPOCH_MINIMA) return 0;
  const uint64_t msExtra = (tv.tv_usec > 0) ? static_cast<uint64_t>(tv.tv_usec / 1000) : 0ULL;
  return static_cast<uint64_t>(tv.tv_sec) * 1000ULL + msExtra;
}

bool relojHoraLocal(struct tm& destino) {
  const time_t ahora = time(nullptr);
  if (ahora < EPOCH_MINIMA) return false;
  return localtime_r(&ahora, &destino) != nullptr;
}

void relojTexto(char* buf, size_t n) {
  if (buf == nullptr || n == 0) return;
  struct tm t = {};
  if (!relojHoraLocal(t)) {
    strlcpy(buf, "sin hora", n);
    return;
  }
  if (strftime(buf, n, "%Y-%m-%d %H:%M:%S", &t) == 0) {
    buf[0] = '\0';
  }
}

bool relojRtcOk() {
  return rtcOk;
}
