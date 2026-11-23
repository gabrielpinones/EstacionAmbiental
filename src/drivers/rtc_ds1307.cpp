#include "rtc_ds1307.h"

#include <stdint.h>
#include <time.h>

#include "../config.h"
#include "../dominio/fecha.h"
#include "i2c_bus.h"

bool rtcLeer(time_t& epochUtc) {
  uint8_t r[7];
  if (!i2cLeer(DIR_DS1307, 0x00, r, sizeof r)) return false;
  if ((r[0] & 0x80) != 0) return false;  // bit CH: el reloj está detenido (nunca se configuró)

  const uint8_t bSeg    = static_cast<uint8_t>(r[0] & 0x7F);
  const uint8_t bMin    = static_cast<uint8_t>(r[1] & 0x7F);
  const uint8_t bDia    = static_cast<uint8_t>(r[4] & 0x3F);
  const uint8_t bMes    = static_cast<uint8_t>(r[5] & 0x1F);
  const uint8_t bAnio   = r[6];
  const bool    modo12h = (r[2] & 0x40) != 0;
  const uint8_t bHora   = static_cast<uint8_t>(r[2] & (modo12h ? 0x1F : 0x3F));

  if (!bcdValido(bSeg) || !bcdValido(bMin) || !bcdValido(bHora) ||
      !bcdValido(bDia) || !bcdValido(bMes) || !bcdValido(bAnio)) {
    return false;
  }

  int hora;
  if (modo12h) {
    const uint8_t h12 = bcdADec(bHora);
    if (h12 < 1 || h12 > 12) return false;
    hora = static_cast<int>(h12 % 12) + (((r[2] & 0x20) != 0) ? 12 : 0);
  } else {
    hora = static_cast<int>(bcdADec(bHora));
  }

  const int seg  = static_cast<int>(bcdADec(bSeg));
  const int min  = static_cast<int>(bcdADec(bMin));
  const int dia  = static_cast<int>(bcdADec(bDia));
  const int mes  = static_cast<int>(bcdADec(bMes));
  const int anio = 2000 + static_cast<int>(bcdADec(bAnio));

  if (!fechaValida(anio, mes, dia, hora, min, seg)) return false;

  epochUtc = epochDesdeFecha(anio, mes, dia, hora, min, seg);
  return true;
}

bool rtcEscribir(time_t epochUtc) {
  struct tm t;
  if (gmtime_r(&epochUtc, &t) == nullptr) return false;

  const int anio = t.tm_year + 1900;
  // fechaValida() garantiza 2024 <= anio <= 2099 (rango válido del DS1307).
  if (!fechaValida(anio, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec)) {
    return false;
  }

  const uint8_t datos[8] = {
    0x00,                                           // registro inicial
    decABcd(static_cast<uint8_t>(t.tm_sec)),        // CH = 0: reloj en marcha
    decABcd(static_cast<uint8_t>(t.tm_min)),
    decABcd(static_cast<uint8_t>(t.tm_hour)),       // modo 24 h (bit 6 = 0)
    static_cast<uint8_t>(t.tm_wday + 1),
    decABcd(static_cast<uint8_t>(t.tm_mday)),
    decABcd(static_cast<uint8_t>(t.tm_mon + 1)),
    decABcd(static_cast<uint8_t>(anio - 2000)),
  };
  if (!i2cEscribir(DIR_DS1307, datos, sizeof datos)) return false;

  // Confirma releyendo: tolera hasta +2 s por el avance natural del segundero.
  time_t leido = 0;
  if (!rtcLeer(leido)) return false;
  return leido >= epochUtc && (leido - epochUtc) <= 2;
}
