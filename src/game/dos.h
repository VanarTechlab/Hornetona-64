// Dos jugadores a pantalla partida: dos juegos de las variables "del jugador" que se cambian antes de cada paso y de cada vista.
#pragma once
#include <cstdint>
namespace spe::game::dos {
extern bool pedido;   // elegido en el menu
extern bool activo;   // carrera a dos en marcha
extern int coche2, cambio2;  // eleccion del jugador 2
struct Panel { int puesto, vuelta, vueltas, vel, tiempo, marcha, fin, total, mejor, contra, ultima; bool manual, millas; };
struct Mapa { int n; unsigned char x[400], y[400]; int cx[2], cy[2]; }; const Mapa& mapa(int lado);  /* el circuito, punto a punto, en un cuadro de lado x lado, y donde va cada jugador */ Panel panel(int p); bool gana(int p); int estado(); int cuenta(int p);  /* segundos que le quedan a quien falta por llegar, o -1 */ extern bool eligiendo, dibujada; extern int segundos;
struct Eleccion { int coche, cambio; bool listo; char acel, agarre; }; extern Eleccion elec[2];  // 0 corriendo, 1 han acabado los dos
bool mando2();                      // hay mando en el segundo puerto (si no, avisa)
bool seleccion();                   // eleccion de coche a pantalla partida; falso: sigue el juego
int coches();                       // cuantos coches corren
void prepara();       // tras cargar el circuito, antes de colocar los coches
void empieza();       // con los coches ya colocados
void salida();        // un cuadro de la cuenta atras
extern bool pausado;   // la imagen de este cuadro se queda fija con el rotulo de pausa
std::uint32_t valor(int p, std::uint32_t dir);  // una variable del jugador p
void cambia(int p);    // pone las variables del jugador p
void carrera();       // un cuadro de la carrera
inline constexpr std::uint32_t kUno = 0x06078900, kDos = 0x06078b68;
}
