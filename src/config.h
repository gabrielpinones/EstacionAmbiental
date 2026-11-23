#pragma once

#include <stddef.h>
#include <stdint.h>
#include <time.h>

// 0: módulo semáforo (Traffic Lights). 1: módulo RGB 6812.
// Se mantiene como macro porque se evalúa con #if en actuadores.cpp.
#define USAR_RGB_6812 0

// ---------- Pines ----------
inline constexpr uint8_t PIN_SDA      = 21;
inline constexpr uint8_t PIN_SCL      = 22;
inline constexpr uint8_t PIN_NTC      = 36;
inline constexpr uint8_t PIN_LUZ      = 34;
inline constexpr uint8_t PIN_SONIDO   = 35;
inline constexpr uint8_t PIN_BOTON    = 32;
inline constexpr uint8_t PIN_BUZZER   = 13;
inline constexpr uint8_t PIN_ROJO     = 25;
inline constexpr uint8_t PIN_AMARILLO = 26;
inline constexpr uint8_t PIN_VERDE    = 27;
inline constexpr uint8_t PIN_RGB      = 27;
inline constexpr uint8_t RGB_N_LEDS   = 1;

// Niveles lógicos como enteros (0 = LOW, 1 = HIGH) para no depender de Arduino.h.
inline constexpr int NIVEL_BOTON_PRESIONADO = 0;  // botón con INPUT_PULLUP (activo en bajo)
inline constexpr int NIVEL_BUZZER_ON        = 1;  // buzzer activo en alto

// ---------- Direcciones I2C (7 bits) ----------
inline constexpr uint8_t DIR_HT16K33     = 0x70;
inline constexpr uint8_t DIR_DS1307      = 0x68;
inline constexpr uint8_t DIR_TM1650_CTRL = 0x24;  // comando 0x48 del datasheet
inline constexpr uint8_t DIR_TM1650_DIG0 = 0x34;  // dígitos 0x68, 0x6A, 0x6C, 0x6E

// Orientación de la matriz 8x8 (caras simétricas horizontalmente).
inline constexpr bool MATRIZ_INVERTIR_FILAS   = false;  // la cara se ve de cabeza
inline constexpr bool MATRIZ_TRANSPONER       = false;  // la cara se ve girada 90°
inline constexpr bool MATRIZ_CORREGIR_COLUMNA = false;  // corrida una columna (cableado tipo Adafruit)

inline constexpr uint8_t BRILLO_MATRIZ  = 6;  // 0-15 (HT16K33)
inline constexpr uint8_t BRILLO_DISPLAY = 4;  // 1-8 (TM1650)

// ---------- Sensores y ADC ----------
inline constexpr uint8_t ADC_BITS        = 12;
inline constexpr int     ADC_MAX         = (1 << ADC_BITS) - 1;  // cuentas máximas del ADC
inline constexpr uint8_t MUESTRAS_ADC    = 16;        // lecturas promediadas por muestra
inline constexpr float   VCC_SENSORES_MV = 3300.0f;   // alimentación de los módulos analógicos (mV)
inline constexpr float   NTC_R_FIJA      = 10000.0f;  // resistencia fija del divisor (ohm)
inline constexpr float   NTC_R0          = 10000.0f;  // MF52AT: 10 kOhm a 25 °C
inline constexpr float   NTC_T0_K        = 298.15f;   // 25 °C en kelvin
inline constexpr float   NTC_BETA        = 3950.0f;
inline constexpr float   NTC_MV_MARGEN   = 20.0f;     // margen en extremos (mV) para detectar circuito abierto o corto
inline constexpr bool    NTC_HACIA_VCC   = true;      // true: NTC entre V y S; false: entre S y G
inline constexpr float   TEMP_VALIDA_MIN = -20.0f;    // °C; fuera de rango se reporta NAN
inline constexpr float   TEMP_VALIDA_MAX = 80.0f;     // °C
inline constexpr bool    LUZ_INVERTIDA   = false;     // true si la lectura baja cuando hay más luz
inline constexpr int     SONIDO_PP_MAX   = 1500;      // cuentas ADC pico a pico equivalentes a 100 %

// ---------- Tiempos ----------
inline constexpr uint32_t T_SENSORES_MS         = 1000;
inline constexpr uint32_t T_HISTORIAL_MS        = 5000;
inline constexpr uint32_t T_TELEMETRIA_MS       = 10000;
inline constexpr uint32_t T_DISPLAY_MS          = 200;
inline constexpr uint32_t T_PARPADEO_PUNTO_MS   = 500;
inline constexpr uint32_t T_LOG_MS              = 5000;
inline constexpr uint32_t T_VENTANA_SONIDO_MS   = 100;    // ventana de amplitud pico a pico
inline constexpr uint32_t T_MUESTRA_SONIDO_US   = 250;    // 4 kHz de muestreo del micrófono
inline constexpr uint32_t T_REINTENTO_WIFI_MS   = 30000;
inline constexpr uint32_t T_REINTENTO_MQTT_MS   = 5000;
inline constexpr uint32_t T_ANTIRREBOTE_MS      = 30;
inline constexpr uint32_t T_PULSACION_LARGA_MS  = 1500;
inline constexpr uint32_t T_CONFIRMAR_ALARMA_MS = 3000;

inline constexpr uint32_t BUZZER_PERIODO_MS   = 1000;
inline constexpr uint32_t BUZZER_ENCENDIDO_MS = 150;

inline constexpr uint16_t N_VENTANAS_RUIDO = 100;  // 100 ventanas × 100 ms = promedio móvil de 10 s
inline constexpr uint16_t N_HISTORIAL      = 120;  // 120 muestras × 5 s = 10 minutos

// ---------- Índice de confort y alarmas ----------
inline constexpr float PESO_TEMP    = 0.4f;
inline constexpr float PESO_LUZ     = 0.3f;
inline constexpr float PESO_RUIDO   = 0.3f;
inline constexpr float MARGEN_TEMP  = 4.0f;   // °C fuera del rango para llegar a puntaje 0
inline constexpr float MARGEN_RUIDO = 30.0f;  // puntos sobre ruido_max para llegar a 0

inline constexpr int LIMITE_ACEPTABLE   = 50;  // índice < 50: incómodo
inline constexpr int LIMITE_CONFORTABLE = 75;  // índice >= 75: confortable
inline constexpr int HISTERESIS_ESTADO  = 3;   // margen de puntos para cambiar de estado

// Histéresis de retorno al rango normal antes de apagar una alarma activa.
inline constexpr float HIST_TEMP  = 0.5f;
inline constexpr float HIST_LUZ   = 5.0f;
inline constexpr float HIST_RUIDO = 5.0f;

// Límites de umbrales, acotados por la histéresis para que toda alarma pueda apagarse (luz_min <= 100 - HIST_LUZ, ruido_max >= HIST_RUIDO).
inline constexpr float UMBRAL_TEMP_MIN        = 0.0f;
inline constexpr float UMBRAL_TEMP_MAX        = 50.0f;
inline constexpr float UMBRAL_TEMP_SEPARACION = 2.0f;
inline constexpr float UMBRAL_LUZ_MIN         = 0.0f;
inline constexpr float UMBRAL_LUZ_MAX         = 95.0f;
inline constexpr float UMBRAL_RUIDO_MIN       = 5.0f;
inline constexpr float UMBRAL_RUIDO_MAX       = 100.0f;

inline constexpr float PASO_TEMP      = 0.5f;
inline constexpr float PASO_LUZ_RUIDO = 1.0f;

inline constexpr uint16_t UMBRALES_VERSION_BLOB = 1;

// ---------- Reloj y red ----------
inline constexpr time_t EPOCH_MINIMA = 1704067200;  // 2024-01-01 UTC; antes de eso no hay hora válida

inline constexpr uint16_t    PUERTO_HTTP   = 80;
inline constexpr const char* NOMBRE_HOST   = "estacion-aula";
inline constexpr const char* SERVIDOR_NTP1 = "pool.ntp.org";
inline constexpr const char* SERVIDOR_NTP2 = "time.google.com";
// Chile continental: UTC-4, horario de verano UTC-3 (septiembre a abril).
inline constexpr const char* ZONA_HORARIA  = "<-04>4<-03>,M9.1.6/24,M4.1.6/24";

// Los POST del panel envían esta cabecera propia; exigirla obliga al navegador
// a hacer preflight CORS desde otros orígenes, que el servidor no responde (protección CSRF).
inline constexpr const char* CABECERA_PANEL = "X-Estacion";

inline constexpr const char* TOPICO_TELEMETRIA      = "v1/devices/me/telemetry";
inline constexpr const char* TOPICO_ATRIBUTOS       = "v1/devices/me/attributes";
inline constexpr const char* TOPICO_RPC_SUSCRIPCION = "v1/devices/me/rpc/request/+";
inline constexpr const char* PREFIJO_RPC_PETICION   = "v1/devices/me/rpc/request/";
inline constexpr const char* PREFIJO_RPC_RESPUESTA  = "v1/devices/me/rpc/response/";

// ---------- Colas, tarea MQTT y tamaños de búfer ----------
inline constexpr size_t   COLA_NORMAL_LARGO     = 16;
inline constexpr size_t   COLA_URGENTE_LARGO    = 8;
inline constexpr size_t   COLA_RPC_LARGO        = 4;
inline constexpr size_t   RPC_MAX_POR_VUELTA    = COLA_RPC_LARGO;
inline constexpr uint32_t MQTT_PILA_TAREA       = 8192;
inline constexpr int      MQTT_NUCLEO_TAREA     = 0;
inline constexpr uint32_t MQTT_PRIORIDAD_TAREA  = 1;
inline constexpr uint32_t MQTT_PAUSA_TAREA_MS   = 10;
inline constexpr uint16_t MQTT_KEEPALIVE_S      = 30;
inline constexpr uint16_t MQTT_SOCKET_TIMEOUT_S = 5;
inline constexpr size_t   MQTT_BUFFER_EXTRA     = 16;

inline constexpr size_t MQTT_TOPICO_MAX        = 64;
inline constexpr size_t MQTT_CARGA_MAX         = 512;
inline constexpr size_t RPC_ID_MAX             = 12;
inline constexpr size_t RPC_CARGA_MAX          = 256;
inline constexpr size_t JSON_ESTADO_MAX        = 1024;
inline constexpr size_t JSON_RPC_DOC_MAX       = 384;
inline constexpr size_t JSON_RPC_RESPUESTA_MAX = 200;
inline constexpr size_t EVENTO_MAX             = 128;
