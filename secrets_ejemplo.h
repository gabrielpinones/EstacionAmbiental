// Plantilla de credenciales.
// Copia este archivo como secrets.h en la misma carpeta y completa los datos.
// secrets.h está en .gitignore y no se sube al repositorio; este archivo sí.
#pragma once

#define WIFI_SSID      "nombre_de_la_red"
#define WIFI_CLAVE     "clave_de_la_red"

// ThingsBoard: servidor (thingsboard.cloud, demo.thingsboard.io o la IP de un
// servidor propio), usuario = access token del dispositivo y clave vacía.
// Otro broker MQTT: su usuario y clave (los tópicos siguen el formato de ThingsBoard).
#define MQTT_SERVIDOR  "thingsboard.cloud"
#define MQTT_PUERTO    1883
#define MQTT_USUARIO   "TOKEN_DEL_DISPOSITIVO"
#define MQTT_CLAVE     ""
