// Las voces en el RSP: se usa el microcodigo de mezcla de libdragon (rsp_mixer.S), alimentado directamente desde la
// interrupcion de sonido por la cola urgente. La CPU solo lleva envolventes, tonos y bucles.
#include <libdragon.h>
#include <algorithm>
#include <cstring>
#include "snd/scsp.h"
extern "C" { DEFINE_RSP_UCODE(rsp_mixer); }
namespace spe::snd {
namespace {
enum { F_16 = 4, F_ST = 8, F_SUB = 16, F_CLR = 128 };
std::uint32_t ovl, ronda; volatile std::uint32_t* hecha; bool limpia;
constexpr int NCORTO = 16; struct Corto { alignas(16) std::uint8_t d[1024]; std::uint32_t sa, uso; std::uint16_t lsa, lea; } corto[NCORTO];
int paso(int d, int n) { return d >= 0 ? (d + n - 1) / n : -((-d + n - 1) / n); }
void canal(int ch, std::uint32_t fl, int l0, int r0, int l1, int r1, std::uint32_t pos, std::uint32_t step, const void* p, std::uint32_t len = 0xFFFFFFFFu, std::uint32_t loop = 0) {
    if (limpia) { fl |= F_CLR; limpia = false; }
    rspq_write(ovl, 0, std::uint32_t(ch) << 19 | fl << 11 | kRonda / 2, std::uint32_t(l0) << 16 | std::uint32_t(r0), pos, step, len, loop, p ? PhysicalAddr(p) : 0,
        std::uint32_t(paso(l1 - l0, kRonda / 4) & 0xffff) << 16 | std::uint32_t(paso(r1 - r0, kRonda / 4) & 0xffff), std::uint32_t(l1) << 16 | std::uint32_t(r1));
}
}
void rsp_init() {
    ovl = rspq_overlay_register(&rsp_mixer); void* st = rspq_overlay_get_state(&rsp_mixer); std::memset(st, 0, 3 * 32 * 4); data_cache_hit_writeback_invalidate(st, 3 * 32 * 4);
    hecha = (volatile std::uint32_t*)malloc_uncached(8); hecha[0] = hecha[1] = 0;
}
void rsp_olvida() { disable_interrupts(); for (auto& c : corto) c.lea = 0; enable_interrupts(); }  // ha cambiado el banco de sonido
int rsp_atraso() { return int(ronda - hecha[0]); }
// Una ronda de 96 muestras. `mus`: musica estereo (con al menos una muestra de margen delante). `aux`: memoria para las voces que dan la vuelta.
void Scsp::render_rsp(std::int16_t* out, const std::int16_t* mus, std::uint8_t* aux, int naux) {
    noise_ = noise_ * 1664525u + 1013904223u; activas = 0; if (fx_dirty_) effects();
    std::uint8_t* const aux0 = aux; limpia = true; rspq_highpri_begin();
    if (mus) {
        const auto g = [](std::int32_t v) { return std::min(int(v * 2), 32767); };
        const std::uint32_t mu = std::uint32_t(mus) - 4, mi = mu & 7; const void* mp = (const void*)(mu - mi);  // el filtro saca la muestra siguiente a la posicion
        canal(30, 2 | F_16 | F_ST, g(cdl_), g(crl_), g(cdl_), g(crl_), mi << 12, 4 << 12, mp);
        canal(31, 2 | F_16 | F_ST | F_SUB, g(clr_), g(cdr_), g(clr_), g(cdr_), mi << 12, 4 << 12, mp);
    }
    for (int i = 0; i < 32; ++i) {
        Slot& s = slots_[i]; if (s.eg == Eg::release && s.level >= 0x3c0) { s.vl = s.vr = 0; continue; }
        if (s.dirty) prepare(i);
        const bool nueva = s.nueva; s.nueva = false;
        eg_block(s, 2 * kRonda);
        if (s.ended) { s.vl = s.vr = 0; continue; }
        std::int32_t step = s.step; int att = (s.eg == Eg::attack && s.hold ? 0 : s.level) + s.tl; if (s.lfo_n) lfo(s, i, 2 * kRonda, step, att);
        const std::uint32_t top = std::uint32_t(s.lea) << 14, loop = s.lp && s.lea > s.lsa ? top - (std::uint32_t(s.lsa) << 14) : 0, p = s.p;
        int gl = 0, gr = 0;
        if (s.level < 0x3c0 && att < 0x3c0) { const std::int32_t a = 127 - (att & 63), sh = att >> 6; gl = std::min(s.gl * a >> (6 + sh), std::int32_t(32767)); gr = std::min(s.gr * a >> (6 + sh), std::int32_t(32767)); }
        const std::uint32_t e = p + std::uint32_t(step) * kRonda;
        std::uint32_t q = e; if (e > top + 0x3fff) { if (!s.lp) { s.ended = true; q = top; } else q = loop ? top - loop + (e - top) % loop : top; } s.p = q;
        const int l0 = nueva ? gl : s.vl, r0 = nueva ? gr : s.vr; s.vl = gl; s.vr = gr;
        if (gl + gr < 24 && l0 + r0 < 24) continue;  // por debajo de lo audible
        if (loop && !s.b16 && s.lea < sizeof corto[0].d - 64) {  // muestra corta en bucle: copia ya preparada y las vueltas las da el RSP
            Corto* c = nullptr; for (auto& x : corto) if (x.sa == s.sa && x.lea == s.lea && x.lsa == s.lsa) { c = &x; break; }
            if (!c) {
                static int sig; c = &corto[sig]; sig = (sig + 1) % NCORTO;
                if (int(ronda - c->uso) > 10 || !c->lea) { c->sa = s.sa; c->lea = s.lea; c->lsa = s.lsa; std::memcpy(c->d, ram_ + s.sa, s.lea); for (int k = 0; k < 64; ++k) c->d[s.lea + k] = c->d[s.lsa + k]; data_cache_hit_writeback(c->d, s.lea + 64); } else c = nullptr;
            }
            if (c) { ++activas; c->uso = ronda; canal(i, 0, l0, r0, gl, gr, p >> 2, std::uint32_t(step) >> 2, c->d, std::uint32_t(s.lea) << 12, std::uint32_t(s.lea - s.lsa) << 12); continue; }
        }
        const std::uint8_t* b = ram_ + s.sa + (p >> 14); std::uint32_t frac = p >> 2 & 0xfff;
        if (s.b16 || (e >> 14) + 4 > s.lea) {  // llega al bucle o al final: se copia ya desplegada
            const int n = int(((p & 0x3fff) + std::uint32_t(step) * kRonda) >> 14) + 5; if (aux + n + 8 > aux0 + naux) continue;
            std::uint32_t x = p >> 14; const std::uint8_t* w = ram_ + s.sa; std::uint8_t* d = aux; int k = n; const std::uint32_t per = s.lea - s.lsa;
            while (k) {
                if (x > s.lea || (loop && x == s.lea)) { if (!loop) { std::memset(d, 0, k); break; } x = s.lsa + (x - s.lea) % per; }
                int m = std::min<int>(k, int((loop ? s.lea : s.lea + 1u) - x)); k -= m; do { *d++ = w[s.b16 ? 2 * x : x]; ++x; } while (--m);
            }
            b = aux; aux += (n + 7) & ~7;
        }
        ++activas; const std::uint32_t mis = std::uint32_t(b) & 7;
        canal(i, 0, l0, r0, gl, gr, mis << 12 | frac, std::uint32_t(step) >> 2, b - mis);
    }
    if (aux != aux0) data_cache_hit_writeback(aux0, aux - aux0);
    if (limpia) canal(0, 0, 0, 0, 0, 0, 0, 0, nullptr);
    rspq_write(ovl, 2, std::uint32_t(kRonda), PhysicalAddr(out), ++ronda, PhysicalAddr((const void*)hecha));
    rspq_highpri_end();
}
}
