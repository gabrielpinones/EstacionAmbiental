#pragma once

#include <stddef.h>
#include <stdint.h>

// Configura WiFi en modo STA, hostname, autoReconnect y sin sleep, e inicia la conexión.
void redIniciar();

// Llamar desde loop(): registra cambios de estado, inicia mDNS una sola vez al conectar
// y llama a WiFi.begin() únicamente si el estado es WL_DISCONNECTED, WL_CONNECT_FAILED o
// WL_NO_SSID_AVAIL y transcurrió T_REINTENTO_WIFI_MS. Nunca llama a WiFi.disconnect().
void redAtender(uint32_t ahora);

bool redConectada();
void redTextoIp(char* buf, size_t n);
int  redRssi();
