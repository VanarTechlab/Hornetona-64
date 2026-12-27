// Hornetona 64: arranque, reloj del juego, mandos y presentacion de cada imagen.
#include <libdragon.h>
#include <cstdio>
#include <cstring>
#include <new>
#include "boot.h"
#include "campo.h"
#include "fastmem.h"
#include "game/dos.h"
#include "guarda.h"
#include "sat/devices.h"
#include "sat/machine.h"
#include "snd/audio.h"
#include "vibra.h"
#include "video.h"
using namespace spe;
namespace spe::sat { extern void (*g_on_draw)(); extern void (*g_on_vdp2)(std::uint32_t, std::uint32_t); }

// Un fallo sin arreglo: se explica en pantalla en vez de quedarse colgado.
namespace spe::core { [[noreturn]] void crash(const std::string& m) {
    rspq_wait(); display_close(); console_init(); console_set_render_mode(RENDER_MANUAL);
    printf("HORNETONA 64 - PARADA\n\n%s\n\nHaz una foto de esta pantalla.\n", m.c_str()); console_render(); for (;;) {}
} }
namespace spe::sat { void fatal(const std::string& m) { core::crash(m); } }

static volatile uint32_t vis;  // barridos de la tele desde el arranque
static uint32_t nextv;
static bool race;
static void vi() { ++vis; }
std::uint32_t barridos() { return vis; }

// ---- Imagen ----
#define DPC(o) (*(volatile uint32_t*)(0xA4100000 + (o)))
// Si el RDP pasa de 48 ms (60 a dos jugadores) varias imagenes seguidas, se acorta un poco la distancia; vuelve sola.
static void frena(uint32_t c) {
    static float m; static int n;
    if (!(race || (video::escena >= 0x14 && video::escena <= 0x17))) { m = 0; campo::freno = 0; return; }
    m += (c / 62500.0f - m) * 0.25f; if (++n < 4) return;
    const float tope = campo::todo ? 60 : 48;
    if (m > tope && campo::freno < 14) { campo::freno += 2; n = 0; }
    else if (m < tope - 8 && campo::freno > 0) { campo::freno -= 2; n = -16; }
}
static void draw() {
    frena(DPC(0x18) & 0xffffff); DPC(0x0C) = 0x3C0;  // lo que ha trabajado el RDP desde la imagen anterior
    const uint32_t s = sat::machine().mem.r32(0x0605ad10); race = s >= 0xf && s <= 0x13; video::escena = int(s);
    const bool partida = game::dos::activo && (s == 0x11 || (game::dos::pausado && (s == 0x12 || s == 0x13)));  // a dos, la imagen ya la ha hecho dos.cpp
    if (!game::dos::dibujada && !partida) video::frame(sat::machine().mem, race);
}

// ---- Mandos ----
// En carrera y con cambio manual, las marchas van en C arriba y C abajo (el juego las tiene en dos botones a elegir, de serie la cruceta).
// La camara que estaba en C arriba pasa a la cruceta arriba. Con cambio automatico no se toca nada.
static uint16_t marchas(uint16_t s, const joypad_buttons_t& b, int p) {
    if (video::escena < 0xf || video::escena > 0x11) return s;
    auto& M = sat::machine().mem;
    const uint32_t o = p ? game::dos::kDos : M.r32(0x0607e944); if (!o || M.r16(o + 0x9c) == 0) return s;
    const uint16_t baja = M.r16(0x0608188a), sube = M.r16(0x06081888);
    if (M.r8(0x0605d240) != 0) return s;  // solo en TYPE A: en los demas, cada marcha en el boton que dice Key Configuration
    if (int16_t(baja) <= 0 || !sube) return s;  // cuatro botones, uno por marcha: se deja como este elegido
    s &= ~0x0020; if (b.d_up) s |= 0x0020;
    s &= ~(baja | sube); if (!b.l) { if (b.c_up) s |= sube; else if (b.c_down) s |= baja; }  // L + C abajo es la vibracion
    return s;
}
static uint16_t botones(const joypad_buttons_t& b) {  // del mando de N64 al de Saturn
    uint16_t s = 0;
    if (b.d_right) s |= 0x8000; if (b.d_left) s |= 0x4000; if (b.d_down) s |= 0x2000; if (b.d_up) s |= 0x1000;
    if (b.start) s |= 0x0800; if (b.a) s |= 0x0200; if (b.b) s |= 0x0100; if (b.z) s |= 0x0400;
    if (b.c_left) s |= 0x0040; if (b.c_up) s |= 0x0020; if (b.c_right) s |= 0x0010; if (b.l) s |= 0x0008; if (b.r) s |= 0x0080;
    return s;
}
static uint16_t pad2_n64() {
    const joypad_inputs_t i = joypad_get_inputs(JOYPAD_PORT_2); uint16_t s = botones(i.btn);
    if (i.stick_x > 25) s |= 0x8000; if (i.stick_x < -25) s |= 0x4000;
    if (video::escena == 0xd) { if (i.stick_y > 40) s |= 0x1000; if (i.stick_y < -40) s |= 0x2000; }
    return marchas(s, i.btn, 1);
}
static uint16_t pad_n64() {
    joypad_poll(); const joypad_inputs_t i = joypad_get_inputs(JOYPAD_PORT_1); const joypad_buttons_t p = joypad_get_buttons_pressed(JOYPAD_PORT_1);
    uint16_t s = botones(i.btn); const int sx = i.stick_x, sy = i.stick_y;
    if (p.c_down && i.btn.l) {  // L + C abajo: vibracion
        const auto t = joypad_get_accessory_type(JOYPAD_PORT_1); if (vibra::hay()) { vibra::activa = !vibra::activa; vibra::para(); if (vibra::activa) vibra::ensaya(); }
        video::aviso(t == JOYPAD_ACCESSORY_TYPE_CONTROLLER_PAK ? "NO RUMBLE PAK: CONTROLLER PAK IN PORT 1" : t == JOYPAD_ACCESSORY_TYPE_NONE ? "NO RUMBLE PAK: NOTHING IN CONTROLLER 1" : !vibra::hay() ? "NO RUMBLE PAK: UNKNOWN PAK IN CONTROLLER 1" : vibra::activa ? "RUMBLE: ON (TESTING NOW)" : "RUMBLE: OFF", 1);
    }
    if (p.d_down && i.btn.l) { campo::filtro = !campo::filtro; video::aviso(campo::filtro ? "TEXTURE FILTER ON" : "TEXTURE FILTER OFF", 1); }  // L + cruceta abajo: suavizado
    static int vert, hori; const bool menu = video::escena >= 4 && (video::escena < 0xf || video::escena > 0x19);
    if (menu) {  // en los menus la palanca hace de cruceta: un solo eje, y hay que soltarla para volver a mover
        const int ax = abs(sx), ay = abs(sy);
        if (vert && ay < 20) vert = 0; if (hori && ax < 20) hori = 0;
        if (!vert && !hori) { if (ay > 38 && ay > ax) vert = sy > 0 ? 1 : -1; else if (ax > 38) hori = sx > 0 ? 1 : -1; }
        if (vert) s |= vert > 0 ? 0x1000 : 0x2000; if (hori) s |= hori > 0 ? 0x8000 : 0x4000;
    } else { vert = hori = 0; if (sx > 25) s |= 0x8000; if (sx < -25) s |= 0x4000; }
    return marchas(s, i.btn, 0);
}

// ---- Reloj: un campo del juego por barrido de la tele; si se retrasa, recupera como mucho tres ----
#ifdef PRUEBA
void prueba(sat::Machine& m);  // herramientas/prueba.cpp: conduce sola, para comprobar en emulador
#endif
static void field(sat::Machine& m) {
    ++nextv; while (int32_t(vis - nextv) < 0) {} if (int32_t(vis - nextv) > 2) nextv = vis - 2;
    m.pad[0] = pad_n64();
    if (game::dos::activo && (video::escena == 0x12 || video::escena == 0x13)) m.pad[0] |= pad2_n64();  // la pausa la maneja cualquiera de los dos
    m.pad[1] = game::dos::pedido && video::escena >= 0xd ? pad2_n64() : 0;
#ifdef PRUEBA
    prueba(m);
#endif
    audio::cd(m.cd); guarda::campo(); vibra::campo();
}

int main() {
    dfs_init(DFS_DEFAULT_LOCATION); joypad_init();
    if (get_memory_size() < 0x800000) { console_init(); printf("Hornetona 64 necesita el Expansion Pak\n\nHornetona 64 needs the Expansion Pak\n"); console_render(); for (;;) {} }
    auto& m = sat::machine(); sat::map_default_devices(m.mem);
    video::init(); audio::init();
    sat::g_on_draw = draw; sat::g_on_vdp2 = [](std::uint32_t a, std::uint32_t n) { if (a & 0x80000000) video::vdp1_dirty(a & 0x7ffff, n); else video::vdp2_dirty(a, n); };
    guarda::init();
    std::set_new_handler([] { core::crash("sin memoria"); });  // si algun dia falta, que lo diga en pantalla
    register_VI_handler(vi); m.on_field = field;
    const int32_t c[8] = {0, 0, 511, 255, 0, 0, 511, 255}; video::reset(c);
    nextv = vis;
    boot_game(m, "rom:/");
    core::crash("el juego ha terminado");
}
