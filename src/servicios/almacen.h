#pragma once

#include "../tipos.h"

// Encapsula el almacenamiento persistente en NVS (estado static en almacen.cpp).

void almacenIniciar();

// Lee y valida BlobUmbrales; solo modifica destino y devuelve true si el blob es íntegro y válido.
bool almacenCargarUmbrales(Umbrales& destino);

// Guarda BlobUmbrales con un solo putBytes; devuelve true solo si se escribió completo.
bool almacenGuardarUmbrales(const Umbrales& u);

// Devuelve la variable guardada o VD_TEMPERATURA si no existe o está fuera de rango.
VarDisplay almacenCargarDisplay();

bool almacenGuardarDisplay(VarDisplay v);
