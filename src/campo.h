// El circuito, dibujado por el RSP (Tiny3D) con bufer de profundidad: todas las celdas menos las 3x3 pegadas al coche.
#pragma once
#include <libdragon.h>
#include <cstdint>
namespace campo {
void init(surface_t* z);
void vista();                                   // el juego recorre el circuito: se guarda la camara
void lista(std::uint32_t tabla, const std::uint16_t* claves, std::uint32_t n);  // lista de ordenes terminada
struct Lista { std::uint32_t tabla, n; bool con; std::uint16_t clave[2048]; };
const Lista* busca(std::uint32_t tabla);        // la de una tabla de la VRAM, o nulo
void dibuja(const Lista* l, int cx, int cy);    // centro de la imagen en puntos
std::uint16_t zprim(std::uint16_t clave);       // profundidad del RDP para la clave de orden de un poligono del juego
void vdp1_sucio(std::uint32_t a, std::uint32_t n);
std::uint8_t* presta(int* n);                      // en los menus: la memoria de los trozos (las celdas se vuelven a preparar en carrera)
void olvida();                                  // otro circuito u otra escena
struct Cuenta { int hechas, faltan; };           // celdas preparadas en esta imagen y las que aun faltan
extern Cuenta st;
extern bool todo;      // a dos jugadores: tambien las 3x3 celdas de al lado del coche
extern bool fin;       // celebracion de la victoria
extern bool filtro;    // suavizar asfalto, pasto y rocas
extern int recorte;    // a dos jugadores: 0 a 3, cuanto se quita si no llega
extern int techo, suelo;  // primera linea que se pinta y la siguiente a la ultima
extern int ojo;        // jugador que se esta dibujando
extern int freno;      // celdas que se quitan cuando el RDP no llega
bool suave(std::uint32_t src);  // esta textura de la VRAM es de las que se suavizan
// Poligonos del suelo que se salen de la pantalla: se guardan sus cuatro esquinas de camara (16.16) y se recortan al pintar.
inline void cuartos(std::int32_t x, std::int32_t y, std::int32_t z, std::int32_t& sx, std::int32_t& sy) {  // proyeccion en cuartos de punto
    const std::int64_t q = (std::int64_t(640) << 32) / z; sx = std::int32_t(x * q >> 32); sy = std::int32_t(-std::int64_t(y) * q >> 32); }
struct Entero { std::int32_t p[4][3]; };
constexpr int NENT = 512; extern Entero enteros[NENT]; extern std::uint16_t ent_de[2048]; int entero(std::uint32_t registro);
}
