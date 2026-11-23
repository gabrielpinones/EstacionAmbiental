#include "fecha.h"

bool bcdValido(uint8_t v) {
  return (v & 0x0F) <= 9 && (v >> 4) <= 9;
}

uint8_t bcdADec(uint8_t v) {
  return static_cast<uint8_t>((v >> 4) * 10 + (v & 0x0F));
}

uint8_t decABcd(uint8_t v) {
  return static_cast<uint8_t>(((v / 10) << 4) | (v % 10));
}

// Días desde 1970-01-01 en calendario gregoriano (algoritmo de H. Hinnant).
int32_t diasDesdeEpoch(int anio, unsigned mes, unsigned dia) {
  anio -= (mes <= 2u) ? 1 : 0;
  const int32_t  era = (anio >= 0 ? anio : anio - 399) / 400;
  const unsigned yoe = static_cast<unsigned>(anio - era * 400);
  const unsigned doy = (153u * (mes > 2u ? mes - 3u : mes + 9u) + 2u) / 5u + dia - 1u;
  const unsigned doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
  return era * 146097 + static_cast<int32_t>(doe) - 719468;
}

static bool esBisiesto(int anio) {
  return (anio % 4 == 0 && anio % 100 != 0) || (anio % 400 == 0);
}

static int diasDelMes(int anio, int mes) {
  static constexpr int DIAS[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (mes == 2 && esBisiesto(anio)) return 29;
  return DIAS[mes - 1];
}

bool fechaValida(int anio, int mes, int dia, int hora, int min, int seg) {
  // El DS1307 guarda el año en 2 dígitos (2000-2099); antes de 2024 se considera sin hora.
  if (anio < 2024 || anio > 2099) return false;
  if (mes < 1 || mes > 12) return false;
  if (dia < 1 || dia > diasDelMes(anio, mes)) return false;
  if (hora < 0 || hora > 23) return false;
  if (min < 0 || min > 59) return false;
  if (seg < 0 || seg > 59) return false;
  return true;
}

time_t epochDesdeFecha(int anio, int mes, int dia, int hora, int min, int seg) {
  int64_t dias = diasDesdeEpoch(anio, static_cast<unsigned>(mes), static_cast<unsigned>(dia));
  int64_t segs = dias * 86400LL + static_cast<int64_t>(hora) * 3600LL +
                 static_cast<int64_t>(min) * 60LL + static_cast<int64_t>(seg);
  return static_cast<time_t>(segs);
}
