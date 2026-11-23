#pragma once

#include "../tipos.h"

// Servidor HTTP local del panel web.
// Guarda punteros de solo lectura a med y hayMedicion (cuyo dueño es la app; deben permanecer
// válidos toda la ejecución), registra las rutas del panel, configura enableDelay(false) y
// exige CABECERA_PANEL en los POST como protección CSRF.
void webIniciar(const Mediciones* med, const bool* hayMedicion);

// Atiende clientes HTTP pendientes; llamar en cada iteración de loop().
void webAtender();
