#pragma once

#include "../tipos.h"

// Servicio MQTT con tarea dedicada en el núcleo MQTT_NUCLEO_TAREA y comunicación por colas.
//
// Política de colas (dueño: mqtt_servicio.cpp):
// - Hay dos colas FIFO de salida (colaNormal y colaUrgente) y una de entrada (colaRpc).
//   Todo envío usa siempre SendToBack (sin SendToFront).
// - La tarea MQTT vacía primero colaUrgente antes de tomar mensajes de colaNormal.
// - Si mqtt.publish() falla, el mensaje queda retenido en un slot local de la tarea para
//   reintentarse luego y nunca se reencola.
// - Si colaNormal está llena, únicamente loop() descarta su elemento más antiguo antes de
//   encolar el nuevo.
// - colaUrgente nunca se descarta por el frente: si está llena, se descarta el mensaje nuevo
//   y se registra el descarte por Serial.

// Crea colaNormal, colaUrgente, colaRpc y la tarea MQTT; devuelve false si alguna creación falla.
bool mqttIniciar();

// Encola telemetría JSON (en colaUrgente si urgente es true, en colaNormal si no).
// evento puede ser nullptr. Llamar solo desde loop().
void mqttPublicarTelemetria(const Mediciones& m, const char* evento, bool urgente);

// Encola los atributos de cliente vigentes en colaNormal. Llamar solo desde loop().
void mqttPublicarAtributos();

// Llamar desde loop(): despacha las RPC pendientes de colaRpc con una tabla {nombre, handler}
// y publica atributos si hubo reconexión con el broker.
void mqttAtender();

bool mqttConectado();
