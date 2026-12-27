// Fase 0: corre Hornet sin pantalla en Linux, llega a una carrera, guarda el estado y las pruebas de comparacion.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "app/autodrive.h"
#include "cd/chd_disc.h"
#include "cd/iso9660.h"
#include "game/game.h"
#include "game/lib.h"
#include "sat/machine.h"
#include "sat/memory.h"
#include "sat/devices.h"
#include "sat/snapshot.h"
#include "core/crash.h"
namespace spe::core { [[noreturn]] void crash(const std::string& m) { std::printf("FATAL %s\n", m.c_str()); std::fflush(stdout); std::exit(3);} }
using namespace spe;

// --- estado y referencia (todo big-endian)
static FILE* fe; static FILE* fr; static uint64_t f0 = 2300; static bool taken; static uint32_t pass0, lastp;
static void w4(FILE* f, uint32_t x) { uint8_t b[4] = {uint8_t(x >> 24), uint8_t(x >> 16), uint8_t(x >> 8), uint8_t(x)}; fwrite(b, 1, 4, f); }
static uint32_t hash(const uint8_t* p, size_t n) { uint32_t h = 2166136261u; for (size_t i = 0; i < n; i += 4) h = (h ^ (uint32_t(p[i]) << 24 | p[i+1] << 16 | p[i+2] << 8 | p[i+3])) * 16777619u; return h; }

#include <map>
#include <set>
static std::map<std::string,int> seen; static FILE* fv; static int nshot;
static uint32_t gate = 0;

// Vuelca el circuito (poligonos por celda) y el recorrido de la camara, para calcular que se ve desde cada sitio.
static FILE* cam; static bool pis;
static void circuito(sat::Machine& m, int trk) {
    auto R32 = [&](uint32_t a) { return m.mem.r32(a); }; auto R16 = [&](uint32_t a) { return uint16_t(m.mem.r16(a)); };
    const uint32_t k = R32(0x0607ead8), b = 0x06062260 + 16 * k, flag = R16(0x06089e96) & 255; char n[64]; snprintf(n, 64, "/tmp/pista%u.bin", k); FILE* f = fopen(n, "wb"); int np = 0, nt = 0;
    const uint8_t* vr = m.mem.vdp1_vram.data();
    for (uint32_t c = 0; c < 4096; ++c) for (int l = 0; l < 2; ++l) {
        const uint32_t cn = R32(b + 8 * l), of = R32(b + 8 * l + 4), li = R32(0x06062230 + 8 * k + 4 * l), ve = R32(0x06062248 + 8 * k + 4 * l); const int num = int16_t(R16(cn + c * 2)); if (num <= 0) continue;
        const uint32_t rec = li + R32(of + c * 4);
        for (int i = 0; i < num; ++i) { const uint32_t r = rec + i * 24; const uint16_t md = R16(r + 12), w6 = R16(r + 14); float v[12], nn[3]; for (int q = 0; q < 3; ++q) nn[q] = int32_t(R32(r + 4 * q)) / 65536.f;
            for (int q = 0; q < 4; ++q) for (int a = 0; a < 3; ++a) { const uint16_t ix = R16(r + 16 + 2 * q); v[q * 3 + a] = k == 2 ? int16_t(R16(ve + ix * 6u + 2 * a)) / 32.f : int32_t(R32(ve + int16_t(ix) * 12 + 4 * a)) / 65536.f; }
            int tr = 0; const bool op = R16(0x06028174 + (md >> 4 & 1) * 2) & 0x40; if (w6 != 9 && !op) { const uint32_t tn = R16(0x060684ec + uint32_t(int32_t(int16_t(w6)) + int32_t(flag << 6)) * 2) & 0xfff, e = 0x06063f64 + tn * 8; const uint32_t sz = R16(e + 4), w = (sz >> 8 & 63) * 4, h = sz & 255, src = (R32(e) & 0xffff) * 8; for (uint32_t z = 0; z < w * h && !tr; ++z) { const uint8_t q = vr[(src + z) & 0x7ffff]; tr = !(q >> 4) || !(q & 15); } }
            int32_t hd[4] = {int32_t(c), l << 16 | i, md, tr}; fwrite(hd, 4, 4, f); fwrite(v, 4, 12, f); fwrite(nn, 4, 3, f); ++np; nt += tr; }
    }
    fclose(f); printf("circuito %u: %d poligonos, %d con transparencia\n", k, np, nt);
}
static void dump(sat::Machine& m) {
    const uint32_t s = m.mem.r32(0x0605ad10); if (!cam) { char n[64]; snprintf(n, 64, "/tmp/cam_%s.txt", getenv("TRK") ? getenv("TRK") : "0"); cam = fopen(n, "w"); }
    if (s == 0x11 && !pis) { pis = true; circuito(m, 0); }
    if (m.field % 6 == 0) { auto F = [&](uint32_t a) { return int32_t(m.mem.r32(a)) / 65536.f; }; const uint32_t o = m.mem.r32(0x0607e944); fprintf(cam, "%x %u %u %.2f %.2f %.2f %.2f %.2f %.2f %d\n", s, (unsigned)m.field, m.mem.r32(0x0607ead8), F(0x06063df8), F(0x06063dfc), F(0x06063e00), (o >> 20) == 0x60 ? F(o + 0x10) : 0, (o >> 20) == 0x60 ? F(o + 0x14) : 0, (o >> 20) == 0x60 ? F(o + 0x18) : 0, m.mem.r32(0x06063e20)); }
}
int main(int c, char** v) {
    fr = fopen((std::string(v[3]) + "/ref.bin").c_str(), "wb");
    std::string e; 
    auto dp = cd::ChdDisc::open(v[1], e); if (!dp) { printf("disc %s\n", e.c_str()); return 1; }
    auto ip = cd::Iso9660::mount(*dp, e); if (!ip) { printf("iso %s\n", e.c_str()); return 1; }
    auto& d = *dp; auto& iso = *ip;
    auto& m = sat::machine();
    m.stop_at_field = strtoull(v[2], 0, 10);
    { FILE* o = fopen((std::string(v[3]) + "/disco.bin").c_str(), "wb"); std::vector<uint8_t> sb(2048); const uint32_t ns = d.user_sector_count(); for (uint32_t i = 0; i < ns; ++i) { std::span<uint8_t, 2048> sp(sb.data(), 2048); if (!d.read_user_sector(i, sp)) { printf("sector %u\n", i); break; } fwrite(sb.data(), 1, 2048, o); } fclose(o);
      sat::Machine::CdDrive tmp; void* z = 0; (void)z; o = fopen((std::string(v[3]) + "/toc.bin").c_str(), "wb"); uint32_t fad = 150; std::vector<std::pair<uint32_t,uint32_t>> toc(100);
      for (auto& t : d.tracks()) { uint32_t st = fad + t.pregap, en = st + (t.frames - t.stored_pregap()); toc[t.number] = {st, en}; fad = en; } for (auto& t : toc) { w4(o, t.first); w4(o, t.second); } fclose(o);
      for (auto& f : iso.files()) printf("%s %u  ", f.path.c_str(), f.size); printf("\n"); }
    app::AutoDrive drive; uint32_t last = ~0u;
    m.on_field = [&](sat::Machine& mm) {
        uint32_t s = mm.mem.r32(0x0605ad10);
        if (s != last) { if (0) printf("field %llu scene %08x\n", (unsigned long long)mm.field, s); last = s; }
        uint16_t pad = 0;
        if (s == 0x11) { drive.decide(mm.mem, pad); static const uint16_t vb[4] = {0x40, 0x20, 0x10, 0x08}; const unsigned q = mm.field % 900; if (q < 6) pad |= vb[mm.field / 900 % 4]; }
        else { unsigned k = mm.field % 120; if (k < 4) pad = 0x0800; else if (k >= 40 && k < 44) pad = 0x0400; else if (k >= 80 && k < 84) pad = 0x0200; }
        { static int trk = getenv("TRK") ? atoi(getenv("TRK")) : 0; static uint64_t d0; if (trk && s == 0xd) { if (!d0) d0 = mm.field; const unsigned q = mm.field - d0; if (q < 170) { pad = 0; if ((q >= 60 && q < 64) || (trk == 2 && q >= 90 && q < 94)) pad = 0x8000; if (q >= 140 && q < 144) pad = 0x0200; } } else if (s != 0xd) d0 = 0; }
        if (getenv("NOPAD")) pad = 0;
        mm.pad[0] = pad;
        dump(mm);
        { static const char* q = getenv("SNAP"); if (q) { char l[32]; snprintf(l, 32, ",%u,", (unsigned)mm.field); if (strstr(q, l)) { snprintf(l, 32, "/tmp/snap%u.bin", (unsigned)mm.field); FILE* z = fopen(l, "wb"); fwrite(mm.mem.vdp1_vram.data(), 1, 0x80000, z); fwrite(mm.mem.vdp2_vram.data(), 1, 0x80000, z); fwrite(mm.mem.vdp2_cram.data(), 1, 0x1000, z); auto& rr = mm.mem.device_at(0x05F80000)->regs(); fwrite(rr.data(), 1, 0x120, z); fclose(z); } } }
    };
    game::bup_on_change([&]{ printf("GUARDA campo %u escena %x\n",(unsigned)m.field,m.mem.r32(0x0605ad10)); });
    if (!game::run_game(m, d, iso, e)) { printf("run %s\n", e.c_str()); return 2; }
    if (fr) fclose(fr);
    printf("fin field %llu passes %u\n", (unsigned long long)m.field, m.rate.passes);
}
