// Pantalla Key Configuration con el mando de N64: esquema propio, letreros junto a cada boton y las lineas que los unen.
#include "game/functions.h"
#include "mando.h"
#include <cstdio>
namespace spe::game::mando {
namespace {
constexpr std::uint32_t kFig = 0xd0c, kBase = 0x1000, kLin = 0xc9d;  // figuras: las que ocupaban el dibujo y las lineas del mando de Saturn
constexpr std::uint32_t kPal = 0x25f00460;                            // colores 3 a 6 de la capa del dibujo, sin usar en esta pantalla
// Letrero (columna, fila; ocupa 10x2) y linea: columnas de la horizontal en la fila del letrero, columna de la vertical (0: no hay) y sus filas.
struct Sitio { std::uint8_t x, y, h0, h1, v, v0, v1, media; };
constexpr Sitio S[11] = {
    {1, 6, 11, 11, 0, 0, 0, 0},     // L
    {1, 14, 11, 16, 0, 0, 0, 0},    // cruceta arriba
    {1, 17, 11, 16, 0, 0, 0, 0},    // cruceta abajo
    {33, 6, 32, 32, 0, 0, 0, 0},    // R
    {33, 12, 33, 32, 0, 0, 0, 32},  // C derecha
    {33, 10, 31, 32, 0, 0, 0, 30},  // C arriba
    {33, 8, 28, 32, 27, 9, 11, 0},  // C izquierda
    {33, 16, 28, 32, 0, 0, 0, 27},  // A
    {33, 18, 25, 32, 24, 16, 17, 0},  // B
    {1, 20, 11, 18, 0, 0, 0, 0},    // Z
    {33, 14, 31, 32, 0, 0, 0, 30},  // C abajo
};
// En TYPE A las marchas van en C arriba y C abajo (main.cpp), aunque el juego las tenga en la cruceta.
int sitio(int b, int tipo, int f) { return tipo == 0 && f == 0x8a ? 5 : tipo == 0 && f == 0x8b ? 10 : b; }
std::uint32_t mapa(int tabla) { return G<uint>(G<uint>(0x06028614 + std::uint32_t(tabla)).get()).get(); }
void casilla(int x, int y, int v) { G<ushort>(mapa(0xc) + std::uint32_t(y * 64 + x) * 2) = ushort(v); }
void linea(const Sitio& s, bool pon) {
    const auto p = [&](int x, int y, int k) { casilla(x, y, pon ? int(0x8000 + kLin) + k : 0x20); };
    for (int x = s.h0; x <= s.h1; ++x) p(x, s.y, 0);
    if (s.media) p(s.media, s.y, 4);
    if (s.v) { for (int y = s.v0; y <= s.v1; ++y) p(s.v, y, 1); p(s.v, s.y, s.v0 > s.y ? 2 : 3); }
}
void quita_sitio(const Sitio& s) { linea(s, false); for (int y = 0; y < 2; ++y) for (int x = 0; x < 10; ++x) casilla(s.x + x, s.y + y, 0x20); }
}
void dibujo() {
    FILE* f = fopen("rom:/mando.bin", "rb"); if (!f) return;
    std::uint16_t n, b[44]; fread(&n, 2, 1, f);
    for (std::uint32_t i = 0; i < 4; ++i) { fread(b, 2, 16, f); for (std::uint32_t k = 0; k < 16; ++k) G<ushort>(kPal + i * 32 + k * 2) = b[k]; }
    for (std::uint32_t y = 0; y < 28; ++y) { fread(b, 2, 44, f); for (std::uint32_t x = 0; x < 44; ++x) G<ushort>(mapa(4) + (y * 64 + x) * 2) = ushort(((b[x] >> 12) + 3) << 12 | (kFig + (b[x] & 0xfff))); }
    for (std::uint32_t i = 0; i < n; ++i) {
        std::uint32_t q[8]; fread(q, 4, 8, f); const std::uint32_t d = 0x25e00000 + (kBase + kFig + i) * 32;
        for (std::uint32_t k = 0; k < 8; ++k) G<uint>(d + k * 4) = q[k];
    }
    fclose(f);
    // El boton de confirmar es A (la C de Saturn no existe aqui); el punto de cada frase lo pone el juego en su sitio de siempre.
    const char* t[2] = {"  PRESS A TO DECIDE  B TO CANCEL   ", "  PRESS A TO SELECT  B TO CANCEL   "};
    for (std::uint32_t i = 0; i < 2; ++i) for (std::uint32_t k = 0; k < 35; ++k) G<byte>((i ? 0x06059104 : 0x060590e0) + k) = byte(t[i][k]);
}
void borra() {
    // Las lineas (crema: el color 2 de los letreros). Se ponen aqui porque el juego vuelve a cargar los letreros al entrar en la pantalla.
    constexpr std::uint32_t H = 0x22222222, V = 0x00022000, HD = 0x00022222, HM = 0x00002222;
    constexpr std::uint32_t L[5][8] = {{0, 0, 0, 0, 0, 0, H, H}, {V, V, V, V, V, V, V, V}, {0, 0, 0, 0, 0, 0, HD, HD}, {V, V, V, V, V, V, HD, HD}, {0, 0, 0, 0, 0, 0, HM, HM}};
    for (std::uint32_t i = 0; i < 5; ++i) for (std::uint32_t k = 0; k < 8; ++k) G<uint>(0x25e00000 + (kLin + i) * 32 + k * 4) = L[i][k];
    for (const Sitio& s : S) quita_sitio(s);
}
void quita(int b, int tipo, int f) { quita_sitio(S[sitio(b, tipo, f)]); }
void letrero(int b, int tipo, int f) {
    const Sitio& s = S[sitio(b, tipo, f)]; linea(s, true);
    const std::uint32_t r = 0x06063750 + std::uint32_t(f) * 8;
    f_06028400(0xc, Ptr<short>(G<uint>(r)), (s.y * 64 + s.x) * 2, (f == 0xb4 ? 0x9000 : 0x8000) + int(G<uint>(r + 4).get()));
}
}
