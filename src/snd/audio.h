// Salida de sonido: mezcla en la interrupcion de video, musica del CD desde la ROM (music.bin, IMA ADPCM estereo).
#pragma once
#include <cstdint>
#include "sat/machine.h"
namespace audio {
void init();
void cd(const spe::sat::Machine::CdDrive& d);  // una vez por campo, desde el juego
}
