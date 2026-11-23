#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "../src/config.h"
#include "../src/dominio/alarmas.h"
#include "../src/dominio/confort.h"
#include "../src/dominio/fecha.h"
#include "../src/dominio/formato_display.h"
#include "../src/dominio/historial.h"
#include "../src/dominio/promedio_movil.h"
#include "../src/dominio/temporizador.h"
#include "../src/dominio/termistor.h"
#include "../src/dominio/umbrales.h"

static int fallos = 0;

#define OK(cond)                                              \
  do {                                                        \
    if (!(cond)) {                                            \
      printf("FALLA %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      fallos++;                                               \
    }                                                         \
  } while (0)

static void probarConfort() {
  const Umbrales u = UMBRALES_FABRICA;
  auto I = [&](float t, int l, int r) {
    Mediciones m = {t, l, r, 0, 0, ACEPTABLE};
    return calcularIndice(m, u);
  };

  OK(I(23.0f, 60, 20) == 100);
  OK(I(28.0f, 60, 20) == 80);
  OK(I(30.0f, 60, 20) == 60);
  OK(I(NAN,   60, 20) == 60);
  OK(I(23.0f, 20, 20) == 85);
  OK(I(23.0f, 60, 75) == 85);
  OK(I(23.0f,  0, 100) == 40);
  OK(I(18.0f, 60, 20) == 80);

  // Con luz_min = 0 el puntaje de luz no debe dividir por cero.
  const Umbrales uLuzCero = {20.0f, 26.0f, 0.0f, 60.0f};
  const Mediciones mLuzCero = {23.0f, 0, 20, 0, 0, ACEPTABLE};
  OK(calcularIndice(mLuzCero, uLuzCero) == 100);

  // Guarda de margen 0: fuera del límite devuelve 0 sin dividir por cero.
  OK(puntajeMinimo(-1.0f, 0.0f, 0.0f) == 0.0f);
  OK(puntajeMaximo(101.0f, 100.0f, 0.0f) == 0.0f);

  OK(estadoDeIndice(49) == INCOMODO);
  OK(estadoDeIndice(50) == ACEPTABLE);
  OK(estadoDeIndice(74) == ACEPTABLE);
  OK(estadoDeIndice(75) == CONFORTABLE);

  // Histéresis de estado
  EstadoConfort e = ACEPTABLE;
  e = estadoConHisteresis(76, e); OK(e == ACEPTABLE);
  e = estadoConHisteresis(78, e); OK(e == CONFORTABLE);
  e = estadoConHisteresis(73, e); OK(e == CONFORTABLE);
  e = estadoConHisteresis(72, e); OK(e == CONFORTABLE);
  e = estadoConHisteresis(71, e); OK(e == ACEPTABLE);
  e = estadoConHisteresis(30, e); OK(e == INCOMODO);
  e = estadoConHisteresis(76, e); OK(e == ACEPTABLE);
  e = estadoConHisteresis(90, INCOMODO);  OK(e == CONFORTABLE);
  e = estadoConHisteresis(48, ACEPTABLE); OK(e == ACEPTABLE);
  e = estadoConHisteresis(46, ACEPTABLE); OK(e == INCOMODO);

  OK(estadoConAlarmas(CONFORTABLE, false) == CONFORTABLE);
  OK(estadoConAlarmas(CONFORTABLE, true)  == ACEPTABLE);
  OK(estadoConAlarmas(ACEPTABLE, true)    == ACEPTABLE);
  OK(estadoConAlarmas(INCOMODO, true)     == INCOMODO);
}

struct ParCampo {
  const char* clave;
  float       valor;
};

struct ContextoCampos {
  const ParCampo* pares;
  size_t          n;
};

static bool lectorPrueba(const char* clave, float& valor, void* contexto) {
  const ContextoCampos* ctx = static_cast<const ContextoCampos*>(contexto);
  for (size_t i = 0; i < ctx->n; i++) {
    if (strcmp(ctx->pares[i].clave, clave) == 0) {
      valor = ctx->pares[i].valor;
      return true;
    }
  }
  return false;
}

static void probarUmbrales() {
  OK(validarUmbrales(UMBRALES_FABRICA) == nullptr);
  OK(validarUmbrales({20.0f, 26.0f, 95.0f, 60.0f}) == nullptr);
  OK(validarUmbrales({20.0f, 22.0f, 40.0f, 60.0f}) == nullptr);
  OK(validarUmbrales({0.0f, 50.0f, 0.0f, 5.0f}) == nullptr);
  OK(validarUmbrales({0.0f, 50.0f, 95.0f, 100.0f}) == nullptr);

  const char* err = validarUmbrales({20.0f, 26.0f, 96.0f, 60.0f});
  OK(err != nullptr && strcmp(err, "luz_min fuera de 0-95") == 0);

  err = validarUmbrales({20.0f, 26.0f, -1.0f, 60.0f});
  OK(err != nullptr && strcmp(err, "luz_min fuera de 0-95") == 0);

  err = validarUmbrales({20.0f, 21.5f, 40.0f, 60.0f});
  OK(err != nullptr && strcmp(err, "temp_max debe superar a temp_min en al menos 2 C") == 0);

  err = validarUmbrales({-0.5f, 26.0f, 40.0f, 60.0f});
  OK(err != nullptr && strcmp(err, "temperatura fuera de 0-50 C") == 0);

  err = validarUmbrales({20.0f, 50.5f, 40.0f, 60.0f});
  OK(err != nullptr && strcmp(err, "temperatura fuera de 0-50 C") == 0);

  err = validarUmbrales({20.0f, 26.0f, 40.0f, 4.0f});
  OK(err != nullptr && strcmp(err, "ruido_max fuera de 5-100") == 0);

  err = validarUmbrales({20.0f, 26.0f, 40.0f, 101.0f});
  OK(err != nullptr && strcmp(err, "ruido_max fuera de 5-100") == 0);

  err = validarUmbrales({NAN, 26.0f, 40.0f, 60.0f});
  OK(err != nullptr && strcmp(err, "valor no numerico") == 0);

  err = validarUmbrales({20.0f, INFINITY, 40.0f, 60.0f});
  OK(err != nullptr && strcmp(err, "valor no numerico") == 0);

  // Redondeo por paso
  const Umbrales red = redondearUmbrales({20.3f, 26.2f, 40.4f, 60.6f});
  OK(fabsf(red.tempMin  - 20.5f) < 1e-5f);
  OK(fabsf(red.tempMax  - 26.0f) < 1e-5f);
  OK(fabsf(red.luzMin   - 40.0f) < 1e-5f);
  OK(fabsf(red.ruidoMax - 61.0f) < 1e-5f);

  const Umbrales redNan = redondearUmbrales({NAN, 26.0f, 40.0f, 60.0f});
  OK(isnan(redNan.tempMin));
  OK(validarUmbrales(redNan) != nullptr);

  // Parseo estricto de flotantes
  float v = 99.0f;
  OK( parsearFloatEstricto("20.5", v) && fabsf(v - 20.5f) < 1e-5f);
  OK( parsearFloatEstricto(" 21 ", v) && fabsf(v - 21.0f) < 1e-5f);
  OK( parsearFloatEstricto("\t22.5\t", v) && fabsf(v - 22.5f) < 1e-5f);
  OK( parsearFloatEstricto("1e1", v)  && fabsf(v - 10.0f) < 1e-5f);
  OK(!parsearFloatEstricto("", v));
  OK(!parsearFloatEstricto("   ", v));
  OK(!parsearFloatEstricto(nullptr, v));
  OK( parsearFloatEstricto("abc", v)  && isnan(v));
  OK( parsearFloatEstricto("20,5", v) && isnan(v));
  OK( parsearFloatEstricto("20.5x", v) && isnan(v));

  // Carga parcial desde tabla de campos
  const ParCampo pares[] = {
    {"temp_min",  18.5f},
    {"ruido_max", 70.0f},
  };
  ContextoCampos ctx = {pares, sizeof(pares) / sizeof(pares[0])};
  const Umbrales desde = umbralesDesdeCampos(UMBRALES_FABRICA, lectorPrueba, &ctx);
  OK(fabsf(desde.tempMin  - 18.5f) < 1e-5f);
  OK(fabsf(desde.tempMax  - UMBRALES_FABRICA.tempMax) < 1e-5f);
  OK(fabsf(desde.luzMin   - UMBRALES_FABRICA.luzMin) < 1e-5f);
  OK(fabsf(desde.ruidoMax - 70.0f) < 1e-5f);

  // CRC-32 IEEE estándar
  static const uint8_t VECTOR_CRC[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
  OK(crc32(VECTOR_CRC, sizeof(VECTOR_CRC)) == 0xCBF43926u);
  OK(crc32(VECTOR_CRC, 0) == 0u);

  // Empaquetado y validación de blob NVS
  const BlobUmbrales blob = crearBlob(UMBRALES_FABRICA);
  OK(blob.reservado == 0);
  OK(blobValido(blob, sizeof(blob)));
  OK(!blobValido(blob, sizeof(blob) - 1));
  OK(!blobValido(blob, sizeof(blob) + 1));
  OK(!blobValido(blob, 0));

  BlobUmbrales blobVer = blob;
  blobVer.version = static_cast<uint16_t>(UMBRALES_VERSION_BLOB + 1u);
  OK(!blobValido(blobVer, sizeof(blobVer)));
  blobVer.crc = crc32(reinterpret_cast<const uint8_t*>(&blobVer), offsetof(BlobUmbrales, crc));
  OK(!blobValido(blobVer, sizeof(blobVer)));

  BlobUmbrales blobRes = blob;
  blobRes.reservado = 1;
  OK(!blobValido(blobRes, sizeof(blobRes)));
  blobRes.crc = crc32(reinterpret_cast<const uint8_t*>(&blobRes), offsetof(BlobUmbrales, crc));
  OK(!blobValido(blobRes, sizeof(blobRes)));

  BlobUmbrales blobByte = blob;
  uint8_t* bytes = reinterpret_cast<uint8_t*>(&blobByte);
  bytes[offsetof(BlobUmbrales, umbrales) + 2] ^= 0x01u;
  OK(!blobValido(blobByte, sizeof(blobByte)));

  BlobUmbrales blobCrc = blob;
  blobCrc.crc ^= 0x80000000u;
  OK(!blobValido(blobCrc, sizeof(blobCrc)));

  const BlobUmbrales blobInv = crearBlob({20.0f, 21.0f, 40.0f, 60.0f});
  OK(!blobValido(blobInv, sizeof(blobInv)));
}

static void probarAlarmas() {
  // Confirmación temporal de 3 s y activación inmediata (confirmarMs == 0)
  Alarma a = {"x", "x", T_CONFIRMAR_ALARMA_MS, false, 0};
  OK(!evaluarAlarma(a, false, true,  1000));
  OK(!evaluarAlarma(a, true,  false, 2000));
  OK(!evaluarAlarma(a, true,  false, 3999));
  OK( evaluarAlarma(a, true,  false, 4000) && a.activa);
  OK(!evaluarAlarma(a, false, false, 5000) && a.activa);
  OK( evaluarAlarma(a, false, true,  6000) && !a.activa);
  OK(!evaluarAlarma(a, true,  false, 6500));

  // Excursión intermitente de menos de 3 s reinicia el conteo de confirmación
  Alarma inter = {"i", "i", T_CONFIRMAR_ALARMA_MS, false, 0};
  OK(!evaluarAlarma(inter, false, true,  1000));
  OK(!evaluarAlarma(inter, true,  false, 3500));
  OK(!evaluarAlarma(inter, false, true,  3600));
  OK(!evaluarAlarma(inter, true,  false, 5000));
  OK(!evaluarAlarma(inter, true,  false, 6599));
  OK( evaluarAlarma(inter, true,  false, 6600) && inter.activa);

  // Rollover de millis() (uint32_t) durante la confirmación
  Alarma roll = {"o", "o", T_CONFIRMAR_ALARMA_MS, false, 0};
  OK(!evaluarAlarma(roll, false, true,  0xFFFFF800u));
  OK(!evaluarAlarma(roll, true,  false, 0xFFFFFF00u));
  OK(!evaluarAlarma(roll, true,  false, 0x000003B7u));
  OK( evaluarAlarma(roll, true,  false, 0x000003B8u) && roll.activa);

  Alarma r = {"r", "r", 0, false, 0};
  OK(evaluarAlarma(r, true, false, 100) && r.activa);

  const Umbrales u = UMBRALES_FABRICA;  // T 20-26, luz >= 40, ruido <= 60

  // Con ruidoListo = false no se toca AL_RUIDO
  alarmasIniciar(1000);
  const Mediciones mRuido = {23.0f, 60, 80, 80, 70, ACEPTABLE};
  uint8_t cambios = alarmasEvaluar(mRuido, u, false, 2000);
  OK(cambios == 0);
  OK(!alarma(AL_RUIDO).activa);
  OK(!alarmasHayActiva());

  cambios = alarmasEvaluar(mRuido, u, true, 3000);
  OK(cambios == static_cast<uint8_t>(1u << AL_RUIDO));
  OK(alarma(AL_RUIDO).activa);

  // Silencio integrado dentro de alarmasEvaluar():
  // 1) Silenciar sin alarmas no hace nada.
  alarmasIniciar(0);
  OK(!silencioPedir(true));
  OK(!silencioActivo());
  OK(!buzzerDebeSonar(50));

  // 2) Silenciar con A (ruido) activa calla el buzzer.
  cambios = alarmasEvaluar(mRuido, u, true, 1000);
  OK(cambios == static_cast<uint8_t>(1u << AL_RUIDO));
  OK(alarma(AL_RUIDO).activa);
  OK(buzzerDebeSonar(1050));
  OK(!buzzerDebeSonar(1200));
  OK(silencioPedir(true));
  OK(silencioActivo());
  OK(!buzzerDebeSonar(1050));

  // 3) Si se activa B (luz, 3 s de confirmación) el silencio se levanta solo.
  const Mediciones mAyB = {23.0f, 20, 80, 80, 50, ACEPTABLE};
  cambios = alarmasEvaluar(mAyB, u, true, 3999);
  OK(cambios == 0);
  OK(silencioActivo());
  OK(!buzzerDebeSonar(3050));

  cambios = alarmasEvaluar(mAyB, u, true, 4000);
  OK(cambios == static_cast<uint8_t>(1u << AL_LUZ));
  OK(alarma(AL_LUZ).activa);
  OK(!silencioActivo());
  OK(buzzerDebeSonar(4050));

  // 4) Si A se apaga (mientras B sigue silenciada) y se vuelve a activar, suena.
  OK(silencioPedir(true));
  OK(silencioActivo());
  const Mediciones mSoloB = {23.0f, 20, 50, 50, 70, ACEPTABLE};
  cambios = alarmasEvaluar(mSoloB, u, true, 5000);
  OK(cambios == static_cast<uint8_t>(1u << AL_RUIDO));
  OK(!alarma(AL_RUIDO).activa && alarma(AL_LUZ).activa);
  OK(silencioActivo());
  OK(!buzzerDebeSonar(5050));

  cambios = alarmasEvaluar(mAyB, u, true, 6000);
  OK(cambios == static_cast<uint8_t>(1u << AL_RUIDO));
  OK(alarma(AL_RUIDO).activa);
  OK(!silencioActivo());
  OK(buzzerDebeSonar(6050));

  // 5) Si se apagan todas las alarmas, el silencio se levanta.
  OK(silencioPedir(true));
  OK(silencioActivo());
  const Mediciones mNormal = {23.0f, 50, 50, 50, 100, CONFORTABLE};
  cambios = alarmasEvaluar(mNormal, u, true, 7000);
  OK(cambios == static_cast<uint8_t>((1u << AL_RUIDO) | (1u << AL_LUZ)));
  OK(!alarmasHayActiva());
  OK(!silencioActivo());

  // Reactivación manual del buzzer
  OK(alarmasEvaluar(mRuido, u, true, 8000) == static_cast<uint8_t>(1u << AL_RUIDO));
  OK(silencioPedir(true) && silencioActivo());
  OK(!silencioPedir(false) && !silencioActivo());
  OK(buzzerDebeSonar(8050));

  // Alarma de temperatura (rama caliente): histéresis y desactivación con NAN
  alarmasIniciar(10000);
  const Mediciones mCalor = {28.0f, 60, 20, 20, 80, ACEPTABLE};
  OK(alarmasEvaluar(mCalor, u, true, 12999) == 0);
  OK(alarmasEvaluar(mCalor, u, true, 13000) == static_cast<uint8_t>(1u << AL_TEMPERATURA));
  const Mediciones mBordeT = {25.8f, 60, 20, 20, 100, CONFORTABLE};
  OK(alarmasEvaluar(mBordeT, u, true, 14000) == 0 && alarma(AL_TEMPERATURA).activa);
  const Mediciones mNanT = {NAN, 60, 20, 20, 60, ACEPTABLE};
  OK(alarmasEvaluar(mNanT, u, true, 15000) == static_cast<uint8_t>(1u << AL_TEMPERATURA));
  OK(!alarma(AL_TEMPERATURA).activa);

  // Alarma de temperatura (rama fría): 19.5 activa tras 3 s, 20.4 mantiene, 20.5 apaga
  alarmasIniciar(20000);
  const Mediciones mFrio = {19.5f, 60, 20, 20, 95, CONFORTABLE};
  OK(alarmasEvaluar(mFrio, u, true, 22999) == 0 && !alarma(AL_TEMPERATURA).activa);
  OK(alarmasEvaluar(mFrio, u, true, 23000) == static_cast<uint8_t>(1u << AL_TEMPERATURA));
  OK(alarma(AL_TEMPERATURA).activa);
  const Mediciones mFrioMantiene = {20.4f, 60, 20, 20, 100, CONFORTABLE};
  OK(alarmasEvaluar(mFrioMantiene, u, true, 24000) == 0 && alarma(AL_TEMPERATURA).activa);
  const Mediciones mFrioApaga = {20.5f, 60, 20, 20, 100, CONFORTABLE};
  OK(alarmasEvaluar(mFrioApaga, u, true, 25000) == static_cast<uint8_t>(1u << AL_TEMPERATURA));
  OK(!alarma(AL_TEMPERATURA).activa);

  // Borde de luz con luz_min = 95: 94 activa tras 3 s, 99 mantiene, 100 apaga
  const Umbrales uLuz95 = {20.0f, 26.0f, 95.0f, 60.0f};
  alarmasIniciar(30000);
  const Mediciones mLuz94 = {23.0f, 94, 20, 20, 99, CONFORTABLE};
  OK(alarmasEvaluar(mLuz94, uLuz95, true, 32999) == 0 && !alarma(AL_LUZ).activa);
  OK(alarmasEvaluar(mLuz94, uLuz95, true, 33000) == static_cast<uint8_t>(1u << AL_LUZ));
  OK(alarma(AL_LUZ).activa);
  const Mediciones mLuz99 = {23.0f, 99, 20, 20, 100, CONFORTABLE};
  OK(alarmasEvaluar(mLuz99, uLuz95, true, 34000) == 0 && alarma(AL_LUZ).activa);
  const Mediciones mLuz100 = {23.0f, 100, 20, 20, 100, CONFORTABLE};
  OK(alarmasEvaluar(mLuz100, uLuz95, true, 35000) == static_cast<uint8_t>(1u << AL_LUZ));
  OK(!alarma(AL_LUZ).activa);

  // Histéresis de ruido con ruido_max = 60: 61 activa, 56 mantiene, 55 apaga
  alarmasIniciar(40000);
  const Mediciones mRuido60 = {23.0f, 60, 60, 60, 100, CONFORTABLE};
  OK(alarmasEvaluar(mRuido60, u, true, 41000) == 0 && !alarma(AL_RUIDO).activa);
  const Mediciones mRuido61 = {23.0f, 60, 61, 61, 99, CONFORTABLE};
  OK(alarmasEvaluar(mRuido61, u, true, 42000) == static_cast<uint8_t>(1u << AL_RUIDO));
  OK(alarma(AL_RUIDO).activa);
  const Mediciones mRuido56 = {23.0f, 60, 56, 56, 100, CONFORTABLE};
  OK(alarmasEvaluar(mRuido56, u, true, 43000) == 0 && alarma(AL_RUIDO).activa);
  const Mediciones mRuido55 = {23.0f, 60, 55, 55, 100, CONFORTABLE};
  OK(alarmasEvaluar(mRuido55, u, true, 44000) == static_cast<uint8_t>(1u << AL_RUIDO));
  OK(!alarma(AL_RUIDO).activa);
}

static void probarFechas() {
  OK( bcdValido(0x00));
  OK( bcdValido(0x59));
  OK( bcdValido(0x99));
  OK(!bcdValido(0x5A));
  OK(!bcdValido(0xA0));
  OK(!bcdValido(0xFF));

  int malasBcd = 0;
  for (uint8_t v = 0; v < 100; v++) {
    const uint8_t b = decABcd(v);
    if (!bcdValido(b) || bcdADec(b) != v) malasBcd++;
  }
  OK(malasBcd == 0);
  OK(decABcd(59) == 0x59 && bcdADec(0x24) == 24);

  // Comparación de diasDesdeEpoch y epochDesdeFecha contra gmtime (2024-2035)
  int malas = 0;
  for (int64_t t = 1704067200LL; t < 2051222400LL; t += 86400LL * 7 + 3671) {
    time_t tt = static_cast<time_t>(t);
    const struct tm* g = gmtime(&tt);
    if (g == nullptr) {
      malas++;
      continue;
    }
    int64_t e1 = static_cast<int64_t>(
                     diasDesdeEpoch(g->tm_year + 1900,
                                    static_cast<unsigned>(g->tm_mon + 1),
                                    static_cast<unsigned>(g->tm_mday))) *
                     86400LL +
                 static_cast<int64_t>(g->tm_hour) * 3600LL +
                 static_cast<int64_t>(g->tm_min) * 60LL +
                 static_cast<int64_t>(g->tm_sec);
    time_t e2 = epochDesdeFecha(g->tm_year + 1900, g->tm_mon + 1, g->tm_mday,
                                g->tm_hour, g->tm_min, g->tm_sec);
    if (e1 != t || static_cast<int64_t>(e2) != t) malas++;
  }
  OK(malas == 0);
  OK(epochDesdeFecha(2024, 1, 1, 0, 0, 0) == EPOCH_MINIMA);

  // Validación de fechas y bisiestos
  OK( fechaValida(2028, 2, 29, 12, 30, 0));
  OK(!fechaValida(2027, 2, 29, 12, 30, 0));
  OK(!fechaValida(2026, 6, 15, 24,  0, 0));
  OK(!fechaValida(2023, 12, 31, 23, 59, 59));
  OK(!fechaValida(2100, 1,  1,  0,  0, 0));
  OK( fechaValida(2099, 12, 31, 23, 59, 59));
  OK(!fechaValida(2026, 4, 31, 10,  0, 0));
  OK(!fechaValida(2026, 0, 10,  0,  0, 0));
  OK(!fechaValida(2026, 13, 10, 0,  0, 0));
  OK(!fechaValida(2026, 1,  0,  0,  0, 0));
  OK(!fechaValida(2026, 1,  1,  0, 60, 0));
  OK(!fechaValida(2026, 1,  1,  0,  0, 60));
  OK(!fechaValida(2026, 1,  1, -1,  0, 0));
}

static void probarNtc() {
  // A 25 °C el divisor con R_fija == R0 da Vcc/2 (1650 mV) en ambas polaridades.
  OK(fabsf(ntcTemperaturaDesdeMv(1650.0f, true)  - 25.0f) < 0.01f);
  OK(fabsf(ntcTemperaturaDesdeMv(1650.0f, false) - 25.0f) < 0.01f);
  OK(fabsf(ntcTemperaturaDesdeMv(1650.0f)        - 25.0f) < 0.01f);

  // Al subir la tensión: con NTC hacia Vcc sube la temperatura; hacia GND baja.
  OK(ntcTemperaturaDesdeMv(2000.0f, true)  > 25.0f);
  OK(ntcTemperaturaDesdeMv(2000.0f, false) < 25.0f);
  OK(ntcTemperaturaDesdeMv(1200.0f, true)  < 25.0f);
  OK(ntcTemperaturaDesdeMv(1200.0f, false) > 25.0f);

  // Márgenes de circuito abierto/corto y entrada no finita
  OK(isnan(ntcTemperaturaDesdeMv(10.0f, true)));
  OK(isnan(ntcTemperaturaDesdeMv(10.0f, false)));
  OK(isnan(ntcTemperaturaDesdeMv(VCC_SENSORES_MV - 10.0f, true)));
  OK(isnan(ntcTemperaturaDesdeMv(NAN, true)));

  // Tensiones dentro de márgenes cuya temperatura sale de [TEMP_VALIDA_MIN, TEMP_VALIDA_MAX]
  OK(isnan(ntcTemperaturaDesdeMv(100.0f,  true)));
  OK(isnan(ntcTemperaturaDesdeMv(3100.0f, true)));
  OK(isnan(ntcTemperaturaDesdeMv(100.0f,  false)));
  OK(isnan(ntcTemperaturaDesdeMv(3100.0f, false)));
}

static void probarTemporizador() {
  uint32_t ultimo = 1000u;
  OK(!cada(ultimo, 500u, 1499u) && ultimo == 1000u);
  OK( cada(ultimo, 500u, 1500u) && ultimo == 1500u);
  OK(!cada(ultimo, 500u, 1999u) && ultimo == 1500u);

  // Rollover de uint32_t: (0x00000020 - 0xFFFFFFF0) == 0x30 >= 0x20
  uint32_t uRoll = 0xFFFFFFF0u;
  OK(!cada(uRoll, 0x20u, 0x0000000Fu) && uRoll == 0xFFFFFFF0u);
  OK( cada(uRoll, 0x20u, 0x00000020u) && uRoll == 0x00000020u);
}

static void probarDisplay() {
  OK(segmentoDe('8') == 0x7F && segmentoDe('t') == 0x78);
  OK(segmentoDe('0') == 0x3F && segmentoDe('L') == 0x38);
  OK(segmentoDe('r') == 0x50 && segmentoDe('C') == 0x39);
  OK(segmentoDe('-') == 0x40 && segmentoDe('E') == 0x79);
  OK(segmentoDe(' ') == 0x00 && segmentoDe('?') == 0x00);

  char b[12];
  const Mediciones m = {23.46f, 45, 30, 50, 82, CONFORTABLE};

  formatearDisplay(b, sizeof(b), VD_TEMPERATURA, m, true, nullptr, true);
  OK(strcmp(b, "t23.5") == 0);

  const Mediciones mCorta = {5.0f, 100, 0, 0, 100, CONFORTABLE};
  formatearDisplay(b, sizeof(b), VD_TEMPERATURA, mCorta, true, nullptr, true);
  OK(strcmp(b, "t 5.0") == 0);

  const Mediciones mNan = {NAN, 45, 30, 50, 60, ACEPTABLE};
  formatearDisplay(b, sizeof(b), VD_TEMPERATURA, mNan, true, nullptr, true);
  OK(strcmp(b, "t---") == 0);

  formatearDisplay(b, sizeof(b), VD_LUZ, m, true, nullptr, true);
  OK(strcmp(b, "L 45") == 0);

  formatearDisplay(b, sizeof(b), VD_LUZ, mCorta, true, nullptr, true);
  OK(strcmp(b, "L100") == 0);

  formatearDisplay(b, sizeof(b), VD_RUIDO, m, true, nullptr, true);
  OK(strcmp(b, "r 30") == 0);

  formatearDisplay(b, sizeof(b), VD_CONFORT, m, true, nullptr, true);
  OK(strcmp(b, "C 82") == 0);

  // Sin medición todavía: todas las variables de sensores muestran "----"
  const VarDisplay varsMed[] = {VD_TEMPERATURA, VD_LUZ, VD_RUIDO, VD_CONFORT};
  for (VarDisplay v : varsMed) {
    formatearDisplay(b, sizeof(b), v, m, false, nullptr, true);
    OK(strcmp(b, "----") == 0);
  }

  // Hora: con horaLocal == nullptr y con hora válida (con y sin punto)
  formatearDisplay(b, sizeof(b), VD_HORA, m, false, nullptr, true);
  OK(strcmp(b, "--.--") == 0);

  struct tm lt = {};
  lt.tm_hour = 14;
  lt.tm_min  = 5;
  formatearDisplay(b, sizeof(b), VD_HORA, m, false, &lt, true);
  OK(strcmp(b, "14.05") == 0);

  formatearDisplay(b, sizeof(b), VD_HORA, m, true, &lt, false);
  OK(strcmp(b, "1405") == 0);
}

static void probarHistorial() {
  historialReiniciar();
  OK(historialCantidad() == 0);

  const Mediciones mNan = {NAN, 10, 20, 20, 30, INCOMODO};
  historialGuardar(mNan);
  OK(historialCantidad() == 1);
  OK(historialMuestra(0).temp10 == TEMP_SIN_DATO);
  OK(historialMuestra(0).luz == 10 && historialMuestra(0).ruido == 20 &&
     historialMuestra(0).indice == 30);

  // Dar la vuelta al búfer circular y verificar orden cronológico
  historialReiniciar();
  const uint16_t extra = 25;
  const uint16_t total = static_cast<uint16_t>(N_HISTORIAL + extra);
  for (uint16_t k = 0; k < total; k++) {
    Mediciones mk = {
      static_cast<float>(k) * 0.5f,
      static_cast<int>(k % 101),
      static_cast<int>((k * 2) % 101),
      0,
      static_cast<int>((k * 3) % 101),
      ACEPTABLE,
    };
    historialGuardar(mk);
  }
  OK(historialCantidad() == N_HISTORIAL);

  int malas = 0;
  for (uint16_t i = 0; i < N_HISTORIAL; i++) {
    uint16_t k = static_cast<uint16_t>(extra + i);
    const Muestra& s = historialMuestra(i);
    if (s.temp10 != static_cast<int16_t>(k * 5) ||
        s.luz    != static_cast<uint8_t>(k % 101) ||
        s.ruido  != static_cast<uint8_t>((k * 2) % 101) ||
        s.indice != static_cast<uint8_t>((k * 3) % 101)) {
      malas++;
    }
  }
  OK(malas == 0);
}

static void probarPromedioMovil() {
  PromedioMovil pm{};
  OK(pmPromedio(pm) == 0);
  OK(!pmLleno(pm));

  pmAgregar(pm, 20);
  pmAgregar(pm, 40);
  pmAgregar(pm, 60);
  OK(pmPromedio(pm) == 40);
  OK(!pmLleno(pm));

  pm = {};
  for (uint16_t i = 0; i < N_VENTANAS_RUIDO; i++) pmAgregar(pm, 80);
  OK(pmLleno(pm));
  OK(pmPromedio(pm) == 80);

  for (uint16_t i = 0; i < N_VENTANAS_RUIDO / 2; i++) pmAgregar(pm, 0);
  OK(pmLleno(pm));
  OK(pmPromedio(pm) == 40);

  for (uint16_t i = 0; i < N_VENTANAS_RUIDO / 2; i++) pmAgregar(pm, 0);
  OK(pmLleno(pm));
  OK(pmPromedio(pm) == 0);
}

int main() {
  probarConfort();
  probarUmbrales();
  probarAlarmas();
  probarFechas();
  probarNtc();
  probarTemporizador();
  probarDisplay();
  probarHistorial();
  probarPromedioMovil();

  if (fallos == 0) {
    printf("todo OK\n");
  } else {
    printf("%d FALLOS\n", fallos);
  }
  return fallos;
}
