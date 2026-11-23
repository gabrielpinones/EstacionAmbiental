#pragma once

#include "../dominio/umbrales.h"
#include "../tipos.h"

// Única puerta de entrada para modificar la configuración vigente (botón, panel web y RPC).
// Dueño de los umbrales y la variable del display en RAM (static en comandos.cpp);
// el silencio se delega en dominio/alarmas.

typedef void (*AlCambiarConfig)();

// Carga umbrales y display desde almacen. alCambiar (puede ser nullptr) se invoca tras
// cada cambio efectivo; la app lo conecta a mqttPublicarAtributos().
void comandosIniciar(AlCambiarConfig alCambiar);

const Umbrales& comandosUmbrales();
VarDisplay      comandosDisplay();
bool            comandosSilencio();

// Redondea, valida, persiste en NVS y solo entonces actualiza la RAM y notifica alCambiar.
// Si el valor final coincide con el vigente, devuelve true sin escribir NVS ni notificar.
// Si falla, escribe en *error (si error != nullptr) el motivo de validación o "no se pudo guardar".
bool comandosCambiarUmbrales(const Umbrales& propuestos, const char** error);

// Construye los umbrales propuestos sobre los vigentes usando CAMPOS_UMBRAL y delega en
// comandosCambiarUmbrales(). Usada por el panel web y las RPC.
bool comandosCambiarUmbralesDesde(LectorCampo leer, void* contexto, const char** error);

// Solicita el cambio de silencio, notifica si cambió y devuelve el estado resultante.
bool comandosCambiarSilencio(bool silenciar);

// Llamar desde loop() tras alarmasEvaluar(): compara silencioActivo() con el último estado
// notificado y notifica alCambiar si cambió (por ejemplo, si el silencio se levantó solo).
void comandosTrasEvaluarAlarmas();

// Cambia la variable del display y la persiste; sin efectos si ya es la vigente o es inválida.
void comandosCambiarDisplay(VarDisplay v);
void comandosSiguienteDisplay();

// Devuelve el índice en VarDisplay correspondiente a nombre, o -1 si no existe.
int comandosIndiceVariable(const char* nombre);
