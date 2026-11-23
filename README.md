# Estación ambiental de sala de clases u oficina

## 1. Qué es y qué cumple de la pauta

Firmware para ESP32 del Proyecto 4 (Internet de las Cosas · DISC · Universidad Católica del Norte). Mide temperatura (NTC), iluminación (LDR) y ruido sostenido (micrófono), calcula un índice de confort de 0 a 100 y presenta el estado en salidas locales, un panel web servido por el propio ESP32 sin Internet y ThingsBoard por MQTT.

- **Índice de confort con histéresis**: ponderación temperatura (40 %), luz (30 %) y ruido (30 %), estados `incomodo` / `aceptable` / `confortable` con histéresis de ±3 puntos y degradación de `confortable` a `aceptable` ante alarmas activas → `src/dominio/confort.{h,cpp}`.
- **Ruido sostenido con promedio móvil y termistor NTC**: muestreo a 4 kHz en ventanas pico a pico de 100 ms y promedio móvil de 10 s (100 ventanas) para ignorar aplausos o golpes aislados; ecuación Beta del NTC en lógica pura → `src/drivers/sensores.{h,cpp}`, `src/dominio/promedio_movil.{h,cpp}`, `src/dominio/termistor.{h,cpp}`.
- **Caras, semáforo y display**: caras contenta/neutra/triste en matriz 8×8 HT16K33, semáforo tricolor (o LED RGB 6812) y display de 4 dígitos TM1650 con caché de escritura → `src/drivers/matriz_ht16k33.{h,cpp}`, `src/drivers/actuadores.{h,cpp}`, `src/drivers/display_tm1650.{h,cpp}`, `src/dominio/formato_display.{h,cpp}`.
- **Pulsador y alarmas con silencio inteligente**: pulsación corta cambia la variable del display; pulsación larga (1,5 s) silencia/reactiva el buzzer. Las alarmas tienen confirmación temporal (3 s en temperatura y luz; inmediata en ruido ya filtrado), histéresis de retorno y máscara de silencio que vuelve a sonar si aparece una alarma nueva → `src/drivers/actuadores.{h,cpp}`, `src/dominio/alarmas.{h,cpp}`, `src/servicios/comandos.{h,cpp}`.
- **Historial circular en RAM**: 120 muestras tomadas cada 5 s (últimos 10 minutos) → `src/dominio/historial.{h,cpp}`.
- **Panel HTTP local sin Internet**: interfaz HTML/CSS/JS autocontenida en `PROGMEM`, gráficos en `<canvas>`, actualización en vivo y formularios con protección CSRF → `src/servicios/web_servicio.{h,cpp}`, `src/servicios/panel_web.{h,cpp}`, `src/servicios/json_estado.{h,cpp}`.
- **MQTT para ThingsBoard**: telemetría cada 10 s con marca de tiempo UTC (`ts` desde DS1307/NTP), eventos de alarma inmediatos, atributos de cliente y comandos RPC bidireccionales → `src/servicios/mqtt_servicio.{h,cpp}`, `src/servicios/rpc.{h,cpp}`, `src/servicios/reloj.{h,cpp}`, `src/drivers/rtc_ds1307.{h,cpp}`.
- **Código no bloqueante**: temporizadores sin `delay()`, `server.enableDelay(false)`, reconexión WiFi no bloqueante y tarea MQTT dedicada en el núcleo 0 → `EstacionAmbiental.ino`, `src/dominio/temporizador.h`, `src/servicios/red.{h,cpp}`, `src/servicios/mqtt_servicio.{h,cpp}`.
- **Credenciales separadas**: `secrets.h` excluido en `.gitignore` y plantilla versionada en `secrets_ejemplo.h`.

## 2. Arquitectura

Las dependencias entre capas siguen la dirección `dominio (puro) <- drivers <- servicios <- app`:

- **`src/dominio/`** es el núcleo puro en C++17 y no depende de hardware ni de otras capas (sin `Arduino.h` ni APIs del ESP32).
- **`src/drivers/`** encapsula el hardware y usa el dominio (mapa de 7 segmentos, validación y conversión BCD, promedio móvil y conversión del termistor).
- **`src/servicios/`** usa drivers y dominio. Dentro de esta capa, `mqtt_servicio` queda acotado al transporte MQTT (`PubSubClient`, reconexión y slot de reintento) y las colas FreeRTOS, mientras que `rpc` concentra el parseo JSON y el despacho por tabla de comandos RPC (sin conocer `PubSubClient`, `WiFiClient` ni `secrets.h`).
- **`EstacionAmbiental.ino`** (capa de aplicación) orquesta `setup()`, `loop()` y los temporizadores.

```mermaid
flowchart LR
  subgraph C1["Núcleo 1 · loop() (dueño único del estado)"]
    direction TB
    AP["App (EstacionAmbiental.ino): setup(), loop() y orquestación"]
    SV["Servicios (src/servicios/): almacen NVS, comandos, red, reloj, web, json, rpc"]
    DR["Drivers (src/drivers/): I2C, HT16K33, TM1650, DS1307, ADC, GPIO"]
    DM["Dominio C++17 puro (src/dominio/): confort, umbrales, alarmas, historial, termistor, display, fecha"]
    AP -->|usa| SV
    AP -->|usa| DR
    AP -->|usa| DM
    SV -->|usa| DR
    SV -->|usa| DM
    DR -->|usa| DM
  end

  subgraph Q["Colas FIFO FreeRTOS"]
    direction TB
    QN["colaNormal (16): telemetría periódica y atributos"]
    QU["colaUrgente (8): eventos de alarma y respuestas RPC"]
    QR["colaRpc (4): peticiones RPC entrantes"]
  end

  subgraph C0["Núcleo 0 · tareaMqtt"]
    MQ["mqtt_servicio.cpp: transporte PubSubClient y slot local de reintento"]
  end

  SV -->|"SendToBack (descarta frente si llena)"| QN
  SV -->|"SendToBack (nunca descarta frente)"| QU
  QN -->|"drena tras colaUrgente"| MQ
  QU -->|"prioridad"| MQ
  MQ -->|"alRecibirMqtt"| QR
  QR -->|"mqttAtender() → rpcEjecutar()"| SV
```

Estructura del repositorio:

```text
EstacionAmbiental/
├── EstacionAmbiental.ino            # Capa de aplicación: setup(), loop() y orquestación
├── secrets_ejemplo.h                # Plantilla de credenciales WiFi y MQTT (copiar a secrets.h)
├── .gitignore                       # Ignora secrets.h y build/
├── README.md                        # Documentación del proyecto
├── pruebas/
│   └── prueba_logica.cpp            # Pruebas unitarias en PC sobre src/dominio/
└── src/
    ├── config.h                     # Pines, direcciones I2C, tiempos, pesos, histéresis y tamaños
    ├── tipos.h                      # Enums y estructuras compartidas (Mediciones, Umbrales, Alarma, Muestra)
    ├── dominio/
    │   ├── confort.{h,cpp}          # Puntajes por variable, índice 0-100 e histéresis de estado
    │   ├── umbrales.{h,cpp}         # Parser estricto, redondeo, validación, CAMPOS_UMBRAL, CRC-32 y BlobUmbrales
    │   ├── alarmas.{h,cpp}          # Confirmación temporal, histéresis, máscara de silencio y buzzer
    │   ├── promedio_movil.{h,cpp}   # Ventana deslizante de 100 muestras (10 s) para ruido
    │   ├── termistor.{h,cpp}        # Conversión mV → °C del NTC (ecuación Beta, ambas polaridades y rangos)
    │   ├── historial.{h,cpp}        # Búfer circular de 120 muestras (10 min)
    │   ├── formato_display.{h,cpp}  # Mapa de 7 segmentos y formato de texto de 4 dígitos
    │   ├── fecha.{h,cpp}            # Validación y conversión BCD, calendario gregoriano (2024–2099) y epoch UTC
    │   └── temporizador.h           # Helper inline cada() seguro ante desbordamiento de uint32_t
    ├── drivers/
    │   ├── i2c_bus.{h,cpp}          # Inicialización del bus I2C y lecturas/escrituras con ACK
    │   ├── matriz_ht16k33.{h,cpp}   # Control de matriz LED 8×8 HT16K33 y orientación
    │   ├── display_tm1650.{h,cpp}   # Control de display TM1650 con caché para evitar tráfico I2C repetido
    │   ├── rtc_ds1307.{h,cpp}       # Lectura/escritura UTC del DS1307 con verificación por relectura
    │   ├── sensores.{h,cpp}         # ADC para NTC (usa termistor), LDR y muestreo de sonido a 4 kHz
    │   └── actuadores.{h,cpp}       # Semáforo (o RGB 6812), buzzer y pulsador con antirrebote
    └── servicios/
        ├── almacen.{h,cpp}          # Lectura/escritura atómica en NVS (Preferences)
        ├── comandos.{h,cpp}         # Puerta única de cambios de configuración (botón, web y RPC)
        ├── red.{h,cpp}              # WiFi STA, mDNS (estacion-aula.local) y reintentos no bloqueantes
        ├── reloj.{h,cpp}            # Zona horaria, callback SNTP atómico y respaldo con DS1307
        ├── json_estado.{h,cpp}      # Serialización JSON sin heap compartida entre panel web y MQTT
        ├── mqtt_servicio.{h,cpp}    # Transporte MQTT en núcleo 0 (PubSubClient) y colas FreeRTOS
        ├── rpc.{h,cpp}              # Parseo JSON y despacho por tabla de comandos RPC de ThingsBoard
        ├── panel_web.h              # Declaración extern const char PANEL_HTML[]
        ├── panel_web.cpp            # Recurso HTML/CSS/JS del panel local almacenado en flash (PROGMEM)
        └── web_servicio.{h,cpp}     # Servidor HTTP local (puerto 80), endpoints REST y control CSRF
```

## 3. Conexiones

En la placa de expansión: `S` = señal, `V` = alimentación, `G` = GND.

| Pin ESP32 | Periférico / función | Notas |
|---|---|---|
| `GPIO 21` (SDA) / `GPIO 22` (SCL) | Bus I2C: HT16K33 (`0x70`), TM1650 (`0x24`, dígitos `0x34–0x37`), DS1307 (`0x68`) | Bus compartido |
| `GPIO 36` | Termistor NTC MF52AT | Entrada analógica ADC1 |
| `GPIO 34` | Fotorresistencia (LDR) | Entrada analógica ADC1 |
| `GPIO 35` | Sensor de sonido (salida analógica) | Entrada analógica ADC1 |
| `GPIO 32` | Pulsador | `INPUT_PULLUP` (activo en bajo) |
| `GPIO 25` / `26` / `27` | Semáforo: rojo / amarillo / verde | Activo con `USAR_RGB_6812 = 0` |
| `GPIO 27` | DIN del módulo RGB 6812 | Activo con `USAR_RGB_6812 = 1` |
| `GPIO 13` | Buzzer activo | Activo en alto |

Notas de alimentación:
- Los tres sensores analógicos usan **ADC1** (`GPIO 32–39`) porque **ADC2 no funciona con el WiFi encendido**, y deben alimentarse a **3,3 V** para no superar el rango del ADC.
- El **DS1307** requiere **5 V** en `VCC` para responder por I2C.
- **Pull-ups del módulo DS1307**: muchos módulos comerciales (como Tiny RTC) traen resistencias pull-up de `SDA`/`SCL` conectadas a **5 V**. Como los pines del ESP32 no toleran 5 V, revisar el módulo y retirar esas resistencias (o usar conversor de nivel lógico) para mantener el bus I2C en 3,3 V.

## 4. Cómo compilar y cargar

### Arduino IDE 2

1. En *Archivo → Preferencias → URLs adicionales de gestor de placas*, añadir:
   `https://espressif.github.io/arduino-esp32/package_esp32_index.json`
2. En *Gestor de placas*, instalar **esp32 by Espressif** versión **3.x** (probado en 3.3.12 / ESP-IDF 5).
3. En *Gestor de bibliotecas*, instalar **PubSubClient** (2.8) y **ArduinoJson** (v6 o v7). Instalar **Adafruit NeoPixel** solo si se activa `USAR_RGB_6812 = 1`.
4. Copiar `secrets_ejemplo.h` como `secrets.h` en la raíz del proyecto y completar `WIFI_SSID`, `WIFI_CLAVE`, `MQTT_SERVIDOR` y `MQTT_USUARIO`.
5. Abrir `EstacionAmbiental.ino` (la carpeta del sketch debe llamarse `EstacionAmbiental`).
6. Seleccionar placa **ESP32 Dev Module** y puerto `/dev/ttyUSB0` (en Linux el usuario debe pertenecer al grupo `uucp` o `dialout`).
7. Pulsar **Subir**. Si se detiene en `Connecting....`, mantener presionado el botón **BOOT** del ESP32 hasta que inicie la transferencia.
8. Abrir el **Monitor serie** a **115200 baudios** para ver el estado del bus I2C y la IP asignada.

### arduino-cli

Con `secrets.h` ya creado a partir de `secrets_ejemplo.h`:

```bash
arduino-cli config add board_manager.additional_urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core update-index
arduino-cli core install esp32:esp32
arduino-cli lib install PubSubClient ArduinoJson
arduino-cli board list
arduino-cli compile --fqbn esp32:esp32:esp32 .
arduino-cli upload -p /dev/ttyUSB0 --fqbn esp32:esp32:esp32 .
arduino-cli monitor -p /dev/ttyUSB0 -c baudrate=115200
```

Nota: si activas `USAR_RGB_6812 = 1` en `src/config.h`, instala también la biblioteca del LED RGB:

```bash
arduino-cli lib install "Adafruit NeoPixel"
```

## 5. ThingsBoard

1. Crear un dispositivo en ThingsBoard, copiar su **Access Token** y configurarlo en `MQTT_USUARIO` dentro de `secrets.h` (`MQTT_CLAVE ""`, puerto `1883`).
2. **Telemetría** (`v1/devices/me/telemetry`): se envía cada 10 s y de forma inmediata ante cambios de alarma. Si hay hora válida (DS1307 o NTP) incluye `ts` en ms UTC (`{"ts":1730000000000,"values":{...}}`); si no, se envía un objeto plano y ThingsBoard asigna la hora de llegada.
   - Claves: `temperatura` (°C o `null`), `luz` (%), `ruido` (% promedio móvil 10 s), `ruido_inst` (% pico del último segundo), `indice_confort` (0–100), `estado` (`incomodo` | `aceptable` | `confortable`), `alarma_ruido_sostenido`, `alarma_temperatura`, `alarma_poca_luz`, y `evento` (solo en cambios de alarma: `ruido_sostenido_activa`/`_normal`, `temperatura_fuera_de_rango_activa`/`_normal`, `poca_iluminacion_activa`/`_normal`). Si cambian varias alarmas en un mismo ciclo de medición, `evento` las agrupa separadas por coma en un solo mensaje urgente (por ejemplo `"temperatura_fuera_de_rango_activa,poca_iluminacion_activa"`), ya que ThingsBoard indexa por `ts` y dos mensajes con el mismo milisegundo se sobrescriben.
3. **Reglas de alarma**: en el *Device Profile* de ThingsBoard, definir reglas sobre `alarma_ruido_sostenido`, `alarma_temperatura` y `alarma_poca_luz` (crear alarma cuando el valor sea `true` y limpiarla cuando sea `false`).
4. **Atributos de cliente publicados** (`v1/devices/me/attributes`): se publican al conectar y tras cada cambio efectivo de configuración: `temp_min`, `temp_max`, `luz_min`, `ruido_max`, `display`, `silencio`, `ip`.
5. **Comandos RPC** (`v1/devices/me/rpc/request/+` → `v1/devices/me/rpc/response/<id>`):

```json
{"method": "setUmbrales", "params": {"temp_min": 19.5, "temp_max": 25.0, "luz_min": 35, "ruido_max": 65}}
{"method": "getUmbrales", "params": {}}
{"method": "setSilencio", "params": true}
{"method": "setSilencio", "params": {"valor": false}}
{"method": "getSilencio", "params": {}}
{"method": "setDisplay",  "params": "luz"}
{"method": "setDisplay",  "params": {"var": "hora"}}
{"method": "getDisplay",  "params": {}}
```

- `setUmbrales` acepta subconjuntos de campos (como número o texto numérico con punto decimal) y devuelve el objeto JSON con los umbrales resultantes o `{"error":"..."}`.
- `setSilencio` devuelve `true` o `false` según el estado efectivo (si no hay alarmas activas no se silencia y devuelve `false`).
- `setDisplay` acepta el nombre (`temperatura`, `luz`, `ruido`, `confort`, `hora`), el índice entero `0–4` o `{"var":"..."}` y devuelve el nombre vigente entre comillas.

## 6. API HTTP local

Disponible en `http://<IP>/` y `http://estacion-aula.local/` dentro de la red local sin acceso a Internet.

| Ruta | Método | Parámetros | Respuesta |
|---|---|---|---|
| `/` | `GET` | — | Panel web HTML/CSS/JS embebido en flash |
| `/api/estado` | `GET` | — | JSON con `hora`, `ts`, `listo`, mediciones, `alarma_*`, umbrales, `luz_min_max`, `indice_aceptable`, `indice_confortable`, `display`, `silencio`, `wifi`, `rssi`, `ip`, `mqtt`, `rtc`, `uptime_s` |
| `/api/historial` | `GET` | — | JSON con `periodo_s` (5), `max` (120) y series `temperatura`, `luz`, `ruido`, `indice` |
| `/api/umbrales` | `POST` | Formulario: `temp_min`, `temp_max`, `luz_min`, `ruido_max` (opcionales) | `200 {"ok":true}` o `400 {"ok":false,"error":"..."}` |
| `/api/display` | `POST` | Formulario: `var` (`temperatura` \| `luz` \| `ruido` \| `confort` \| `hora`) | `200 {"ok":true}` o `400 {"ok":false,"error":"variable desconocida"}` |
| `/api/silencio` | `POST` | Formulario: `valor` (`1` \| `0`) | `200 {"ok":true,"silencio":true\|false}` |

Todos los `POST` exigen la cabecera `X-Estacion` (protección CSRF: fuerza *preflight* CORS que el servidor no responde). Sin ella devuelven `403 {"ok":false,"error":"falta cabecera X-Estacion"}`.

```bash
curl -X POST http://estacion-aula.local/api/umbrales \
  -H "X-Estacion: 1" \
  -d "temp_min=20&temp_max=26&luz_min=40&ruido_max=60"
```

## 7. Calibración

Constantes configurables en `src/config.h` (umbrales de fábrica en `src/tipos.h`):

- `SONIDO_PP_MAX` (`1500`): cuentas ADC pico a pico que equivalen a `100 %` de ruido; ajustar según la ganancia del micrófono y las lecturas del monitor serie.
- `LUZ_INVERTIDA` (`false`): pasar a `true` si la señal del módulo LDR baja al aumentar la luz.
- `NTC_HACIA_VCC` (`true`): `true` con NTC entre `VCC` y señal `S` (resistencia fija de 10 kΩ a `GND`); pasar a `false` si la temperatura desciende al calentar el sensor.
- `MATRIZ_INVERTIR_FILAS`, `MATRIZ_TRANSPONER`, `MATRIZ_CORREGIR_COLUMNA` (`false`): corrigen cara invertida, girada 90° o corrida una columna (cableado tipo Adafruit).
- `USAR_RGB_6812` (`0`): `0` selecciona el módulo semáforo (GPIO 25/26/27); `1` selecciona el LED RGB 6812 (GPIO 27).
- Umbrales por defecto (`UMBRALES_FABRICA`): temperatura **20–26 °C**, luz **≥ 40 %** y ruido **≤ 60 %** (criterios justificados en el informe).
- **Escalas**: luz y ruido representan porcentajes de la escala relativa de cada sensor (0–100 %), no mediciones calibradas en lux ni en dB.

## 8. Pruebas en PC

Toda la lógica de `src/dominio/` es C++17 sin dependencias de Arduino ni del ESP32 y se ejecuta en PC con:

```bash
g++ -std=c++17 -Wall -Wextra pruebas/prueba_logica.cpp src/dominio/*.cpp -o prueba && ./prueba
```

Cubren: índice de confort (incluyendo `NAN` y `luz_min = 0`), bordes de histéresis de estado y degradación de estado por alarmas; `parsearFloatEstricto` (espacios, campo ausente, texto no numérico y rechazo de coma decimal), validación y redondeo de umbrales, carga parcial, CRC-32 IEEE y verificación de `BlobUmbrales` (incluyendo campo `reservado` en cero y ausencia de relleno implícito); confirmación temporal (`T_CONFIRMAR_ALARMA_MS`), bordes de histéresis y máscara de silencio integrada en `alarmasEvaluar()`; termistor real (`ntcTemperaturaDesdeMv`) en ambas polaridades (`NTC_HACIA_VCC` `true`/`false`), márgenes de fallo y límites de temperatura; `bcdValido`, conversión BCD, validación de calendario gregoriano (años bisiestos y rango 2024–2099) y `epochDesdeFecha` contra `gmtime`; temporizador `cada()` con desbordamiento (*rollover*) de `uint32_t`; tabla de 7 segmentos y formateo del display; búfer circular del historial y promedio móvil de 100 ventanas.

## 9. Diseño de datos y concurrencia (ACID aplicado al firmware)

- **Atomicidad**: los cuatro umbrales se persisten en una única clave NVS mediante un solo `putBytes` (`BlobUmbrales` con versión, campo `reservado` en cero sin relleno implícito y CRC-32). NVS escribe la entrada nueva antes de invalidar la anterior, evitando estados parciales ante cortes de energía; `comandosCambiarUmbrales()` y `comandosCambiarDisplay()` omiten la escritura en flash y la notificación si el valor no cambió, y `comandosCambiarUmbrales()` solo actualiza la RAM si la escritura en NVS tiene éxito.
- **Consistencia**: tanto la API HTTP (`/api/umbrales`) como la RPC (`setUmbrales`) validan entradas textuales con el mismo parser estricto (`parsearFloatEstricto`), rechazando valores no numéricos o con coma decimal con `"valor no numerico"`. Cualquier cambio pasa por `comandos.cpp`, donde se redondea (`0,5 °C` en temperatura, `1 %` en luz/ruido) y se valida tanto al entrar como al cargar desde NVS (si el blob falla se restauran `UMBRALES_FABRICA`). `alarmasEvaluar()` aplica internamente la regla de silencio tras evaluar, y el límite `luz_min ≤ 95 %` garantiza que la alarma de poca luz siempre pueda superar `luz_min + HIST_LUZ` (5 %) y apagarse.
- **Aislamiento**: `loop()` (núcleo 1) es el único escritor del estado compartido y despacha las peticiones de `colaRpc` mediante `rpcEjecutar()`. La tarea MQTT (núcleo 0) se comunica solo por colas FIFO FreeRTOS (`colaNormal`, `colaUrgente`, `colaRpc`) usando siempre `xQueueSendToBack`; los indicadores de estado entre tareas (`conectado`, `recienConectado`, `ntpPendiente`) usan operaciones atómicas (`__atomic_*`). Cuando cae el WiFi, `tareaMqtt` cierra explícitamente la sesión y el socket TCP para no quedar colgada hasta vencer el *keep-alive*.
- **Durabilidad**: umbrales y variable de display se guardan en NVS y la hora persiste en el DS1307 con batería. La telemetría MQTT es QoS 0 de mejor esfuerzo: si `colaNormal` se llena, únicamente `loop()` descarta el elemento más antiguo; `colaUrgente` nunca descarta por el frente (si se llena se descarta el mensaje nuevo con aviso por Serial). Ante un `publish()` fallido, el mensaje se retiene en un slot local de la tarea sin reencolarlo y la tarea fuerza la recuperación de la conexión para reintentarlo al restablecer el enlace sin perder orden ni bloquear las colas.

## 10. Limitaciones conocidas

- **Cliente HTTP lento**: el servidor `WebServer` es síncrono dentro de `loop()`; una conexión abierta sin enviar datos puede frenar `loop()` hasta 5 s (`WEBSERVER_MAX_LINE_WAIT` del núcleo Arduino ESP32).
- **Telemetría QoS 0**: `PubSubClient` publica con QoS 0 (mejor esfuerzo, sin confirmación de entrega ni almacenamiento en flash durante desconexiones largas).
- **Escalas relativas**: luz y ruido se miden como porcentaje de la escala de los sensores analógicos, no en lux ni en dB.
- **Historial volátil**: los últimos 10 minutos viven solo en RAM y se borran al reiniciar la placa.
