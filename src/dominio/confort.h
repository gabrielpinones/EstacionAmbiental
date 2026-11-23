#pragma once

#include "../tipos.h"

// Puntaje en [0, 100]: 100 si v >= minimo; baja linealmente hasta 0 en (minimo - margen).
float puntajeMinimo(float v, float minimo, float margen);

// Puntaje en [0, 100]: 100 si v <= maximo; baja linealmente hasta 0 en (maximo + margen).
float puntajeMaximo(float v, float maximo, float margen);

// Devuelve el índice ponderado en [0, 100]; si temperatura es NAN, su aporte es 0.
int calcularIndice(const Mediciones& m, const Umbrales& u);

// Clasifica el índice sin histéresis según LIMITE_ACEPTABLE y LIMITE_CONFORTABLE.
EstadoConfort estadoDeIndice(int indice);

// Aplica HISTERESIS_ESTADO respecto a actual para evitar oscilaciones en las fronteras.
EstadoConfort estadoConHisteresis(int indice, EstadoConfort actual);

// Con cualquier alarma activa el ambiente nunca se reporta como CONFORTABLE (baja a ACEPTABLE).
EstadoConfort estadoConAlarmas(EstadoConfort estadoIndice, bool hayAlarma);
