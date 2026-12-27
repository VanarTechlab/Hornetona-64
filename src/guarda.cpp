// La partida (la memoria interna de la Saturn) se graba comprimida en dos sitios: la SRAM del cartucho y un archivo del
// primer Controller Pak que haya. Al arrancar se usa la copia mas nueva. Asi no importa si el cartucho pierde su SRAM al apagar.
#include "guarda.h"
#include <libdragon.h>
#include <cpakfs.h>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include "video.h"
#include "vibra.h"
#include "game/functions.h"
#include "game/lib.h"
namespace spe::game { bool bup_lee_interna(const std::uint8_t*); bool bup_escribe_interna(std::uint8_t*); }
namespace guarda {
int estado; static constexpr int N = 32768; static int espera; static std::uint32_t huella, turno;
alignas(16) static std::uint8_t copia[N], paq[N];  // fijos: guardar no depende de que quede memoria
struct Cab { std::uint32_t magia, turno, largo, suma; }; static constexpr std::uint32_t MAGIA = 0x484e3634;  // "HN64"
static const char* const ARCHIVO = "cpak1:/HN64.VT-HORNETONA 64";

static std::uint32_t suma(const std::uint8_t* p, int n) { std::uint32_t h = 2166136261u; for (int i = 0; i < n; ++i) h = (h ^ p[i]) * 16777619u; return h; }
// Repeticiones: n < 128, n + 1 octetos tal cual; n >= 128, n - 125 veces el octeto siguiente (3 a 130).
static int aprieta(const std::uint8_t* s, std::uint8_t* d, int max) {
    int i = 0, o = 0;
    while (i < N) {
        int r = 1; while (i + r < N && r < 130 && s[i + r] == s[i]) ++r;
        if (r >= 3) { if (o + 2 > max) return -1; d[o++] = std::uint8_t(125 + r); d[o++] = s[i]; i += r; continue; }
        const int c = o++; int n = 0; if (o > max) return -1;
        while (i < N && n < 128 && !(i + 2 < N && s[i] == s[i + 1] && s[i] == s[i + 2])) { if (o >= max) return -1; d[o++] = s[i++]; ++n; }
        d[c] = std::uint8_t(n - 1);
    }
    return o;
}
static bool suelta(const std::uint8_t* s, int n, std::uint8_t* d) {
    int i = 0, o = 0;
    while (i < n) { const int c = s[i++]; if (c >= 128) { const int r = c - 125; if (i >= n || o + r > N) return false; std::memset(d + o, s[i++], r); o += r; } else { const int r = c + 1; if (i + r > n || o + r > N) return false; std::memcpy(d + o, s + i, r); i += r; o += r; } }
    return o == N;
}
static bool vale(const std::uint8_t* p, Cab& c) { std::memcpy(&c, p, sizeof c); return c.magia == MAGIA && c.largo && c.largo <= N - sizeof c && suma(p + sizeof c, c.largo) == c.suma; }

static joypad_port_t puerto = JOYPAD_PORT_1;  // el Rumble Pak ocupa el sitio del Controller Pak: se busca en los cuatro mandos
static bool pak_abre() { for (int i = 0; i < 4; ++i) { puerto = joypad_port_t(i); if (joypad_get_accessory_type(puerto) == JOYPAD_ACCESSORY_TYPE_CONTROLLER_PAK && cpakfs_mount(puerto, "cpak1:/") == 0) return true; } return false; }
static bool pak_lee(std::uint8_t* p) {
    if (!pak_abre()) return false; bool ok = false;
    if (FILE* f = fopen(ARCHIVO, "rb")) { std::memset(p, 0, sizeof(Cab)); const int n = fread(p, 1, N, f); fclose(f); Cab c; ok = n > int(sizeof(Cab)) && vale(p, c); }
    cpakfs_unmount(puerto); return ok;
}
static bool pak_graba(const std::uint8_t* p, int n) {
    if (!pak_abre()) return false; bool ok = false;
    FILE* f = fopen(ARCHIVO, "wb"); if (f) { ok = int(fwrite(p, 1, n, f)) == n; ok = fclose(f) == 0 && ok; }
    if (ok) { ok = false; if (FILE* f = fopen(ARCHIVO, "rb")) { Cab c; ok = int(fread(copia, 1, n, f)) == n && vale(copia, c); fclose(f); } }  // se comprueba leyendo
    cpakfs_unmount(puerto); return ok;
}

void init() {
    sram_init(); Cab a{}, b{}; bool vieja = false;
    sram_read(paq, 0, N); bool cart = vale(paq, a);
    if (!cart) { std::memcpy(copia, paq, N); vieja = spe::game::bup_lee_interna(copia); }  // formato de las versiones anteriores
    else suelta(paq + sizeof a, a.largo, copia);
    joypad_poll(); wait_ms(100); joypad_poll();
    const bool pak = pak_lee(paq) && vale(paq, b);
    if (pak && (!cart || b.turno > a.turno)) suelta(paq + sizeof b, b.largo, copia);
    turno = std::max(cart ? a.turno : 0, pak ? b.turno : 0);
    const bool hay = (cart || pak || vieja) && spe::game::bup_lee_interna(copia);
    estado = hay ? 2 : 1; huella = cart && pak ? suma(copia, N) : 0;  // con una sola copia, la proxima vez se escriben las dos
    spe::game::bup_on_change([] { espera = 20; });
    video::aviso(!hay ? "NO SAVE DATA" : cart && pak ? "SAVE DATA: CARTRIDGE + CONTROLLER PAK" : pak ? "SAVE DATA: CONTROLLER PAK" : "SAVE DATA: CARTRIDGE", 0);
}
// Una vez por campo: escribe cuando el juego lleva un rato sin tocar la partida, y comprueba lo escrito.
void campo() {
    if (!espera || --espera) return;
    vibra::para(); if (!spe::game::bup_escribe_interna(copia)) return;
    const std::uint32_t h = suma(copia, N); if (h == huella) return;
    const int n = aprieta(copia, paq + sizeof(Cab), N - sizeof(Cab)); if (n < 0) { estado = 4; video::aviso("SAVE FAILED: TOO BIG", 1); return; }
    const Cab c{MAGIA, ++turno, std::uint32_t(n), suma(paq + sizeof(Cab), n)}; std::memcpy(paq, &c, sizeof c); const int t = (n + int(sizeof c) + 15) & ~15;
    sram_write(paq, 0, t); std::memset(copia, 0, t); sram_read(copia, 0, t); Cab d; const bool cart = vale(copia, d) && d.turno == c.turno;
    const bool pak = pak_graba(paq, n + sizeof c);
    estado = cart || pak ? 3 : 4; if (cart || pak) huella = h;
    video::aviso(cart && pak ? "SAVED: CARTRIDGE + CONTROLLER PAK" : pak ? "SAVED: CONTROLLER PAK" : cart ? "SAVED: CARTRIDGE ONLY" : "SAVE FAILED", 1);
}
}
