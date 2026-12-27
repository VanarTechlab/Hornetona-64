// Pantalla Key Configuration con el mando de N64 (datos/mando.bin, hecho por herramientas/mando.py).
#pragma once
#include <cstdint>
namespace spe::game::mando {
void dibujo();                             // el esquema del mando, sus colores
void borra();                              // quita todos los letreros
void letrero(int boton, int tipo, int f);  // boton 0 a 9 (orden de 0x06059094), TYPE 0 a 4, funcion f (0xb4: ninguna)
void quita(int boton, int tipo, int f);
}
