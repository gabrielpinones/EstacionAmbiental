/*
 * =============================================================================
 *  Proyecto 4 · Estación ambiental de sala de clases u oficina
 *  Internet de las Cosas · DISC · Universidad Católica del Norte
 * -----------------------------------------------------------------------------
 *  Mide temperatura (NTC), luz (fotorresistencia) y ruido (sensor de sonido),
 *  calcula un índice de confort de 0 a 100 y lo muestra en:
 *    - matriz 8x8 HT16K33: cara contenta, neutra o triste
 *    - semáforo (o módulo RGB 6812): verde, amarillo o rojo
 *    - display TM1650: la variable elegida con el botón
 *    - panel web servido por el propio ESP32 (red local, sin Internet)
 *    - ThingsBoard por MQTT: telemetría con marca de tiempo, alarmas y RPC
 *
 *  Organización
 *    loop() (núcleo 1): sensores, índice, alarmas, salidas, botón y panel web.
 *    tareaMqtt (núcleo 0): conexión y envíos MQTT. Si el broker no responde,
 *      solo se bloquea esa tarea; los sensores y el panel siguen funcionando.
 *    Ambas partes se comunican por dos colas de FreeRTOS. El estado del
 *    programa (mediciones, umbrales, alarmas) solo lo modifica loop().
 *
 *  Conexiones (placa de expansión: S = señal, V = alimentación, G = GND)
 *    I2C SDA 21 / SCL 22 ... HT16K33 (0x70), TM1650 (0x24, 0x34-0x37), DS1307 (0x68)
 *    GPIO 36 ............... NTC MF52AT (analógico)
 *    GPIO 34 ............... fotorresistencia (analógico)
 *    GPIO 35 ............... sensor de sonido (salida analógica)
 *    GPIO 32 ............... pulsador
 *    GPIO 25 / 26 / 27 ..... semáforo rojo / amarillo / verde
 *    GPIO 27 ............... DIN del módulo RGB 6812 (si USAR_RGB_6812 = 1)
 *    GPIO 13 ............... buzzer activo
 *    Los sensores analógicos van en ADC1 (GPIO 32-39) porque ADC2 no funciona
 *    con el WiFi encendido, y se alimentan a 3,3 V para no superar el rango
 *    del ADC. El DS1307 necesita 5 V para responder por I2C.
 *
 *  Pulsador: pulsación corta cambia la variable del display;
 *            pulsación larga (1,5 s) silencia o reactiva el buzzer.
 *
 *  Panel web: http://<IP del ESP32>/  o  http://estacion-aula.local/
 *    GET  /api/estado      valores en vivo, estado, alarmas y umbrales
 *    GET  /api/historial   últimos 10 minutos (una muestra cada 5 s)
 *    POST /api/umbrales    temp_min, temp_max, luz_min, ruido_max
 *    POST /api/display     var = temperatura | luz | ruido | confort | hora
 *    POST /api/silencio    valor = 1 | 0
 *
 *  MQTT (formato ThingsBoard)
 *    v1/devices/me/telemetry      telemetría cada 10 s y alarmas al instante
 *    v1/devices/me/attributes     umbrales, variable del display y silencio
 *    v1/devices/me/rpc/request/+  setUmbrales, getUmbrales, setSilencio,
 *                                 getSilencio, setDisplay, getDisplay
 *
 *  Librerías: PubSubClient (Nick O'Leary) y ArduinoJson (v6 o v7).
 *             Adafruit NeoPixel solo si USAR_RGB_6812 = 1.
 *  Placa: "ESP32 Dev Module", núcleo esp32 3.x.
 *  Credenciales: secrets.h (copiar desde secrets_ejemplo.h).
 * =============================================================================
 */

#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Wire.h>
#include <Preferences.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <stdarg.h>
#include <time.h>
#include <sys/time.h>
#include "esp_sntp.h"
#include "secrets.h"

// =============================================================================
//  Configuración
// =============================================================================

// 0: módulo semáforo (Traffic Lights). 1: módulo RGB 6812.
#define USAR_RGB_6812 0

#if USAR_RGB_6812
#include <Adafruit_NeoPixel.h>
#endif

// ---------- Pines ----------
constexpr uint8_t PIN_SDA      = 21;
constexpr uint8_t PIN_SCL      = 22;
constexpr uint8_t PIN_NTC      = 36;
constexpr uint8_t PIN_LUZ      = 34;
constexpr uint8_t PIN_SONIDO   = 35;
constexpr uint8_t PIN_BOTON    = 32;
constexpr uint8_t PIN_BUZZER   = 13;
constexpr uint8_t PIN_ROJO     = 25;
constexpr uint8_t PIN_AMARILLO = 26;
constexpr uint8_t PIN_VERDE    = 27;
constexpr uint8_t PIN_RGB      = 27;
constexpr uint8_t RGB_N_LEDS   = 1;

constexpr int NIVEL_BOTON_PRESIONADO = LOW;    // botón con INPUT_PULLUP
constexpr int NIVEL_BUZZER_ON        = HIGH;

// ---------- Direcciones I2C (7 bits) ----------
constexpr uint8_t DIR_HT16K33     = 0x70;
constexpr uint8_t DIR_DS1307      = 0x68;
constexpr uint8_t DIR_TM1650_CTRL = 0x24;      // comando 0x48 del datasheet
constexpr uint8_t DIR_TM1650_DIG0 = 0x34;      // dígitos 0x68, 0x6A, 0x6C, 0x6E

// Orientación de la matriz. Las caras son simétricas de izquierda a derecha,
// así que basta con estas tres opciones para corregir cualquier montaje.
constexpr bool MATRIZ_INVERTIR_FILAS   = false;  // la cara se ve de cabeza
constexpr bool MATRIZ_TRANSPONER       = false;  // la cara se ve girada 90°
constexpr bool MATRIZ_CORREGIR_COLUMNA = false;  // la cara se ve corrida una columna (cableado tipo Adafruit)

// ---------- Sensores ----------
constexpr float VCC_SENSORES_MV = 3300.0f;  // alimentación de los módulos analógicos
constexpr float NTC_R_FIJA      = 10000.0f; // resistencia del divisor en el módulo
constexpr float NTC_R0          = 10000.0f; // MF52AT: 10 kΩ a 25 °C
constexpr float NTC_BETA        = 3950.0f;
constexpr bool  NTC_HACIA_VCC   = true;     // NTC entre V y S; resistencia fija entre S y G
constexpr bool  LUZ_INVERTIDA   = false;    // true si la lectura baja cuando hay más luz
constexpr int   SONIDO_PP_MAX   = 1500;     // pico a pico (cuentas ADC) que equivale a 100 %. Calibrar.

// ---------- Tiempos ----------
constexpr uint32_t T_SENSORES_MS       = 1000;
constexpr uint32_t T_HISTORIAL_MS      = 5000;
constexpr uint32_t T_TELEMETRIA_MS     = 10000;
constexpr uint32_t T_DISPLAY_MS        = 200;
constexpr uint32_t T_LOG_MS            = 5000;
constexpr uint32_t T_VENTANA_SONIDO_MS = 100;    // ventana para medir la amplitud pico a pico
constexpr uint32_t T_MUESTRA_SONIDO_US = 250;    // 4 kHz de muestreo del micrófono
constexpr uint32_t T_REINTENTO_WIFI_MS = 15000;
constexpr uint32_t T_REINTENTO_MQTT_MS = 5000;
constexpr uint32_t T_ANTIRREBOTE_MS    = 30;
constexpr uint32_t T_PULSACION_LARGA_MS = 1500;

constexpr uint16_t N_VENTANAS_RUIDO = 100;  // 100 ventanas × 100 ms = promedio móvil de 10 s
constexpr uint16_t N_HISTORIAL      = 120;  // 120 muestras × 5 s = 10 minutos

// ---------- Índice de confort ----------
// Cada variable aporta un puntaje de 0 a 100: 100 dentro del rango y bajando
// linealmente hasta 0 a una distancia "margen" fuera de él.
constexpr float PESO_TEMP    = 0.4f;
constexpr float PESO_LUZ     = 0.3f;
constexpr float PESO_RUIDO   = 0.3f;
constexpr float MARGEN_TEMP  = 4.0f;    // °C fuera del rango para llegar a 0
constexpr float MARGEN_RUIDO = 30.0f;   // puntos sobre ruido_max para llegar a 0
// La luz llega a 0 en oscuridad total (margen = luz_min).

constexpr int LIMITE_ACEPTABLE   = 50;  // índice < 50: incómodo
constexpr int LIMITE_CONFORTABLE = 75;  // índice >= 75: confortable
constexpr int HISTERESIS_ESTADO  = 3;   // puntos de margen para cambiar de estado

// Histéresis de las alarmas: se activan al cruzar el umbral y se apagan
// recién cuando el valor vuelve este margen hacia el rango normal.
constexpr float HIST_TEMP  = 0.5f;
constexpr float HIST_LUZ   = 5.0f;
constexpr float HIST_RUIDO = 5.0f;

// ---------- Red ----------
const char* const NOMBRE_HOST  = "estacion-aula";
const char* const SERVIDOR_NTP1 = "pool.ntp.org";
const char* const SERVIDOR_NTP2 = "time.google.com";
// Chile continental: UTC-4, horario de verano UTC-3 (septiembre a abril).
const char* const ZONA_HORARIA = "<-04>4<-03>,M9.1.6/24,M4.1.6/24";

const char* const TOPICO_TELEMETRIA     = "v1/devices/me/telemetry";
const char* const TOPICO_ATRIBUTOS      = "v1/devices/me/attributes";
const char* const TOPICO_RPC_SUSCRIPCION = "v1/devices/me/rpc/request/+";
const char* const PREFIJO_RPC_PETICION  = "v1/devices/me/rpc/request/";
const char* const PREFIJO_RPC_RESPUESTA = "v1/devices/me/rpc/response/";

// ArduinoJson 7 reemplazó StaticJsonDocument por JsonDocument.
#if ARDUINOJSON_VERSION_MAJOR >= 7
#define DOC_JSON(nombre, capacidad) JsonDocument nombre
#else
#define DOC_JSON(nombre, capacidad) StaticJsonDocument<capacidad> nombre
#endif

// =============================================================================
//  Tipos y estado global
// =============================================================================

enum EstadoConfort : uint8_t { INCOMODO, ACEPTABLE, CONFORTABLE };
const char* const NOMBRE_ESTADO[] = {"incomodo", "aceptable", "confortable"};

enum VarDisplay : uint8_t { VD_TEMPERATURA, VD_LUZ, VD_RUIDO, VD_CONFORT, VD_HORA, VD_TOTAL };
const char* const NOMBRE_VAR[] = {"temperatura", "luz", "ruido", "confort", "hora"};

struct Umbrales {
  float tempMin;   // °C
  float tempMax;   // °C
  float luzMin;    // % de la escala del sensor
  float ruidoMax;  // % de la escala del sensor (promedio móvil)
};
const Umbrales UMBRALES_FABRICA = {20.0f, 26.0f, 40.0f, 60.0f};

struct Mediciones {
  float temperatura;       // °C, NAN si el sensor no responde
  int   luz;               // %
  int   ruido;             // %, promedio móvil de 10 s
  int   ruidoInst;         // %, pico del último segundo
  int   indice;            // 0 a 100
  EstadoConfort estado;
};

struct Alarma {
  const char* clave;       // nombre en telemetría y en /api/estado
  const char* evento;      // texto del evento que se publica al cambiar
  uint32_t confirmarMs;    // tiempo que debe mantenerse la condición
  bool activa;
  uint32_t tCondicion;     // última vez que la condición de activación no se cumplía
};
enum { AL_RUIDO, AL_TEMPERATURA, AL_LUZ, AL_TOTAL };
// El ruido ya llega filtrado por el promedio móvil, por eso no espera confirmación.
Alarma alarmas[AL_TOTAL] = {
  {"alarma_ruido_sostenido", "ruido_sostenido",            0,    false, 0},
  {"alarma_temperatura",     "temperatura_fuera_de_rango", 3000, false, 0},
  {"alarma_poca_luz",        "poca_iluminacion",           3000, false, 0},
};

struct Muestra {
  int16_t temp10;          // décimas de °C; INT16_MIN si no hubo lectura
  uint8_t luz, ruido, indice;
};

constexpr size_t MQTT_TOPICO_MAX = 64;
constexpr size_t MQTT_CARGA_MAX  = 512;
struct MensajeMqtt { char topico[MQTT_TOPICO_MAX]; char carga[MQTT_CARGA_MAX]; };
struct ComandoRpc  { char id[12]; char carga[256]; };

Umbrales   umbrales = UMBRALES_FABRICA;
Mediciones med = {NAN, 0, 0, 0, 0, ACEPTABLE};
bool       hayMedicion = false;
VarDisplay varDisplay = VD_TEMPERATURA;
bool       silencio = false;     // buzzer silenciado hasta que se apaguen todas las alarmas
bool       rtcOk = false;

// Ruido: amplitud por ventana y promedio móvil
uint8_t  ventanasRuido[N_VENTANAS_RUIDO];
uint16_t idxVentana = 0, nVentanas = 0;
uint32_t sumaVentanas = 0;
int      sonidoMin = 4095, sonidoMax = 0;
uint8_t  picoRuido = 0;

// Historial circular
Muestra  historial[N_HISTORIAL];
uint16_t histSiguiente = 0, histCantidad = 0;

// Red
WebServer    server(80);
WiFiClient   clienteTcp;
PubSubClient mqtt(clienteTcp);
Preferences  prefs;
QueueHandle_t colaSalida;        // loop() -> tareaMqtt
QueueHandle_t colaRpc;           // tareaMqtt -> loop()
volatile bool mqttConectado = false;
volatile bool mqttRecienConectado = false;
volatile bool ntpSincronizado = false;

#if USAR_RGB_6812
Adafruit_NeoPixel rgb(RGB_N_LEDS, PIN_RGB, NEO_GRB + NEO_KHZ800);
#endif

// =============================================================================
//  Utilidades
// =============================================================================

// Temporizador no bloqueante: devuelve true una vez por período.
bool cada(uint32_t& ultimo, uint32_t periodo, uint32_t ahora) {
  if (ahora - ultimo < periodo) return false;
  ultimo = ahora;
  return true;
}

// Agrega texto con formato al final de buf sin pasarse de su tamaño.
void agregar(char* buf, size_t n, const char* fmt, ...) {
  size_t largo = strnlen(buf, n);
  if (largo + 1 >= n) return;
  va_list args;
  va_start(args, fmt);
  vsnprintf(buf + largo, n - largo, fmt, args);
  va_end(args);
}

// JSON no admite NaN: un valor inválido se escribe como null.
const char* numeroJson(float v, char* tmp, size_t n) {
  if (isnan(v)) return "null";
  snprintf(tmp, n, "%.1f", v);
  return tmp;
}

const char* boolJson(bool v) { return v ? "true" : "false"; }

// Puntaje 100 si v >= minimo; baja linealmente hasta 0 en (minimo - margen).
float puntajeMinimo(float v, float minimo, float margen) {
  if (v >= minimo) return 100.0f;
  return constrain(100.0f * (1.0f - (minimo - v) / margen), 0.0f, 100.0f);
}

// Puntaje 100 si v <= maximo; baja linealmente hasta 0 en (maximo + margen).
float puntajeMaximo(float v, float maximo, float margen) {
  if (v <= maximo) return 100.0f;
  return constrain(100.0f * (1.0f - (v - maximo) / margen), 0.0f, 100.0f);
}

int indiceVariable(const char* nombre) {
  for (int i = 0; i < VD_TOTAL; i++) {
    if (strcmp(nombre, NOMBRE_VAR[i]) == 0) return i;
  }
  return -1;
}

bool hayAlarmaActiva() {
  for (const Alarma& a : alarmas) {
    if (a.activa) return true;
  }
  return false;
}

// =============================================================================
//  Bus I2C y periféricos (HT16K33, TM1650, DS1307)
// =============================================================================

bool i2cEscribir(uint8_t dir, const uint8_t* datos, size_t n) {
  Wire.beginTransmission(dir);
  Wire.write(datos, n);
  return Wire.endTransmission() == 0;
}

bool i2cEscribirByte(uint8_t dir, uint8_t dato) { return i2cEscribir(dir, &dato, 1); }

bool i2cPresente(uint8_t dir) {
  Wire.beginTransmission(dir);
  return Wire.endTransmission() == 0;
}

// ---------- Matriz 8x8 HT16K33 ----------
// Una fila por byte; bit 7 = columna izquierda. Orden igual a EstadoConfort.
const uint8_t CARAS[3][8] = {
  {0b00111100, 0b01000010, 0b10100101, 0b10000001,   // triste
   0b10011001, 0b10100101, 0b01000010, 0b00111100},
  {0b00111100, 0b01000010, 0b10100101, 0b10000001,   // neutra
   0b10111101, 0b10000001, 0b01000010, 0b00111100},
  {0b00111100, 0b01000010, 0b10100101, 0b10000001,   // contenta
   0b10100101, 0b10011001, 0b01000010, 0b00111100},
};

void iniciarMatriz() {
  i2cEscribirByte(DIR_HT16K33, 0x21);         // oscilador encendido
  i2cEscribirByte(DIR_HT16K33, 0x81);         // display encendido, sin parpadeo
  i2cEscribirByte(DIR_HT16K33, 0xE0 | 6);     // brillo 6 de 15
}

void mostrarCara(EstadoConfort e) {
  uint8_t filas[8];
  for (uint8_t f = 0; f < 8; f++) filas[f] = CARAS[e][MATRIZ_INVERTIR_FILAS ? 7 - f : f];
  if (MATRIZ_TRANSPONER) {
    uint8_t t[8] = {0};
    for (uint8_t f = 0; f < 8; f++)
      for (uint8_t c = 0; c < 8; c++)
        if (filas[f] & (0x80 >> c)) t[c] |= 0x80 >> f;
    memcpy(filas, t, sizeof filas);
  }
  uint8_t ram[17] = {0x00};                   // dirección inicial + 16 bytes de RAM
  for (uint8_t fila = 0; fila < 8; fila++) {
    uint8_t f = filas[fila];
    if (MATRIZ_CORREGIR_COLUMNA) f = (uint8_t)((f >> 1) | (f << 7));
    ram[1 + 2 * fila] = f;                    // el byte alto de cada fila no se usa en 8x8
  }
  i2cEscribir(DIR_HT16K33, ram, sizeof ram);
}

// ---------- Display de 4 dígitos TM1650 ----------
void iniciarDisplay() {
  i2cEscribirByte(DIR_TM1650_CTRL, (4 << 4) | 0x01);  // brillo 4 de 8, modo 8 segmentos, encendido
}

uint8_t segmentoDe(char c) {
  static const uint8_t DIGITOS[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};
  if (c >= '0' && c <= '9') return DIGITOS[c - '0'];
  switch (c) {
    case '-': return 0x40;
    case 't': return 0x78;
    case 'L': return 0x38;
    case 'r': return 0x50;
    case 'C': return 0x39;
    case 'E': return 0x79;
    default:  return 0x00;
  }
}

// Muestra hasta 4 caracteres. Un '.' enciende el punto del carácter anterior.
// Solo escribe en el bus si el contenido cambió.
void mostrarTexto(const char* txt) {
  static uint8_t anterior[4] = {0xFF, 0xFF, 0xFF, 0xFF};
  uint8_t seg[4] = {0, 0, 0, 0};
  int pos = -1;
  for (const char* p = txt; *p; ++p) {
    if (*p == '.') {
      if (pos >= 0) seg[pos] |= 0x80;
      continue;
    }
    if (++pos >= 4) break;
    seg[pos] = segmentoDe(*p);
  }
  if (memcmp(seg, anterior, 4) == 0) return;
  memcpy(anterior, seg, 4);
  for (uint8_t i = 0; i < 4; i++) i2cEscribirByte(DIR_TM1650_DIG0 + i, seg[i]);
}

// ---------- Reloj DS1307 ----------
// El DS1307 guarda la hora en UTC; la hora local se calcula con ZONA_HORARIA.
uint8_t bcdADec(uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); }
uint8_t decABcd(uint8_t v) { return ((v / 10) << 4) | (v % 10); }

// Días desde 1970-01-01 para una fecha del calendario gregoriano (algoritmo de H. Hinnant).
int32_t diasDesdeEpoch(int y, unsigned m, unsigned d) {
  y -= m <= 2;
  const int32_t era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = (unsigned)(y - era * 400);
  const unsigned doy = (153 * (m > 2 ? m - 3 : m + 9) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (int32_t)doe - 719468;
}

bool rtcLeer(time_t& epoch) {
  Wire.beginTransmission(DIR_DS1307);
  Wire.write(0x00);
  if (Wire.endTransmission() != 0) return false;
  if (Wire.requestFrom(DIR_DS1307, (uint8_t)7) != 7) return false;
  uint8_t r[7];
  for (uint8_t i = 0; i < 7; i++) r[i] = Wire.read();
  if (r[0] & 0x80) return false;              // bit CH: el reloj está detenido (nunca se configuró)

  uint8_t seg = bcdADec(r[0] & 0x7F);
  uint8_t min = bcdADec(r[1] & 0x7F);
  uint8_t hora;
  if (r[2] & 0x40) {                          // modo 12 h
    hora = bcdADec(r[2] & 0x1F) % 12 + ((r[2] & 0x20) ? 12 : 0);
  } else {
    hora = bcdADec(r[2] & 0x3F);
  }
  uint8_t dia = bcdADec(r[4] & 0x3F);
  uint8_t mes = bcdADec(r[5] & 0x1F);
  int anio = 2000 + bcdADec(r[6]);
  if (anio < 2024 || mes < 1 || mes > 12 || dia < 1 || dia > 31) return false;

  epoch = (time_t)diasDesdeEpoch(anio, mes, dia) * 86400 + hora * 3600 + min * 60 + seg;
  return true;
}

bool rtcEscribir(time_t epoch) {
  struct tm t;
  gmtime_r(&epoch, &t);
  uint8_t datos[8] = {
    0x00,                                     // registro inicial
    decABcd(t.tm_sec),                        // CH = 0: reloj en marcha
    decABcd(t.tm_min),
    decABcd(t.tm_hour),                       // modo 24 h
    (uint8_t)(t.tm_wday + 1),
    decABcd(t.tm_mday),
    decABcd(t.tm_mon + 1),
    decABcd(t.tm_year - 100),
  };
  return i2cEscribir(DIR_DS1307, datos, sizeof datos);
}

// =============================================================================
//  Hora del sistema
// =============================================================================

constexpr time_t EPOCH_MINIMA = 1704067200;   // 2024-01-01: antes de eso la hora no está puesta

bool horaValida() { return time(nullptr) >= EPOCH_MINIMA; }

// Marca de tiempo en milisegundos UTC (formato de ThingsBoard); 0 si no hay hora.
uint64_t epochMs() {
  if (!horaValida()) return 0;
  struct timeval tv;
  gettimeofday(&tv, nullptr);
  return (uint64_t)tv.tv_sec * 1000ULL + tv.tv_usec / 1000;
}

void textoHora(char* buf, size_t n) {
  if (!horaValida()) {
    strlcpy(buf, "sin hora", n);
    return;
  }
  time_t ahora = time(nullptr);
  struct tm t;
  localtime_r(&ahora, &t);
  strftime(buf, n, "%Y-%m-%d %H:%M:%S", &t);
}

// Lo llama la tarea de SNTP: solo levanta una bandera, loop() actualiza el DS1307.
void alSincronizarNtp(struct timeval*) { ntpSincronizado = true; }

// =============================================================================
//  Sensores
// =============================================================================

float leerMilivoltiosPromedio(uint8_t pin, uint8_t n) {
  uint32_t suma = 0;
  for (uint8_t i = 0; i < n; i++) suma += analogReadMilliVolts(pin);
  return (float)suma / n;
}

int leerCuentasPromedio(uint8_t pin, uint8_t n) {
  uint32_t suma = 0;
  for (uint8_t i = 0; i < n; i++) suma += analogRead(pin);
  return suma / n;
}

// Temperatura con la ecuación Beta del termistor. NAN si el sensor está desconectado.
float leerTemperatura() {
  float v = leerMilivoltiosPromedio(PIN_NTC, 16);
  if (v < 20.0f || v > VCC_SENSORES_MV - 20.0f) return NAN;
  float r = NTC_HACIA_VCC ? NTC_R_FIJA * (VCC_SENSORES_MV / v - 1.0f)
                          : NTC_R_FIJA * v / (VCC_SENSORES_MV - v);
  float t = 1.0f / (1.0f / 298.15f + logf(r / NTC_R0) / NTC_BETA) - 273.15f;
  return (t < -20.0f || t > 80.0f) ? NAN : t;
}

int leerLuz() {
  int pct = leerCuentasPromedio(PIN_LUZ, 16) * 100 / 4095;
  return LUZ_INVERTIDA ? 100 - pct : pct;
}

// Se llama en cada vuelta de loop(). Toma una muestra del micrófono cada
// T_MUESTRA_SONIDO_US y, al cerrar cada ventana de 100 ms, guarda su amplitud
// pico a pico en el promedio móvil. Un aplauso aislado ocupa una o dos
// ventanas de cien, por eso no alcanza a disparar la alarma de ruido sostenido.
void muestrearSonido(uint32_t ahoraMs) {
  static uint32_t tMuestraUs = 0, tVentana = 0;
  uint32_t us = micros();
  if (us - tMuestraUs >= T_MUESTRA_SONIDO_US) {
    tMuestraUs = us;
    int v = analogRead(PIN_SONIDO);
    if (v < sonidoMin) sonidoMin = v;
    if (v > sonidoMax) sonidoMax = v;
  }
  if (ahoraMs - tVentana < T_VENTANA_SONIDO_MS) return;
  tVentana = ahoraMs;

  int picoAPico = sonidoMax >= sonidoMin ? sonidoMax - sonidoMin : 0;
  sonidoMin = 4095;
  sonidoMax = 0;
  uint8_t nivel = constrain(picoAPico * 100 / SONIDO_PP_MAX, 0, 100);

  if (nVentanas == N_VENTANAS_RUIDO) sumaVentanas -= ventanasRuido[idxVentana];
  else nVentanas++;
  ventanasRuido[idxVentana] = nivel;
  sumaVentanas += nivel;
  idxVentana = (idxVentana + 1) % N_VENTANAS_RUIDO;
  if (nivel > picoRuido) picoRuido = nivel;
}

// =============================================================================
//  Índice de confort, estado y alarmas
// =============================================================================

int calcularIndice(const Mediciones& m, const Umbrales& u) {
  float pTemp = isnan(m.temperatura)
                    ? 0.0f
                    : min(puntajeMinimo(m.temperatura, u.tempMin, MARGEN_TEMP),
                          puntajeMaximo(m.temperatura, u.tempMax, MARGEN_TEMP));
  float pLuz   = puntajeMinimo(m.luz, u.luzMin, u.luzMin);
  float pRuido = puntajeMaximo(m.ruido, u.ruidoMax, MARGEN_RUIDO);
  return lroundf(PESO_TEMP * pTemp + PESO_LUZ * pLuz + PESO_RUIDO * pRuido);
}

EstadoConfort estadoDeIndice(int indice) {
  if (indice >= LIMITE_CONFORTABLE) return CONFORTABLE;
  if (indice >= LIMITE_ACEPTABLE) return ACEPTABLE;
  return INCOMODO;
}

// Para subir de estado el índice debe superar la frontera por HISTERESIS_ESTADO
// puntos, y para bajar debe quedar esa misma cantidad por debajo. Así la cara
// y el semáforo no parpadean cuando el índice ronda un límite.
EstadoConfort estadoConHisteresis(int indice, EstadoConfort actual) {
  EstadoConfort alSubir = estadoDeIndice(indice - HISTERESIS_ESTADO);
  EstadoConfort alBajar = estadoDeIndice(indice + HISTERESIS_ESTADO);
  if (alSubir > actual) return alSubir;
  if (alBajar < actual) return alBajar;
  return actual;
}

// Activa la alarma cuando "activar" se cumple durante a.confirmarMs y la apaga
// cuando "desactivar" se cumple. Devuelve true si cambió de estado.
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

// =============================================================================
//  Salidas: semáforo, buzzer y display
// =============================================================================

void mostrarSemaforo(EstadoConfort e) {
#if USAR_RGB_6812
  uint32_t color = e == CONFORTABLE ? rgb.Color(0, 150, 0)
                 : e == ACEPTABLE   ? rgb.Color(150, 90, 0)
                                    : rgb.Color(150, 0, 0);
  for (uint8_t i = 0; i < RGB_N_LEDS; i++) rgb.setPixelColor(i, color);
  rgb.show();
#else
  digitalWrite(PIN_ROJO,     e == INCOMODO    ? HIGH : LOW);
  digitalWrite(PIN_AMARILLO, e == ACEPTABLE   ? HIGH : LOW);
  digitalWrite(PIN_VERDE,    e == CONFORTABLE ? HIGH : LOW);
#endif
}

// Con alguna alarma activa y sin silencio: pitido de 150 ms cada segundo.
void actualizarBuzzer(uint32_t ahora) {
  bool sonar = hayAlarmaActiva() && !silencio && (ahora % 1000) < 150;
  digitalWrite(PIN_BUZZER, sonar ? NIVEL_BUZZER_ON : !NIVEL_BUZZER_ON);
}

// Formatos de 4 dígitos: t23.5 (°C), L 45 (%), r 30 (%), C 82 (índice), 14.05 (hora).
void actualizarDisplay(uint32_t ahora) {
  char txt[12];
  if (varDisplay == VD_HORA) {
    if (!horaValida()) {
      strlcpy(txt, "--.--", sizeof txt);
    } else {
      time_t t = time(nullptr);
      struct tm lt;
      localtime_r(&t, &lt);
      bool punto = (ahora / 500) % 2 == 0;    // el punto central parpadea como un segundero
      snprintf(txt, sizeof txt, punto ? "%02d.%02d" : "%02d%02d", lt.tm_hour, lt.tm_min);
    }
  } else if (!hayMedicion) {
    strlcpy(txt, "----", sizeof txt);
  } else {
    switch (varDisplay) {
      case VD_TEMPERATURA:
        if (isnan(med.temperatura)) strlcpy(txt, "t---", sizeof txt);
        else snprintf(txt, sizeof txt, "t%4.1f", med.temperatura);
        break;
      case VD_LUZ:     snprintf(txt, sizeof txt, "L%3d", med.luz);    break;
      case VD_RUIDO:   snprintf(txt, sizeof txt, "r%3d", med.ruido);  break;
      default:         snprintf(txt, sizeof txt, "C%3d", med.indice); break;
    }
  }
  mostrarTexto(txt);
}

// =============================================================================
//  JSON compartido por el panel web y MQTT
// =============================================================================

// Mismos nombres y valores en /api/estado y en la telemetría MQTT.
void agregarMediciones(char* buf, size_t n) {
  char tmp[12];
  agregar(buf, n,
          "\"temperatura\":%s,\"luz\":%d,\"ruido\":%d,\"ruido_inst\":%d,"
          "\"indice_confort\":%d,\"estado\":\"%s\"",
          numeroJson(med.temperatura, tmp, sizeof tmp), med.luz, med.ruido, med.ruidoInst,
          med.indice, NOMBRE_ESTADO[med.estado]);
  for (const Alarma& a : alarmas) agregar(buf, n, ",\"%s\":%s", a.clave, boolJson(a.activa));
}

void agregarUmbrales(char* buf, size_t n) {
  agregar(buf, n, "\"temp_min\":%.1f,\"temp_max\":%.1f,\"luz_min\":%.0f,\"ruido_max\":%.0f",
          umbrales.tempMin, umbrales.tempMax, umbrales.luzMin, umbrales.ruidoMax);
}

// =============================================================================
//  MQTT: cola de salida y mensajes
// =============================================================================

// Nunca bloquea: si la cola está llena (broker caído mucho rato) se descarta el
// mensaje más antiguo. Los urgentes (alarmas, respuestas RPC) van al frente.
void encolarMqtt(const MensajeMqtt& m, bool urgente) {
  static MensajeMqtt descartado;
  if (uxQueueSpacesAvailable(colaSalida) == 0) xQueueReceive(colaSalida, &descartado, 0);
  if (urgente) xQueueSendToFront(colaSalida, &m, 0);
  else xQueueSendToBack(colaSalida, &m, 0);
}

// Telemetría con la marca de tiempo del reloj. Sin hora válida se envía sin
// "ts" y ThingsBoard usa la hora de llegada.
void publicarTelemetria(const char* evento, bool urgente) {
  if (!hayMedicion) return;
  static MensajeMqtt m;
  strlcpy(m.topico, TOPICO_TELEMETRIA, sizeof m.topico);
  m.carga[0] = '\0';
  uint64_t ts = epochMs();
  agregar(m.carga, sizeof m.carga, "{");
  if (ts) agregar(m.carga, sizeof m.carga, "\"ts\":%llu,\"values\":{", (unsigned long long)ts);
  agregarMediciones(m.carga, sizeof m.carga);
  if (evento) agregar(m.carga, sizeof m.carga, ",\"evento\":\"%s\"", evento);
  agregar(m.carga, sizeof m.carga, ts ? "}}" : "}");
  encolarMqtt(m, urgente);
}

// Atributos de cliente: configuración vigente, visible en el panel de ThingsBoard.
void publicarAtributos() {
  static MensajeMqtt m;
  strlcpy(m.topico, TOPICO_ATRIBUTOS, sizeof m.topico);
  m.carga[0] = '\0';
  agregar(m.carga, sizeof m.carga, "{");
  agregarUmbrales(m.carga, sizeof m.carga);
  agregar(m.carga, sizeof m.carga, ",\"display\":\"%s\",\"silencio\":%s,\"ip\":\"%s\"}",
          NOMBRE_VAR[varDisplay], boolJson(silencio), WiFi.localIP().toString().c_str());
  encolarMqtt(m, false);
}

void responderRpc(const char* id, const char* json) {
  static MensajeMqtt m;
  snprintf(m.topico, sizeof m.topico, "%s%s", PREFIJO_RPC_RESPUESTA, id);
  strlcpy(m.carga, json, sizeof m.carga);
  encolarMqtt(m, true);
}

// =============================================================================
//  Cambios de configuración (los usan el botón, el panel web y las RPC)
// =============================================================================

const char* validarUmbrales(const Umbrales& u) {
  if (isnan(u.tempMin) || isnan(u.tempMax) || isnan(u.luzMin) || isnan(u.ruidoMax))
    return "valor no numerico";
  if (u.tempMin < 0 || u.tempMax > 50) return "temperatura fuera de 0-50 C";
  if (u.tempMax - u.tempMin < 2) return "temp_max debe superar a temp_min en al menos 2 C";
  if (u.luzMin < 0 || u.luzMin > 100) return "luz_min fuera de 0-100";
  if (u.ruidoMax < HIST_RUIDO || u.ruidoMax > 100) return "ruido_max fuera de 5-100";
  return nullptr;
}

// Devuelve false y el motivo en *error si los umbrales no son válidos.
bool cambiarUmbrales(const Umbrales& u, const char** error) {
  *error = validarUmbrales(u);
  if (*error) return false;
  umbrales = u;
  prefs.putFloat("tmin", u.tempMin);
  prefs.putFloat("tmax", u.tempMax);
  prefs.putFloat("lmin", u.luzMin);
  prefs.putFloat("rmax", u.ruidoMax);
  Serial.printf("Umbrales: T %.1f-%.1f C, luz >= %.0f %%, ruido <= %.0f %%\n",
                u.tempMin, u.tempMax, u.luzMin, u.ruidoMax);
  publicarAtributos();
  return true;
}

void cambiarSilencio(bool valor) {
  if (silencio == valor) return;
  silencio = valor;
  Serial.printf("Buzzer %s\n", silencio ? "silenciado" : "activo");
  publicarAtributos();
}

void cambiarDisplay(VarDisplay v) {
  varDisplay = v;
  prefs.putUChar("disp", v);
  Serial.printf("Display: %s\n", NOMBRE_VAR[v]);
  publicarAtributos();
}

void cargarConfiguracion() {
  prefs.begin("estacion", false);
  Umbrales u = {
    prefs.getFloat("tmin", UMBRALES_FABRICA.tempMin),
    prefs.getFloat("tmax", UMBRALES_FABRICA.tempMax),
    prefs.getFloat("lmin", UMBRALES_FABRICA.luzMin),
    prefs.getFloat("rmax", UMBRALES_FABRICA.ruidoMax),
  };
  umbrales = validarUmbrales(u) ? UMBRALES_FABRICA : u;
  uint8_t d = prefs.getUChar("disp", VD_TEMPERATURA);
  varDisplay = d < VD_TOTAL ? (VarDisplay)d : VD_TEMPERATURA;
}

// =============================================================================
//  Tareas periódicas de loop()
// =============================================================================

void actualizarEstado() {
  static EstadoConfort estadoIndice = ACEPTABLE;
  static bool primeraVez = true;
  estadoIndice = estadoConHisteresis(med.indice, estadoIndice);
  // Con una alarma activa el ambiente no se considera confortable aunque el índice sea alto.
  EstadoConfort e = (estadoIndice == CONFORTABLE && hayAlarmaActiva()) ? ACEPTABLE : estadoIndice;
  if (e == med.estado && !primeraVez) return;
  primeraVez = false;
  med.estado = e;
  mostrarCara(e);
  mostrarSemaforo(e);
}

void evaluarAlarmas(uint32_t ahora) {
  const Umbrales& u = umbrales;
  bool tValida = !isnan(med.temperatura);
  bool cambio[AL_TOTAL];
  cambio[AL_RUIDO] = evaluarAlarma(alarmas[AL_RUIDO],
      med.ruido > u.ruidoMax,
      med.ruido <= u.ruidoMax - HIST_RUIDO, ahora);
  cambio[AL_TEMPERATURA] = evaluarAlarma(alarmas[AL_TEMPERATURA],
      tValida && (med.temperatura < u.tempMin || med.temperatura > u.tempMax),
      !tValida || (med.temperatura >= u.tempMin + HIST_TEMP && med.temperatura <= u.tempMax - HIST_TEMP),
      ahora);
  cambio[AL_LUZ] = evaluarAlarma(alarmas[AL_LUZ],
      med.luz < u.luzMin,
      med.luz >= u.luzMin + HIST_LUZ, ahora);

  // El estado se recalcula antes de publicar para que el mensaje de alarma lo incluya.
  actualizarEstado();

  bool huboCambio = false;
  for (uint8_t i = 0; i < AL_TOTAL; i++) {
    if (!cambio[i]) continue;
    huboCambio = true;
    char evento[48];
    snprintf(evento, sizeof evento, "%s_%s", alarmas[i].evento, alarmas[i].activa ? "activa" : "normal");
    Serial.printf("ALARMA %s\n", evento);
    publicarTelemetria(evento, true);
  }
  // Cuando se apagan todas las alarmas el buzzer se rearma para la próxima.
  if (huboCambio && !hayAlarmaActiva()) cambiarSilencio(false);
}

void medir(uint32_t ahora) {
  med.temperatura = leerTemperatura();
  med.luz = leerLuz();
  med.ruido = nVentanas ? sumaVentanas / nVentanas : 0;
  med.ruidoInst = picoRuido;
  picoRuido = 0;
  med.indice = calcularIndice(med, umbrales);
  hayMedicion = true;
  evaluarAlarmas(ahora);
}

void guardarHistorial() {
  if (!hayMedicion) return;
  Muestra& m = historial[histSiguiente];
  m.temp10 = isnan(med.temperatura) ? INT16_MIN : (int16_t)lroundf(med.temperatura * 10);
  m.luz = med.luz;
  m.ruido = med.ruido;
  m.indice = med.indice;
  histSiguiente = (histSiguiente + 1) % N_HISTORIAL;
  if (histCantidad < N_HISTORIAL) histCantidad++;
}

// Pulsación corta (al soltar): siguiente variable. Pulsación larga: silencio.
void atenderBoton(uint32_t ahora) {
  static bool lectura = false, estable = false, largaHecha = false;
  static uint32_t tCambio = 0, tPresion = 0;
  bool presionado = digitalRead(PIN_BOTON) == NIVEL_BOTON_PRESIONADO;
  if (presionado != lectura) {
    lectura = presionado;
    tCambio = ahora;
  }
  if (ahora - tCambio < T_ANTIRREBOTE_MS) return;

  if (lectura != estable) {
    estable = lectura;
    if (estable) {
      tPresion = ahora;
      largaHecha = false;
    } else if (!largaHecha) {
      cambiarDisplay((VarDisplay)((varDisplay + 1) % VD_TOTAL));
    }
  }
  if (estable && !largaHecha && ahora - tPresion >= T_PULSACION_LARGA_MS) {
    largaHecha = true;
    cambiarSilencio(!silencio);
  }
}

// WiFi.begin() no bloquea; si la conexión se cae se reintenta cada 15 s
// mientras el resto del programa sigue corriendo.
void atenderWifi(uint32_t ahora) {
  static bool conectado = false, mdnsIniciado = false;
  static uint32_t tIntento = 0;
  bool estaConectado = WiFi.status() == WL_CONNECTED;
  if (estaConectado != conectado) {
    conectado = estaConectado;
    if (conectado) {
      Serial.printf("WiFi conectado. Panel: http://%s/  (http://%s.local/)\n",
                    WiFi.localIP().toString().c_str(), NOMBRE_HOST);
      if (!mdnsIniciado && MDNS.begin(NOMBRE_HOST)) {
        MDNS.addService("http", "tcp", 80);
        mdnsIniciado = true;
      }
    } else {
      Serial.println("WiFi desconectado");
      tIntento = ahora;
    }
  }
  if (!conectado && ahora - tIntento >= T_REINTENTO_WIFI_MS) {
    tIntento = ahora;
    Serial.println("WiFi: reintentando");
    WiFi.disconnect();
    WiFi.begin(WIFI_SSID, WIFI_CLAVE);
  }
}

void leerCampo(JsonVariantConst p, const char* clave, float& destino) {
  JsonVariantConst v = p[clave];
  if (v.is<float>()) destino = v.as<float>();
  else if (v.is<const char*>()) destino = atof(v.as<const char*>());  // algunos widgets envían texto
}

void ejecutarRpc(const ComandoRpc& c) {
  DOC_JSON(doc, 384);
  if (deserializeJson(doc, c.carga)) {
    responderRpc(c.id, "{\"error\":\"JSON invalido\"}");
    return;
  }
  const char* metodo = doc["method"] | "";
  JsonVariantConst p = doc["params"];
  Serial.printf("RPC %s: %s\n", c.id, metodo);
  char resp[200] = "";

  if (strcmp(metodo, "setUmbrales") == 0 || strcmp(metodo, "getUmbrales") == 0) {
    if (metodo[0] == 's') {
      Umbrales u = umbrales;
      leerCampo(p, "temp_min", u.tempMin);
      leerCampo(p, "temp_max", u.tempMax);
      leerCampo(p, "luz_min", u.luzMin);
      leerCampo(p, "ruido_max", u.ruidoMax);
      const char* error;
      if (!cambiarUmbrales(u, &error)) {
        snprintf(resp, sizeof resp, "{\"error\":\"%s\"}", error);
        responderRpc(c.id, resp);
        return;
      }
    }
    agregar(resp, sizeof resp, "{");
    agregarUmbrales(resp, sizeof resp);
    agregar(resp, sizeof resp, "}");
  } else if (strcmp(metodo, "setSilencio") == 0) {
    // Acepta params true/false (widget de interruptor) o {"valor": true}.
    cambiarSilencio(p.is<bool>() ? p.as<bool>() : (p["valor"] | true));
    strlcpy(resp, boolJson(silencio), sizeof resp);
  } else if (strcmp(metodo, "getSilencio") == 0) {
    strlcpy(resp, boolJson(silencio), sizeof resp);
  } else if (strcmp(metodo, "setDisplay") == 0 || strcmp(metodo, "getDisplay") == 0) {
    if (metodo[0] == 's') {
      // Acepta el nombre ("luz"), el número (1) o {"var": "luz"}.
      int i = p.is<const char*>() ? indiceVariable(p.as<const char*>())
            : p.is<int>()         ? p.as<int>()
                                  : indiceVariable(p["var"] | "");
      if (i < 0 || i >= VD_TOTAL) {
        responderRpc(c.id, "{\"error\":\"variable desconocida\"}");
        return;
      }
      cambiarDisplay((VarDisplay)i);
    }
    snprintf(resp, sizeof resp, "\"%s\"", NOMBRE_VAR[varDisplay]);
  } else {
    strlcpy(resp, "{\"error\":\"metodo desconocido\"}", sizeof resp);
  }
  responderRpc(c.id, resp);
}

void atenderEventosRed() {
  ComandoRpc c;
  while (xQueueReceive(colaRpc, &c, 0) == pdTRUE) ejecutarRpc(c);

  if (mqttRecienConectado) {
    mqttRecienConectado = false;
    publicarAtributos();
  }
  if (ntpSincronizado) {
    ntpSincronizado = false;
    rtcOk = rtcEscribir(time(nullptr));
    Serial.printf("Hora NTP recibida%s\n", rtcOk ? "; DS1307 actualizado" : "; DS1307 no responde");
  }
}

void imprimirResumen() {
  char tmp[12];
  Serial.printf("T=%s C  Luz=%d %%  Ruido=%d %% (pico %d)  Indice=%d %s  WiFi=%d MQTT=%d\n",
                numeroJson(med.temperatura, tmp, sizeof tmp), med.luz, med.ruido, med.ruidoInst,
                med.indice, NOMBRE_ESTADO[med.estado], WiFi.status() == WL_CONNECTED, (int)mqttConectado);
}

// =============================================================================
//  Tarea MQTT (núcleo 0)
// =============================================================================

// Corre dentro de la tarea MQTT: solo copia la petición a la cola y loop() la ejecuta.
void alRecibirMqtt(char* topico, byte* carga, unsigned int largo) {
  size_t nPrefijo = strlen(PREFIJO_RPC_PETICION);
  if (strncmp(topico, PREFIJO_RPC_PETICION, nPrefijo) != 0) return;
  ComandoRpc c;
  strlcpy(c.id, topico + nPrefijo, sizeof c.id);
  size_t n = min((size_t)largo, sizeof c.carga - 1);
  memcpy(c.carga, carga, n);
  c.carga[n] = '\0';
  xQueueSend(colaRpc, &c, 0);
}

void conectarMqtt() {
  char idCliente[32];
  snprintf(idCliente, sizeof idCliente, "%s-%012llx", NOMBRE_HOST, (unsigned long long)ESP.getEfuseMac());
  const char* clave = MQTT_CLAVE[0] ? MQTT_CLAVE : nullptr;
  if (mqtt.connect(idCliente, MQTT_USUARIO, clave)) {
    mqtt.subscribe(TOPICO_RPC_SUSCRIPCION);
    mqttRecienConectado = true;
    Serial.printf("MQTT conectado a %s\n", MQTT_SERVIDOR);
  } else {
    Serial.printf("MQTT: sin conexion (codigo %d), reintento en %lu s\n",
                  mqtt.state(), (unsigned long)(T_REINTENTO_MQTT_MS / 1000));
  }
}

void tareaMqtt(void*) {
  mqtt.setServer(MQTT_SERVIDOR, MQTT_PUERTO);
  mqtt.setCallback(alRecibirMqtt);
  mqtt.setBufferSize(MQTT_CARGA_MAX + MQTT_TOPICO_MAX + 16);
  mqtt.setKeepAlive(30);
  mqtt.setSocketTimeout(5);
  uint32_t tIntento = millis() - T_REINTENTO_MQTT_MS;
  static MensajeMqtt m;

  for (;;) {
    if (WiFi.status() != WL_CONNECTED) {
      mqttConectado = false;
    } else if (!mqtt.connected()) {
      mqttConectado = false;
      if (millis() - tIntento >= T_REINTENTO_MQTT_MS) {
        tIntento = millis();
        conectarMqtt();
      }
    } else {
      mqttConectado = true;
      mqtt.loop();
      while (mqtt.connected() && xQueueReceive(colaSalida, &m, 0) == pdTRUE) {
        if (!mqtt.publish(m.topico, m.carga)) {
          xQueueSendToFront(colaSalida, &m, 0);   // se reintenta en la próxima vuelta
          break;
        }
      }
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

// =============================================================================
//  Panel web
// =============================================================================

const char PANEL_HTML[] PROGMEM = R"html(<!DOCTYPE html>
<html lang="es"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Estación ambiental del aula</title>
<style>
:root{--fondo:#f3f4f6;--tarjeta:#fff;--texto:#1f2933;--sub:#52606d;--borde:#d9dee4;--acento:#1d4ed8}
*{box-sizing:border-box}
body{margin:0;font:15px/1.45 system-ui,-apple-system,"Segoe UI",Roboto,sans-serif;background:var(--fondo);color:var(--texto)}
header{background:#1f2933;color:#fff;padding:12px 16px;display:flex;flex-wrap:wrap;gap:4px 16px;align-items:baseline;justify-content:space-between}
header h1{margin:0;font-size:18px;font-weight:600}
#red{font-size:13px;color:#cbd2d9}
main{max-width:1040px;margin:0 auto;padding:12px;display:grid;gap:12px}
.fila{display:grid;gap:12px;grid-template-columns:repeat(auto-fit,minmax(210px,1fr))}
.tarjeta{background:var(--tarjeta);border:1px solid var(--borde);border-radius:8px;padding:12px 14px}
.et{font-size:12px;color:var(--sub);text-transform:uppercase;letter-spacing:.04em}
.valor{font-size:32px;font-weight:600;font-variant-numeric:tabular-nums}
.valor small{font-size:14px;font-weight:400;color:var(--sub)}
.confort{display:flex;flex-wrap:wrap;align-items:center;gap:12px 20px}
#estado{padding:6px 14px;border-radius:6px;color:#fff;font-weight:600;background:#52606d}
#alarmas span{display:inline-block;margin:2px 6px 2px 0;padding:3px 8px;border-radius:4px;font-size:13px;background:#eef0f3;color:var(--sub)}
#alarmas span.on{background:#fde8e8;color:#9b1c1c;font-weight:600}
canvas{display:block;width:100%;height:120px}
form{display:grid;gap:10px;grid-template-columns:repeat(auto-fit,minmax(150px,1fr));align-items:end}
label{display:grid;gap:3px;font-size:13px;color:var(--sub)}
input{font:inherit;padding:6px 8px;border:1px solid var(--borde);border-radius:6px;min-width:0}
button{font:inherit;padding:7px 12px;border-radius:6px;border:1px solid var(--acento);background:var(--acento);color:#fff;cursor:pointer}
button.sec{background:#fff;color:var(--acento)}
button.sec.activo{background:var(--acento);color:#fff}
button:focus-visible,input:focus-visible{outline:2px solid #f59e0b;outline-offset:2px}
.botones{display:flex;flex-wrap:wrap;gap:6px;margin-top:6px}
#aviso{font-size:13px;min-height:1.3em;margin-top:6px}
#titulo_hist{margin-bottom:8px}
</style></head><body>
<header><h1>Estación ambiental del aula</h1><div id="red">Conectando…</div></header>
<main>
<section class="tarjeta confort">
  <div><div class="et">Índice de confort</div><div class="valor"><span id="indice_confort">--</span> <small>/ 100</small></div></div>
  <div id="estado">--</div>
  <div id="alarmas"></div>
</section>
<section class="fila">
  <div class="tarjeta"><div class="et">Temperatura</div><div class="valor"><span id="temperatura">--</span> <small>°C</small></div></div>
  <div class="tarjeta"><div class="et">Luz</div><div class="valor"><span id="luz">--</span> <small>%</small></div></div>
  <div class="tarjeta"><div class="et">Ruido · promedio 10 s</div><div class="valor"><span id="ruido">--</span> <small>% · pico <span id="ruido_inst">--</span> %</small></div></div>
</section>
<section class="tarjeta"><div class="et" id="titulo_hist">Historial</div><div class="fila" id="graficos"></div></section>
<section class="fila">
  <div class="tarjeta">
    <div class="et">Variable en el display</div>
    <div class="botones" id="vars"></div>
    <div class="et" style="margin-top:12px">Buzzer</div>
    <div class="botones"><button type="button" id="btn_silencio">Silenciar</button></div>
  </div>
  <div class="tarjeta">
    <div class="et">Umbrales de confort</div>
    <form id="form_umbrales">
      <label>Temperatura mínima (°C)<input name="temp_min" type="number" step="0.5" min="0" max="50" required></label>
      <label>Temperatura máxima (°C)<input name="temp_max" type="number" step="0.5" min="0" max="50" required></label>
      <label>Luz mínima (%)<input name="luz_min" type="number" step="1" min="0" max="100" required></label>
      <label>Ruido máximo (%)<input name="ruido_max" type="number" step="1" min="5" max="100" required></label>
      <button type="submit">Guardar umbrales</button>
    </form>
    <div id="aviso" role="status"></div>
  </div>
</section>
</main>
<script>
const $ = id => document.getElementById(id);
const SERIES = [
  {k:'temperatura', t:'Temperatura (°C)', c:'#c2410c', d:1},
  {k:'luz', t:'Luz (%)', c:'#a16207', d:0, min:0, max:100},
  {k:'ruido', t:'Ruido (%)', c:'#6d28d9', d:0, min:0, max:100},
  {k:'indice', t:'Índice de confort', c:'#15803d', d:0, min:0, max:100}
];
const ESTADOS = {confortable:['Confortable','#15803d'], aceptable:['Aceptable','#a16207'], incomodo:['Incómodo','#b91c1c']};
const ALARMAS = [['alarma_ruido_sostenido','Ruido sostenido'],['alarma_temperatura','Temperatura fuera de rango'],['alarma_poca_luz','Poca iluminación']];
const VARS = [['temperatura','Temperatura'],['luz','Luz'],['ruido','Ruido'],['confort','Confort'],['hora','Hora']];
const CAMPOS_UMBRAL = ['temp_min', 'temp_max', 'luz_min', 'ruido_max'];
let est = null, hist = null, umbralesVistos = '';

$('graficos').innerHTML = SERIES.map(s => `<div><div class="et">${s.t}</div><canvas id="g_${s.k}"></canvas></div>`).join('');
$('vars').innerHTML = VARS.map(([k, t]) => `<button type="button" class="sec" data-var="${k}">${t}</button>`).join('');

function aviso(txt, error) { const a = $('aviso'); a.textContent = txt; a.style.color = error ? '#9b1c1c' : '#15803d'; }
function num(v, d) { return v == null ? '--' : Number(v).toFixed(d); }

async function enviar(url, datos) {
  try {
    const r = await fetch(url, {method:'POST', body:new URLSearchParams(datos)});
    const j = await r.json();
    aviso(j.ok ? 'Cambios aplicados' : (j.error || 'Error'), !j.ok);
    refrescarEstado();
  } catch (e) { aviso('La estación no respondió', true); }
}

function pintar(e) {
  $('indice_confort').textContent = e.listo ? e.indice_confort : '--';
  const [txt, color] = ESTADOS[e.estado] || ['--', '#52606d'];
  $('estado').textContent = e.listo ? txt : 'Midiendo…';
  $('estado').style.background = e.listo ? color : '#52606d';
  $('temperatura').textContent = e.listo ? num(e.temperatura, 1) : '--';
  for (const k of ['luz', 'ruido', 'ruido_inst']) $(k).textContent = e.listo ? e[k] : '--';
  $('alarmas').innerHTML = ALARMAS.map(([k, t]) => `<span class="${e[k] ? 'on' : ''}">${t}: ${e[k] ? 'activa' : 'normal'}</span>`).join('');
  $('red').textContent = `${e.hora} · WiFi ${e.rssi} dBm · MQTT ${e.mqtt ? 'conectado' : 'desconectado'} · RTC ${e.rtc ? 'ok' : 'sin hora'}`;
  for (const b of $('vars').children) b.classList.toggle('activo', b.dataset.var === e.display);
  $('btn_silencio').textContent = e.silencio ? 'Reactivar buzzer' : 'Silenciar buzzer';
  // El formulario solo se rellena cuando cambian los umbrales de la estación
  // (al cargar o por una RPC), para no borrar lo que el usuario está escribiendo.
  const actuales = CAMPOS_UMBRAL.map(k => e[k]).join();
  if (actuales !== umbralesVistos) {
    const f = $('form_umbrales');
    for (const k of CAMPOS_UMBRAL) f[k].value = e[k];
    umbralesVistos = actuales;
  }
}

// Líneas de referencia de cada gráfico: umbrales vigentes y límites del índice.
function referencias(k) {
  if (!est) return [];
  return {temperatura:[est.temp_min, est.temp_max], luz:[est.luz_min], ruido:[est.ruido_max], indice:[50, 75]}[k];
}

function dibujar(s) {
  const cv = $('g_' + s.k), dpr = window.devicePixelRatio || 1;
  const w = cv.clientWidth, h = cv.clientHeight;
  cv.width = w * dpr; cv.height = h * dpr;
  const g = cv.getContext('2d');
  g.setTransform(dpr, 0, 0, dpr, 0, 0);
  g.clearRect(0, 0, w, h);
  const datos = hist ? hist[s.k] : [], total = hist ? hist.max : 120, refs = referencias(s.k);
  let min = s.min, max = s.max;
  if (min === undefined) {
    const v = datos.filter(x => x != null).concat(refs);
    min = v.length ? Math.floor(Math.min(...v) - 1) : 15;
    max = v.length ? Math.ceil(Math.max(...v) + 1) : 30;
  }
  const izq = 30, der = 4, arr = 6, aba = 16;
  const X = i => izq + (w - izq - der) * i / Math.max(total - 1, 1);
  const Y = v => arr + (h - arr - aba) * (1 - (v - min) / (max - min));
  g.font = '11px system-ui,sans-serif'; g.fillStyle = '#52606d';
  g.textAlign = 'right'; g.fillText(max, izq - 4, arr + 8); g.fillText(min, izq - 4, h - aba);
  g.textAlign = 'left'; g.fillText(hist ? `-${Math.round(total * hist.periodo_s / 60)} min` : '', izq, h - 2);
  g.textAlign = 'right'; g.fillText('ahora', w - der, h - 2);
  g.strokeStyle = '#d9dee4'; g.lineWidth = 1; g.strokeRect(izq, arr, w - izq - der, h - arr - aba);
  g.setLineDash([4, 3]); g.strokeStyle = '#9aa5b1';
  for (const r of refs) { g.beginPath(); g.moveTo(izq, Y(r)); g.lineTo(w - der, Y(r)); g.stroke(); }
  g.setLineDash([]); g.strokeStyle = s.c; g.lineWidth = 2; g.beginPath();
  let trazando = false;
  const desfase = total - datos.length;   // la muestra más reciente queda en el borde derecho
  datos.forEach((v, i) => {
    if (v == null) { trazando = false; return; }
    const x = X(desfase + i), y = Y(Math.min(max, Math.max(min, v)));
    trazando ? g.lineTo(x, y) : g.moveTo(x, y);
    trazando = true;
  });
  g.stroke();
}

function dibujarTodo() { SERIES.forEach(dibujar); }

async function refrescarEstado() {
  try {
    est = await (await fetch('/api/estado', {cache:'no-store'})).json();
    pintar(est);
  } catch (e) { $('red').textContent = 'Sin conexión con la estación'; }
}

async function refrescarHistorial() {
  try {
    hist = await (await fetch('/api/historial', {cache:'no-store'})).json();
    $('titulo_hist').textContent = `Últimos ${Math.round(hist.max * hist.periodo_s / 60)} minutos`;
    dibujarTodo();
  } catch (e) {}
}

$('vars').onclick = e => { const v = e.target.dataset.var; if (v) enviar('/api/display', {var: v}); };
$('btn_silencio').onclick = () => enviar('/api/silencio', {valor: est && est.silencio ? 0 : 1});
$('form_umbrales').onsubmit = e => { e.preventDefault(); enviar('/api/umbrales', Object.fromEntries(new FormData(e.target))); };
window.addEventListener('resize', dibujarTodo);

refrescarEstado().then(refrescarHistorial);
setInterval(refrescarEstado, 2000);
setInterval(refrescarHistorial, 10000);
</script></body></html>)html";

void enviarJson(int codigo, const char* json) {
  server.sendHeader("Cache-Control", "no-store");
  server.send(codigo, "application/json", json);
}

void webPanel() { server.send(200, "text/html; charset=utf-8", PANEL_HTML); }

void webEstado() {
  static char buf[1024];
  char hora[24];
  textoHora(hora, sizeof hora);
  buf[0] = '\0';
  agregar(buf, sizeof buf, "{\"hora\":\"%s\",\"ts\":%llu,\"listo\":%s,",
          hora, (unsigned long long)epochMs(), boolJson(hayMedicion));
  agregarMediciones(buf, sizeof buf);
  agregar(buf, sizeof buf, ",");
  agregarUmbrales(buf, sizeof buf);
  agregar(buf, sizeof buf,
          ",\"display\":\"%s\",\"silencio\":%s,\"wifi\":%s,\"rssi\":%d,\"ip\":\"%s\","
          "\"mqtt\":%s,\"rtc\":%s,\"uptime_s\":%lu}",
          NOMBRE_VAR[varDisplay], boolJson(silencio), boolJson(WiFi.status() == WL_CONNECTED),
          (int)WiFi.RSSI(), WiFi.localIP().toString().c_str(), boolJson(mqttConectado),
          boolJson(rtcOk), (unsigned long)(millis() / 1000));
  enviarJson(200, buf);
}

// Agrega "nombre":[...] con las muestras del historial, de la más antigua a la más reciente.
void agregarSerie(String& s, const char* nombre, float (*valor)(const Muestra&), uint8_t decimales) {
  s += ",\"";
  s += nombre;
  s += "\":[";
  uint16_t inicio = (histSiguiente + N_HISTORIAL - histCantidad) % N_HISTORIAL;
  for (uint16_t i = 0; i < histCantidad; i++) {
    float v = valor(historial[(inicio + i) % N_HISTORIAL]);
    if (i) s += ',';
    if (isnan(v)) s += "null";
    else s += String(v, (unsigned int)decimales);
  }
  s += ']';
}

void webHistorial() {
  String s;
  s.reserve(64 + histCantidad * 18);
  s = "{\"periodo_s\":";
  s += T_HISTORIAL_MS / 1000;
  s += ",\"max\":";
  s += N_HISTORIAL;
  agregarSerie(s, "temperatura", [](const Muestra& m) { return m.temp10 == INT16_MIN ? NAN : m.temp10 / 10.0f; }, 1);
  agregarSerie(s, "luz",    [](const Muestra& m) { return (float)m.luz; }, 0);
  agregarSerie(s, "ruido",  [](const Muestra& m) { return (float)m.ruido; }, 0);
  agregarSerie(s, "indice", [](const Muestra& m) { return (float)m.indice; }, 0);
  s += '}';
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", s);
}

void leerArgumento(const char* nombre, float& destino) {
  if (server.hasArg(nombre) && server.arg(nombre).length() > 0) destino = server.arg(nombre).toFloat();
}

void webUmbrales() {
  Umbrales u = umbrales;
  leerArgumento("temp_min", u.tempMin);
  leerArgumento("temp_max", u.tempMax);
  leerArgumento("luz_min", u.luzMin);
  leerArgumento("ruido_max", u.ruidoMax);
  const char* error;
  if (!cambiarUmbrales(u, &error)) {
    char resp[128];
    snprintf(resp, sizeof resp, "{\"ok\":false,\"error\":\"%s\"}", error);
    enviarJson(400, resp);
    return;
  }
  enviarJson(200, "{\"ok\":true}");
}

void webDisplay() {
  int i = indiceVariable(server.arg("var").c_str());
  if (i < 0) {
    enviarJson(400, "{\"ok\":false,\"error\":\"variable desconocida\"}");
    return;
  }
  cambiarDisplay((VarDisplay)i);
  enviarJson(200, "{\"ok\":true}");
}

void webSilencio() {
  cambiarSilencio(server.arg("valor") == "1");
  enviarJson(200, "{\"ok\":true}");
}

void iniciarServidorWeb() {
  server.on("/", HTTP_GET, webPanel);
  server.on("/api/estado", HTTP_GET, webEstado);
  server.on("/api/historial", HTTP_GET, webHistorial);
  server.on("/api/umbrales", HTTP_POST, webUmbrales);
  server.on("/api/display", HTTP_POST, webDisplay);
  server.on("/api/silencio", HTTP_POST, webSilencio);
  server.onNotFound([]() { server.send(404, "text/plain", "No encontrado"); });
  server.begin();
}

// =============================================================================
//  setup() y loop()
// =============================================================================

void setup() {
  Serial.begin(115200);
  Serial.println("\nEstacion ambiental del aula");

  pinMode(PIN_BOTON, INPUT_PULLUP);
  pinMode(PIN_BUZZER, OUTPUT);
  digitalWrite(PIN_BUZZER, !NIVEL_BUZZER_ON);
#if USAR_RGB_6812
  rgb.begin();
#else
  pinMode(PIN_ROJO, OUTPUT);
  pinMode(PIN_AMARILLO, OUTPUT);
  pinMode(PIN_VERDE, OUTPUT);
#endif
  analogReadResolution(12);

  Wire.begin(PIN_SDA, PIN_SCL);
  Serial.printf("I2C: HT16K33 %s, TM1650 %s, DS1307 %s\n",
                i2cPresente(DIR_HT16K33) ? "ok" : "NO",
                i2cPresente(DIR_TM1650_CTRL) ? "ok" : "NO",
                i2cPresente(DIR_DS1307) ? "ok" : "NO");
  iniciarMatriz();
  iniciarDisplay();
  mostrarTexto("----");
  mostrarCara(ACEPTABLE);
  mostrarSemaforo(ACEPTABLE);

  cargarConfiguracion();
  colaSalida = xQueueCreate(16, sizeof(MensajeMqtt));
  colaRpc    = xQueueCreate(4, sizeof(ComandoRpc));

  WiFi.mode(WIFI_STA);
  WiFi.setHostname(NOMBRE_HOST);
  WiFi.setSleep(false);              // respuesta más rápida del panel web
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_CLAVE);

  // Hora: primero el DS1307 (funciona sin Internet); NTP la corrige si hay conexión.
  sntp_set_time_sync_notification_cb(alSincronizarNtp);
  configTzTime(ZONA_HORARIA, SERVIDOR_NTP1, SERVIDOR_NTP2);
  time_t epochRtc;
  rtcOk = rtcLeer(epochRtc);
  if (rtcOk) {
    struct timeval tv = {epochRtc, 0};
    settimeofday(&tv, nullptr);
  }
  char hora[24];
  textoHora(hora, sizeof hora);
  Serial.printf("Hora inicial (%s): %s\n", rtcOk ? "DS1307" : "sin RTC, se espera NTP", hora);

  iniciarServidorWeb();
  xTaskCreatePinnedToCore(tareaMqtt, "mqtt", 8192, nullptr, 1, nullptr, 0);
}

void loop() {
  static uint32_t tMedir = 0, tHistorial = 0, tTelemetria = 0, tDisplay = 0, tLog = 0;
  uint32_t ahora = millis();

  muestrearSonido(ahora);
  atenderBoton(ahora);
  if (cada(tMedir, T_SENSORES_MS, ahora)) medir(ahora);
  if (cada(tHistorial, T_HISTORIAL_MS, ahora)) guardarHistorial();
  if (cada(tTelemetria, T_TELEMETRIA_MS, ahora)) publicarTelemetria(nullptr, false);
  if (cada(tDisplay, T_DISPLAY_MS, ahora)) actualizarDisplay(ahora);
  if (cada(tLog, T_LOG_MS, ahora)) imprimirResumen();
  actualizarBuzzer(ahora);
  atenderEventosRed();
  atenderWifi(ahora);
  server.handleClient();
}
