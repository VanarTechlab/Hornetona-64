// Piloto automatico para comprobar el juego en un emulador: make PRUEBA=<pista 0 a 2> [DOS=1]. No va en la ROM normal.
#include <libdragon.h>
#include "app/autodrive.h"
#include "game/dos.h"
#include "sat/machine.h"
using namespace spe;
namespace spe::sat { extern void (*g_on_draw)(); }
std::uint32_t barridos();
static void (*dibuja)(); static uint32_t n, v0;
static void cuenta() {
    dibuja(); ++n; const uint32_t v = barridos(); if (v - v0 < 120) return;
    debugf("FPS %.1f esc %x campo %u\n", n * 60.0f / (v - v0), (unsigned)sat::machine().mem.r32(0x0605ad10), (unsigned)sat::machine().field); n = 0; v0 = v;
}
#ifndef PDOS
#define PDOS 0
#endif
void prueba(sat::Machine& m) {
    if (!dibuja) { debug_init_isviewer(); dibuja = sat::g_on_draw; sat::g_on_draw = cuenta; v0 = barridos(); }
    static app::AutoDrive uno{[] { app::AutoDriveTuning t; t.lane = 2; return t; }()}, dos; static uint32_t entra, ant = 99;
    const uint32_t s = m.mem.r32(0x0605ad10); const unsigned k = m.field % 120; uint16_t p = 0, q = 0; game::dos::pedido = PDOS;
    if (s != ant) { heap_stats_t h; sys_get_heap_stats(&h); debugf("@%d campo %u esc %x libre %dK\n", (int)TICKS_TO_MS(TICKS_READ()), (unsigned)m.field, (unsigned)s, h.free / 1024); ant = s; }
    if (m.field % 60 == 0) debugf("@F %u\n", (unsigned)m.field);
    if (s == 0x11) {
        uno.decide(m.mem, p);
        if (PDOS) { const uint32_t w = m.mem.r32(0x0607e944); m.mem.w32(0x0607e944, game::dos::kDos); dos.decide(m.mem, q); m.mem.w32(0x0607e944, w); }
    } else if (s == 0xd) {  // pista y coche
        if (!entra) entra = m.field; const unsigned t = m.field - entra;
        if (PRUEBA && t < 170) { if ((t >= 60 && t < 64) || (PRUEBA == 2 && t >= 90 && t < 94)) p = 0x8000; if (t >= 140 && t < 144) p = 0x0200; }
        else p = k < 4 ? 0x0800 : k >= 40 && k < 44 ? 0x0400 : k >= 80 && k < 84 ? 0x0200 : 0;
        if (PDOS) q = k >= 100 && k < 104 ? 0x0200 : k >= 60 && k < 64 ? 0x8000 : 0;
    } else if (s < 0xe || s > 0x13) p = k < 4 ? 0x0800 : k >= 40 && k < 44 ? 0x0400 : k >= 80 && k < 84 ? 0x0200 : 0;
    m.pad[0] = p; m.pad[1] = q;
}
