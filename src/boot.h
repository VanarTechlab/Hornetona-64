#pragma once
#include <string>
#include "sat/machine.h"
// Arranque completo del juego desde los datos del disco guardados en la ROM.
void boot_game(spe::sat::Machine& m, const char* dir);   // no vuelve
