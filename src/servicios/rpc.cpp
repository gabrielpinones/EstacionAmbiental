#include "rpc.h"

#include <ArduinoJson.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../config.h"
#include "../dominio/umbrales.h"
#include "../tipos.h"
#include "comandos.h"
#include "json_estado.h"

// ArduinoJson 7 reemplazó StaticJsonDocument por JsonDocument.
#if ARDUINOJSON_VERSION_MAJOR >= 7
#define DOC_JSON(nombre, capacidad) JsonDocument nombre
#else
#define DOC_JSON(nombre, capacidad) StaticJsonDocument<capacidad> nombre
#endif

struct EntradaRpc {
  const char* nombre;
  void (*manejar)(JsonVariantConst params, char* resp, size_t n);
};

static bool leerCampoJson(const char* clave, float& valor, void* contexto) {
  const auto* params = static_cast<const JsonVariantConst*>(contexto);
  if (params == nullptr || !params->is<JsonObjectConst>()) return false;

  JsonVariantConst v = (*params)[clave];
  if (v.isNull()) return false;
  if (!v.is<bool>() && v.is<float>()) {
    valor = v.as<float>();
    return true;
  }
  if (v.is<const char*>()) {
    // Algunos widgets de ThingsBoard envían los números como texto.
    return parsearFloatEstricto(v.as<const char*>(), valor);
  }
  // Cualquier otro tipo no nulo (bool, array, objeto) se rechaza como no numérico.
  valor = NAN;
  return true;
}

static bool interpretarBool(JsonVariantConst v, bool porDefecto) {
  if (v.is<bool>()) return v.as<bool>();
  if (v.is<long>()) return v.as<long>() != 0;
  if (v.is<const char*>()) {
    const char* s = v.as<const char*>();
    if (s == nullptr) return porDefecto;
    if (strcmp(s, "false") == 0 || strcmp(s, "0") == 0) return false;
    if (strcmp(s, "true") == 0 || strcmp(s, "1") == 0) return true;
  }
  return porDefecto;
}

static void escribirUmbralesJson(char* resp, size_t n) {
  resp[0] = '\0';
  bool ok = jsonAgregar(resp, n, "{");
  ok = ok && jsonUmbrales(resp, n, comandosUmbrales());
  ok = ok && jsonAgregar(resp, n, "}");
  if (!ok) {
    snprintf(resp, n, "{\"error\":\"respuesta truncada\"}");
  }
}

static void rpcSetUmbrales(JsonVariantConst params, char* resp, size_t n) {
  const char* error = nullptr;
  if (!comandosCambiarUmbralesDesde(leerCampoJson, &params, &error)) {
    snprintf(resp, n, "{\"error\":\"%s\"}", (error != nullptr) ? error : "error desconocido");
    return;
  }
  escribirUmbralesJson(resp, n);
}

static void rpcGetUmbrales(JsonVariantConst, char* resp, size_t n) {
  escribirUmbralesJson(resp, n);
}

static void rpcSetSilencio(JsonVariantConst params, char* resp, size_t n) {
  JsonVariantConst fuente = params.is<JsonObjectConst>() ? params["valor"] : params;
  const bool resultante   = comandosCambiarSilencio(interpretarBool(fuente, true));
  snprintf(resp, n, "%s", jsonBool(resultante));
}

static void rpcGetSilencio(JsonVariantConst, char* resp, size_t n) {
  snprintf(resp, n, "%s", jsonBool(comandosSilencio()));
}

static void rpcSetDisplay(JsonVariantConst params, char* resp, size_t n) {
  JsonVariantConst fuente = params.is<JsonObjectConst>() ? params["var"] : params;
  int idx = -1;
  if (fuente.is<const char*>()) {
    const char* nombre = fuente.as<const char*>();
    if (nombre != nullptr) idx = comandosIndiceVariable(nombre);
  } else if (!fuente.is<bool>() && fuente.is<int>()) {
    idx = fuente.as<int>();
  }

  if (idx < 0 || idx >= static_cast<int>(VD_TOTAL)) {
    snprintf(resp, n, "{\"error\":\"variable desconocida\"}");
    return;
  }
  comandosCambiarDisplay(static_cast<VarDisplay>(idx));
  snprintf(resp, n, "\"%s\"", NOMBRE_VAR[comandosDisplay()]);
}

static void rpcGetDisplay(JsonVariantConst, char* resp, size_t n) {
  snprintf(resp, n, "\"%s\"", NOMBRE_VAR[comandosDisplay()]);
}

static const EntradaRpc METODOS_RPC[] = {
  {"setUmbrales", rpcSetUmbrales},
  {"getUmbrales", rpcGetUmbrales},
  {"setSilencio", rpcSetSilencio},
  {"getSilencio", rpcGetSilencio},
  {"setDisplay",  rpcSetDisplay},
  {"getDisplay",  rpcGetDisplay},
};

void rpcEjecutar(const char* carga, char* resp, size_t n) {
  if (resp == nullptr || n == 0) return;
  resp[0] = '\0';

  if (carga == nullptr) {
    snprintf(resp, n, "{\"error\":\"JSON invalido\"}");
    return;
  }

  DOC_JSON(doc, JSON_RPC_DOC_MAX);
  if (deserializeJson(doc, carga)) {
    snprintf(resp, n, "{\"error\":\"JSON invalido\"}");
    return;
  }

  const char*      metodo = doc["method"] | "";
  JsonVariantConst params = doc["params"];

  for (const EntradaRpc& entrada : METODOS_RPC) {
    if (strcmp(metodo, entrada.nombre) == 0) {
      entrada.manejar(params, resp, n);
      return;
    }
  }
  snprintf(resp, n, "{\"error\":\"metodo desconocido\"}");
}
