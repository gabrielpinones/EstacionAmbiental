#pragma once

#include <stdint.h>

enum EstadoConfort : uint8_t { INCOMODO, ACEPTABLE, CONFORTABLE };
inline constexpr const char* NOMBRE_ESTADO[] = {"incomodo", "aceptable", "confortable"};

enum VarDisplay : uint8_t { VD_TEMPERATURA, VD_LUZ, VD_RUIDO, VD_CONFORT, VD_HORA, VD_TOTAL };
inline constexpr const char* NOMBRE_VAR[] = {"temperatura", "luz", "ruido", "confort", "hora"};

// Límites configurables de confort y alarmas.
struct Umbrales {
  float tempMin;   // °C
  float tempMax;   // °C
  float luzMin;    // % (0-95)
  float ruidoMax;  // % (5-100, sobre el promedio móvil de 10 s)
};

inline constexpr Umbrales UMBRALES_FABRICA = {20.0f, 26.0f, 40.0f, 60.0f};

// Instantánea de lecturas y estado calculado de la estación.
struct Mediciones {
  float         temperatura;  // °C, NAN si el sensor no responde
  int           luz;          // % (0-100)
  int           ruido;        // % (0-100), promedio móvil de 10 s
  int           ruidoInst;    // % (0-100), pico del último segundo
  int           indice;       // 0-100
  EstadoConfort estado;
};

// Estado de una alarma con confirmación temporal.
struct Alarma {
  const char* clave;        // clave JSON en telemetría y /api/estado
  const char* evento;       // prefijo del evento publicado al cambiar de estado
  uint32_t    confirmarMs;  // ms continuos que debe cumplirse la condición antes de activar
  bool        activa;
  uint32_t    tCondicion;   // ms de la última vez que la condición de activación no se cumplió
};

enum : uint8_t { AL_RUIDO, AL_TEMPERATURA, AL_LUZ, AL_TOTAL };

// Muestra compacta para el historial circular.
struct Muestra {
  int16_t temp10;  // décimas de °C; TEMP_SIN_DATO si no hubo lectura válida
  uint8_t luz;     // % (0-100)
  uint8_t ruido;   // % (0-100)
  uint8_t indice;  // 0-100
};

inline constexpr int16_t TEMP_SIN_DATO = INT16_MIN;
