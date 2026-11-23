#pragma once

#include <stddef.h>

// Parsea una petición RPC de ThingsBoard (JSON con "method" y "params"), despacha con la tabla
// de métodos soportados y deja en resp el JSON de respuesta.
void rpcEjecutar(const char* carga, char* resp, size_t n);
