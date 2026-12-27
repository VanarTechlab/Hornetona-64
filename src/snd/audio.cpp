#include "snd/audio.h"
#include <libdragon.h>
#include <cstring>
#include <malloc.h>
#include "snd/ima.h"
extern "C" { struct callback_link { void (*callback)(); struct callback_link* next; }; extern struct callback_link* VI_callback; }  // libdragon, src/interrupt.c
namespace audio {
namespace {
constexpr int RATE = 22050, FR = 192, NB = 8, META = 5;   // buferes de 8,7 ms
constexpr int NPRE = 8;                                    // bloques de musica leidos por adelantado (183 ms)
#define AI(n) (((volatile std::uint32_t*)0xA4500000)[n])
std::int16_t* buf[NB]; int wr, rd, listos;
// --- musica
std::uint32_t base, tab[100][2]; bool sonando, repite;
std::uint32_t ini, fin, sig;         // primer bloque y final en la ROM, siguiente a pedir (bloques absolutos)
std::uint8_t* pre; std::uint64_t tk[NPRE]; int pw, pr, pn;
constexpr int NPCM = 8, TOT = NPCM * kSmp; std::int16_t* pcm; int pos, have, bloq, salta;  // pos: muestra del anillo; have: cuantas quedan decodificadas
struct Aux { alignas(16) std::uint8_t voz[2][3072]; }; Aux* aux;  // por bufer: lo lee el RSP
void pide() {
    while (sonando && pn < NPRE) {
        if (sig >= fin) { if (!repite) return; sig = ini; }
        tk[pw] = dma_read_async(pre + pw * kBlk, base + sig * kBlk, kBlk); ++sig; pw = (pw + 1) % NPRE; ++pn;
    }
}
const std::int16_t* musica(const int kN = spe::snd::kBloque) {
    if (!sonando) return nullptr;
    while (have < kN) {
        if (!pn) { pide(); if (!pn) { sonando = false; return nullptr; } }
        if (!dma_finished(tk[pr])) return nullptr;  // el juego esta cargando: se calla, no espera
        std::int16_t* o = pcm + 2 * bloq * kSmp; ima_block((const std::uint32_t*)(pre + pr * kBlk), o); data_cache_hit_writeback(o, kSmp * 4);
        if (!bloq) { std::memcpy(pcm + 2 * TOT, o, 128 * 4); data_cache_hit_writeback(pcm + 2 * TOT, 128 * 4); }  // el principio, repetido detras
        bloq = (bloq + 1) % NPCM; pr = (pr + 1) % NPRE; --pn; have += kSmp; if (salta) { pos += salta; have -= salta; salta = 0; } pide();
    }
    const std::int16_t* p = pcm + 2 * pos; pos += kN; have -= kN; if (pos >= TOT) pos -= TOT; return p;
}
void envia() {
    while (listos && !(AI(3) >> 31)) {
        AI(0) = PhysicalAddr(buf[rd]); AI(1) = FR * 4; AI(2) = 1; rd = (rd + 1) % NB; --listos;
    }
}
void ai_int() { envia(); }
void vi_int() {
    envia(); const std::uint32_t t = TICKS_READ(); auto& s = spe::sat::machine().sound;
    for (int k = 0; k < 3 && listos < META; ++k) {
        std::int16_t* o = buf[wr];
        if (!s.chip().con_eco()) {
            if (spe::snd::rsp_atraso() > 6) break;  // el RSP va con retraso. Aqui no se puede esperar: 8 rondas (220 palabras como mucho) siempre caben en la cola urgente (2048)
            Aux& a = aux[wr];
            for (int r = 0; r < FR / spe::snd::kRonda; ++r) {
                const std::int16_t* m = musica(spe::snd::kRonda);
                s.ronda(o + 2 * r * spe::snd::kRonda, m, a.voz[r], sizeof a.voz[r]);
            }
        } else
        {
            for (int i = 0; i < FR; i += spe::snd::kBloque) s.block(o + 2 * i, musica());
            data_cache_hit_writeback_invalidate(o, FR * 4);
        }
        wr = (wr + 1) % NB; ++listos; envia();
    }
}
}
void init() {
    ima_init(); pcm = (std::int16_t*)memalign(16, 16 + (TOT + 128) * 4) + 4; std::memset(pcm - 4, 0, 16 + (TOT + 128) * 4);
    base = dfs_rom_addr("music.bin"); pre = (std::uint8_t*)malloc_uncached(NPRE * kBlk);
    if (FILE* f = fopen("rom:/music.bin", "rb")) { fread(tab, 8, 100, f); fclose(f); } else base = 0;
    std::uint8_t* m = (std::uint8_t*)memalign(1024, NB * 1024);  // cada bufer en su kilobyte: ninguno acaba en un multiplo de 8 KB
    std::memset(m, 0, NB * 1024); data_cache_hit_writeback_invalidate(m, NB * 1024); aux = (Aux*)memalign(16, sizeof(Aux) * NB); std::memset(aux, 0, sizeof(Aux) * NB); spe::snd::rsp_init(); for (int i = 0; i < NB; ++i) buf[i] = (std::int16_t*)(m + i * 1024);
    const int clk = get_tv_type() == TV_PAL ? 49656530 : get_tv_type() == TV_MPAL ? 48628322 : 48681818, dac = (2 * clk / RATE + 1) / 2;
    AI(4) = dac - 1; AI(5) = 15; AI(2) = 1;
    disable_interrupts(); register_AI_handler(ai_int); set_AI_interrupt(1); 
    // El ultimo de la cola: el cambio de imagen (libdragon) tiene que atenderse antes, dentro del retrazo.
    static callback_link yo{vi_int, nullptr}; callback_link** q = &VI_callback; while (*q) q = &(*q)->next; *q = &yo; enable_interrupts();
}
// El lector de CD del juego: arranca, para y salta segun lo que pida; la musica corre con su propio reloj.
void cd(const spe::sat::Machine::CdDrive& d) {
    static std::uint32_t s0, e0, fad0; static bool on0; const bool on = d.state == 3;
    const bool nuevo = on && (!on0 || d.play_start != s0 || d.play_end != e0), salto = on && on0 && d.fad < fad0 && !d.repeat;
    fad0 = d.fad; if (!on) { if (on0) { disable_interrupts(); sonando = false; enable_interrupts(); } on0 = false; return; }
    if (!nuevo && !salto) return;
    on0 = true; s0 = d.play_start; e0 = d.play_end; if (!base) return;
    int t = 0; for (int i = 2; i < 100; ++i) if (tab[i][1] && d.fad >= d.toc[i].start && d.fad < d.toc[i].end) t = i;
    disable_interrupts(); sonando = false; pos = have = bloq = 0; while (pn) { if (dma_finished(tk[pr])) { pr = (pr + 1) % NPRE; --pn; } }
    if (t) {
        const std::uint32_t b0 = tab[t][0] / kBlk, smp = (d.fad - d.toc[t].start) * 294, lim = tab[t][1]; auto bl = [&](std::uint32_t fad) { return fad <= d.toc[t].start ? 0u : fad >= d.toc[t].end ? lim : (fad - d.toc[t].start) * 294 / kSmp; };
        ini = b0 + bl(d.play_start); fin = b0 + bl(d.play_end); if (fin <= ini) fin = b0 + lim; sig = b0 + smp / kSmp; if (sig >= fin) sig = ini; salta = 0; repite = d.repeat != 0; sonando = true; pide();
    }
    enable_interrupts();
}
}
