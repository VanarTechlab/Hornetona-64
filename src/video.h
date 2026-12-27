#pragma once
#include <libdragon.h>
#include "sat/machine.h"
namespace video {
void init();
void aviso(const char* t, int ya);             // texto que sale unos segundos (ya = 0: cuando se vea el titulo)
void reset(const int32_t* carried);            // lx ly sx sy ux0 uy0 ux1 uy1
void frame(spe::sat::Memory& mem, bool race);  // una imagen entera
void vista(int p, int sx, int sy, int corte);  // dos jugadores: una mitad de la pantalla
void fin_vistas();                             // ... y su marcador
void vista_coche(int p);                       // eleccion de coche a pantalla partida
void fin_coches();
void vdp1_dirty(uint32_t a, uint32_t n);       // el juego ha escrito en la memoria de video
void vdp2_dirty(uint32_t a, uint32_t n);
extern bool oculta;                            // cargando: se dibuja sin ensenarlo
extern int escena;
}
