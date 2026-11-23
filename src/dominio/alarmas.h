#pragma once

#include <stdint.h>

#include "../tipos.h"

// Este módulo es dueño del arreglo de alarmas y del estado de silencio (static en alarmas.cpp).

// Activa a si activar se mantiene durante a.confirmarMs; desactiva al cumplirse desactivar.
// Devuelve true si a.activa cambió. Expuesta para pruebas unitarias.
bool evaluarAlarma(Alarma& a, bool activar, bool desactivar, uint32_t ahora);

// Reinicia todas las alarmas y el silencio fijando tCondicion = ahora para evitar
// confirmaciones prematuras al arrancar.
void alarmasIniciar(uint32_t ahora);

// Evalúa todas las alarmas y devuelve una máscara de bits (1 << AL_x) con las que cambiaron.
// Si ruidoListo es false, AL_RUIDO no se evalúa (promedio de 10 s aún incompleto).
// Actualiza el silencio internamente: lo levanta si alguna alarma se activó en esta llamada
// o si se apagan todas las alarmas silenciadas.
uint8_t alarmasEvaluar(const Mediciones& m, const Umbrales& u, bool ruidoListo, uint32_t ahora);

bool          alarmasHayActiva();
uint8_t       alarmasMascaraActivas();
const Alarma& alarma(uint8_t i);  // precondición: i < AL_TOTAL

// Solicita silenciar o reactivar el buzzer; silenciar sin alarmas activas no tiene efecto
// y devuelve false. Devuelve el estado de silencio resultante.
bool silencioPedir(bool silenciar);

bool silencioActivo();

// True si hay al menos una alarma activa, el silencio no está activo y ahora cae en la
// ventana BUZZER_ENCENDIDO_MS dentro de cada ciclo BUZZER_PERIODO_MS.
bool buzzerDebeSonar(uint32_t ahora);
