#include "snd/scsp.h"
#include <algorithm>
#include <cstring>
namespace spe::snd {
namespace {
std::int32_t M[kBloque], L[kBloque], R[kBloque];  // buses: centro, izquierda, derecha (Q14, ya con el volumen general)
std::int16_t ring[4096];  // eco a 5512 Hz
std::int32_t suma_e, suma_g;   // cuanto del bus va al eco
int oct_of(std::uint16_t p) { const int v = p >> 11 & 15; return v >= 8 ? v - 16 : v; }
// Envio: nivel 1-7 (-36..0 dB) y panorama, en Q12.
void send_gain(int level, int pan, std::int32_t g, std::int32_t& l, std::int32_t& r) {
    if (!level) return;
    const std::int32_t v = g >> (7 - level); const int n = pan & 15;
    std::int32_t a = n == 15 ? 0 : v >> (n >> 1); if ((n & 1) && n != 15) a = a * 3 / 4;
    if (pan & 16) { l += v; r += a; } else { l += a; r += v; }
}
int alfo_wave(int ws, int p, int noise) { switch (ws) { case 0: return p & 0xfe; case 1: return p < 128 ? 0 : 0xfe; case 2: return (p < 128 ? 2 * p : 2 * (255 - p)) & 0xfe; default: return noise & 0xfe; } }
int plfo_wave(int ws, int p, int noise) { switch (ws) { case 0: return (p & 0xfe) - 128; case 1: return p < 128 ? 126 : -128; case 2: return p < 64 ? 2 * p : p < 192 ? 254 - 2 * p : 2 * p - 512; default: return int(std::int8_t(noise)) & ~1; } }
constexpr std::int32_t kMvol[16] = {0, 2, 3, 4, 6, 8, 12, 16, 24, 32, 48, 64, 96, 128, 192, 256};
}
void Scsp::reset() {
    std::memset(regs_, 0, sizeof regs_); std::memset(slots_, 0, sizeof slots_);
    for (auto& s : slots_) { s.eg = Eg::release; s.level = 0x3ff; s.dirty = true; }
    noise_ = 1; fx_dirty_ = mpro_dirty_ = true; kind_ = 0; std::memset(ring, 0, sizeof ring); c1_ = c2_ = wl_ = wr_ = 0; rv_tail_ = 0;
}
void Scsp::write8(std::uint32_t a, std::uint8_t v) {
    if (a >= kRegs) return;
    if (a < 0x400) {
        Slot& s = slots_[a >> 5]; const int r = a & 31;
        if (r == 0) { regs_[a] = std::uint8_t(v & ~0x10); s.dirty = true; if (v & 0x10) key_execute(); return; }
        if (regs_[a] != v) { s.dirty = true; if (r == 0x17) fx_dirty_ = true; }
    } else if ((a == 0x401 || (a >= 0x700 && a < 0xC00)) && regs_[a] != v) { fx_dirty_ = true; if (a >= 0x800) mpro_dirty_ = true; }
    regs_[a] = v;
}
void Scsp::key_execute() {
    for (int i = 0; i < 32; ++i) {
        const bool kb = regs_[i * 0x20] & 8; Slot& s = slots_[i];
        if (kb && s.eg == Eg::release) {
            prepare(i); s.p = 0; s.ended = false; s.nueva = true; s.acc = 0; s.alt = false;
            if (s.rate[0] + s.ks >= 32) { s.level = 0; s.eg = Eg::decay1; } else { s.level = 0x280; s.eg = Eg::attack; }
        } else if (!kb && s.eg != Eg::release) s.eg = Eg::release;
    }
}
void Scsp::prepare(int i) {
    Slot& s = slots_[i]; s.dirty = false;
    if (fx_dirty_) effects();
    const std::uint16_t r0 = reg(i, 0), e1 = reg(i, 8), e2 = reg(i, 10), pitch = reg(i, 16), lfo = reg(i, 18), snd = reg(i, 22), is = reg(i, 20), tl = reg(i, 12);
    s.sa = std::uint32_t(r0 & 15) << 16 | reg(i, 2); s.lsa = reg(i, 4); s.lea = reg(i, 6); s.lp = r0 >> 5 & 3; s.b16 = !(r0 & 16);
    const int oct = oct_of(pitch), krs = e2 >> 10 & 15; s.ks = krs == 15 ? 0 : std::clamp(krs + oct, 0, 15);
    s.dl = e2 >> 5 & 31; s.rate[0] = e1 & 31; s.rate[1] = e1 >> 6 & 31; s.rate[2] = e1 >> 11 & 31; s.rate[3] = e2 & 31; s.hold = e1 & 0x20; s.link = e2 & 0x4000;
    s.step = std::int32_t((std::int64_t(1024 + (pitch & 0x3ff)) << (oct + 8)) >> 3);  // Q14 por muestra de 22050 Hz
    s.tl = (tl & 0xff) * 4;
    const int f = lfo >> 10 & 31; s.lfo_n = (lfo & 0x8000) || !(lfo & 0xe7) ? 0 : std::uint16_t((((8 - (f & 3)) * 128) >> (f >> 2)) - 3);
    // Ganancia total: envio directo mas lo que el efecto deja pasar sin tocar.
    s.gl = s.gr = s.ge = 0; if (!(r0 & 0x180)) send_gain(snd >> 13, snd >> 8 & 31, mv_, s.gl, s.gr);
    const int im = is & 7, ch = is >> 3 & 15;
    if (im && ch < 4) { const int k = 7 - im; s.gl += send_[ch].l >> k; s.gr += send_[ch].r >> k; s.ge = send_[ch].e >> k; }
}
// Los programas del DSP de Daytona, reducidos a lo que se oye: pasos directos y una reverberacion a 11025 Hz.
void Scsp::effects() {
    fx_dirty_ = false; for (auto& s : slots_) s.dirty = true;
    const auto c = [&](int k) { return std::int32_t(std::int16_t(std::uint16_t(regs_[0x700 + 2 * k] << 8 | regs_[0x701 + 2 * k]))) >> 3; };
    const auto m = [&](int k) { return int(regs_[0x780 + 2 * k] << 8 | regs_[0x781 + 2 * k]); };
    mv_ = (kMvol[regs_[0x401] & 15] * volumen >> 8) * 64;  // volumen general, Q14
    const auto ef = [&](int s, std::int32_t g, std::int32_t& l, std::int32_t& r) { const int v = regs_[s * 0x20 + 0x17]; send_gain(v >> 5, v & 31, std::int32_t(std::int64_t(g) * mv_ >> 12), l, r); };
    const int antes = kind_;
    if (mpro_dirty_) {  // huella FNV-1a del programa, como en Hornet (src/snd/effects.cpp)
        mpro_dirty_ = false; std::uint64_t h = 0xcbf29ce484222325ull; for (int i = 0x800; i < 0xC00; ++i) h = (h ^ regs_[i]) * 0x100000001b3ull;
        kind_ = h == 0x26e94791cd492f34ull ? 5 : h == 0xe8aa8e4669cad02dull ? 6 : h == 0xcbe703f075a305f9ull ? 7 : h == 0x73646c58f2c36918ull || h == 0x84aef35904595a7full ? 8 : 0;
    }
    std::memset(send_, 0, sizeof send_); cdl_ = cdr_ = crl_ = clr_ = rvl_ = rvr_ = 0;
    ef(16, 4096, cdl_, crl_); ef(17, 4096, clr_, cdr_);
    std::int32_t z = 0;
    static const std::uint8_t rv[4][3] = {{26, 22, 34}, {38, 34, 46}, {34, 30, 42}, {15, 11, 23}};  // coeficientes: peines, salidas, nivel
    if (kind_ == 5 || kind_ == 7) {
        const int a = kind_ == 5 ? 43 : 57, b = kind_ == 5 ? 44 : 58;
        ef(4, c(6) * c(a) >> 12, send_[1].l, send_[1].r); ef(5, c(7) * c(b) >> 12, send_[2].l, send_[2].r);
        send_[0].e = c(11); send_[1].e = c(12);
        if (kind_ == 5) {
            ef(6, c(11) * c(47) >> 12, send_[0].l, send_[0].r); ef(6, c(12) * c(47) >> 12, send_[1].l, send_[1].r);
            for (int i = 0; i < 4; ++i) ef(7, c(13 + i) * c(59) >> 12, send_[i].l, send_[i].r);
        }
    } else if (kind_ == 6) { send_[0].e = c(31); send_[2].e = c(32); send_[3].e = c(33); send_[1].e = c(58) >> 1; }
    else if (kind_ == 8) { send_[0].e = 4096; send_[1].e = c(39) >> 1; ef(4, c(47), send_[2].l, send_[2].r); ef(5, c(54), send_[3].l, send_[3].r); }
    rv_on_ = false;
    if (kind_ >= 5) {
        const auto* q = rv[kind_ - 5]; 
        // El orden de los taps es el de Hornet (Reverb): write, pre, c1w, c1r, c2w, c2r, l1, l2, r1, r2.
        static const std::uint8_t t[4][10] = {{0, 3, 1, 4, 2, 7, 5, 8, 6, 9}, {0, 3, 1, 4, 2, 7, 5, 8, 6, 9}, {3, 6, 4, 7, 5, 10, 8, 11, 9, 12}, {0, 3, 1, 4, 2, 7, 5, 8, 6, 9}};
        const auto* u = t[kind_ - 5]; const auto d = [&](int r, int w) { return ((m(u[r]) - m(u[w])) & 0x7fff) >> 3; };
        d_[0] = d(1, 0); d_[1] = d(3, 2); d_[2] = d(5, 4); d_[3] = d(6, 2); d_[4] = d(7, 4); d_[5] = d(8, 2); d_[6] = d(9, 4);
        const int cb = q[0]; cg_[0] = c(cb); cg_[1] = c(cb + 1) + c(cb + 2); cg_[2] = c(cb + 3); cg_[3] = c(cb + 4); cg_[4] = c(cb + 5) + c(cb + 6); cg_[5] = c(cb + 7);
        // El filtro de un polo pasa de 44100 a 5512 Hz: polo^8, misma ganancia en graves.
        for (int k = 0; k < 6; k += 3) { const std::int32_t p = cg_[k + 2], p2 = p * p >> 12, p4 = (p2 * p2 >> 12) * (p2 * p2 >> 12) >> 12; if (p < 4096) cg_[k + 1] = std::int32_t(std::int64_t(cg_[k + 1]) * (4096 - p4) / (4096 - p)); cg_[k + 2] = p4; }
        for (int i = 0; i < 4; ++i) og_[i] = c(q[1] + i);
        const int wet = c(q[2]); ef(0, wet, rvl_, z); ef(1, wet, z, rvr_); rv_on_ = (rvl_ | rvr_) != 0;
        for (int i : {0, 1, 2, 3, 4, 5, 6}) if (d_[i] <= 0 || d_[i] > 1000) rv_on_ = false;
    }
    if (!rv_on_) for (auto& s : send_) s.e = 0;
    if (kind_ != antes) { std::memset(ring, 0, sizeof ring); c1_ = c2_ = wl_ = wr_ = 0; rv_tail_ = 0; }
}
// Varios pasos del chip de una vez (ver step_eg de Hornet).
void Scsp::eg_block(Slot& s, int pasos) {
    if (s.eg == Eg::decay1 && (s.level >> 5) >= s.dl) s.eg = Eg::decay2;
    const int raw = s.rate[int(s.eg)]; if (!raw) return;
    const int e = 2 * std::min(31, raw + s.ks); std::uint32_t inc = std::uint32_t(4 + (e & 3)) << (e >> 2);
    if (s.eg == Eg::attack) inc = std::min<std::uint32_t>(inc, 1u << 14);
    s.acc += inc * std::uint32_t(pasos); const std::uint32_t n = s.acc >> 15; s.acc &= 0x7fff; if (!n) return;
    if (s.eg != Eg::attack) {
        std::uint32_t l = s.level + n;
        if (s.eg == Eg::decay1 && l > std::uint32_t(s.dl) * 32) l = std::uint32_t(s.dl) * 32;
        s.level = std::uint16_t(std::min<std::uint32_t>(0x3ff, l)); return;
    }
    for (std::uint32_t k = 0; k < n && s.level; ++k) {
        int sh = e <= 50 ? 4 : e <= 54 ? 3 : e <= 58 ? 2 : 1; if ((e == 50 || e == 54 || e == 58) && s.alt) --sh; s.alt = !s.alt;
        const int l = s.level; s.level = std::uint16_t(std::max(0, l - ((l + (1 << sh)) >> sh)));
    }
    if (!s.level) s.eg = Eg::decay1;
}
// Avanza un bloque sin sonar (o, con paso 0, solo vuelve al bucle).
inline std::uint32_t Scsp::avanza(std::uint32_t p, std::int32_t step, std::uint32_t top, std::uint32_t loop, Slot& s) {
    p += std::uint32_t(step) * kBloque; if (p <= top + 0x3fff) return p;
    if (!s.lp) { s.ended = true; return top; }
    return loop ? top - loop + (p - top) % loop : top;
}
// El bucle que mas trabaja: k muestras de 8 bits interpoladas y sumadas al bus.
static inline std::uint32_t pcm8(std::int32_t* d, const std::int8_t* b, std::uint32_t p, std::uint32_t step, std::int32_t g, int k) {
    const std::int32_t* const f = d + k;
    do {
        const std::int8_t* z = b + (p >> 14); const std::int32_t s0 = z[0], s1 = z[1], x = p >> 6 & 255;
        *d += (s0 * 256 + (s1 - s0) * x) * g; ++d; p += step;
    } while (d != f);
    return p;
}
void Scsp::lfo(Slot& s, int i, int n, std::int32_t& step, int& att) {
    const std::uint16_t v = reg(i, 18); s.lfo_left -= n; while (s.lfo_left <= 0) { s.lfo_left += s.lfo_n; ++s.lfo_phase; }
    const int ps = v >> 5 & 7, as = v & 7, nz = noise_ >> 3 & 255;
    if (ps) step += (step >> 10) * (plfo_wave(v >> 8 & 3, s.lfo_phase, nz) >> (7 - ps));
    if (as) att += alfo_wave(v >> 3 & 3, s.lfo_phase, nz) >> (7 - as);
}
void Scsp::voice(Slot& s) {
    eg_block(s, 2 * kBloque);
    std::int32_t step = s.step; int att = (s.eg == Eg::attack && s.hold ? 0 : s.level) + s.tl; const int i = int(&s - slots_);
    if (s.lfo_n) lfo(s, i, 2 * kBloque, step, att);
    std::uint32_t p = s.p; const std::uint32_t top = std::uint32_t(s.lea) << 14, loop = s.lp && s.lea > s.lsa ? top - (std::uint32_t(s.lsa) << 14) : 0;
    const bool mute = s.level >= 0x3c0 || att >= 0x3c0 || !(s.gl | s.gr | s.ge);
    if (mute) {  // no se oye: solo avanza
        s.p = avanza(p, step, top, loop, s); return;
    }
    const std::int32_t a = 127 - (att & 63), sh = att >> 6;
    const std::int32_t gl = s.gl * a >> (7 + sh), gr = s.gr * a >> (7 + sh);  // Q14
    s.vl = 2 * gl; s.vr = 2 * gr; s.nueva = false;
    if (gl + gr < 12) { p = avanza(p, step, top, loop, s); s.p = p; return; }  // por debajo de lo audible
    ++activas; suma_g += gl + gr; suma_e += 2 * (s.ge * a >> (7 + sh));
    const std::int8_t* b = (const std::int8_t*)ram_ + s.sa;
    std::int32_t *d1 = M, *d2 = nullptr; std::int32_t g1 = gl, g2 = 0;
    if (gl != gr) { d1 = L; if (!gl) { d1 = R; g1 = gr; } else if (gr) { d2 = R; g2 = gr; } }
    int n = kBloque;
    while (n) {
        int k = 0;
        if (p < top && !s.b16) { k = n; if (p + std::uint32_t(step) * std::uint32_t(n) >= top) { k = int((top - p + step - 1) / std::uint32_t(step)); if (k > n) k = n; } }
        if (k) {
            n -= k; if (d2) { pcm8(d2, b, p, step, g2, k); d2 += k; }
            p = pcm8(d1, b, p, step, g1, k); d1 += k; continue;
        }
        // Borde del bucle, final de la muestra o 16 bits: de una en una.
        if (p > top + 0x3fff) { p = avanza(p, 0, top, loop, s); if (s.ended) break; continue; }
        const std::uint32_t x = p >> 14; std::uint32_t y = x + 1; if (y > s.lea) y = loop ? y - (s.lea - s.lsa) : s.lea;
        std::int32_t s0, s1;
        if (s.b16) { const std::uint32_t m = 0x7ffff - s.sa; const auto g = [&](std::uint32_t v) { v = std::min(2 * v, m & ~1u); return std::int32_t(std::int16_t(std::uint8_t(b[v]) << 8 | std::uint8_t(b[v + 1]))); }; s0 = g(x); s1 = g(y); }
        else { s0 = b[x] * 256; s1 = b[y] * 256; }
        const std::int32_t v = s0 + ((s1 - s0) * std::int32_t(p >> 6 & 255) >> 8); *d1++ += v * g1; if (d2) *d2++ += v * g2; p += step; --n;
    }
    s.p = p;
}
// Reverberacion de Titan: retardo previo y dos peines en paralelo. Va a 5512 Hz: su filtro ya corta por 1 kHz.
void Scsp::reverb() {
    std::int16_t *const A = ring, *const B = ring + 2048, *const C = ring + 3072; std::uint32_t w = w_; std::int32_t c1 = c1_, c2 = c2_, wl = wl_, wr = wr_;
    const auto cl = [](std::int32_t v) { return v > 32767 ? 32767 : v < -32768 ? -32768 : v; };
    // El envio al eco sale de los buses: proporcion media de las voces que suenan.
    static std::int32_t k = 0; const std::int32_t q = suma_g ? std::int32_t((std::int64_t(suma_e) << 8) / suma_g) : k; k += (q - k) >> 2;
    const std::int32_t in = k, a0 = cg_[0], a1 = cg_[1], a2 = cg_[2], b0 = cg_[3], b1 = cg_[4], b2 = cg_[5], o0 = og_[0], o1 = og_[1], o2 = og_[2], o3 = og_[3], vl = rvl_, vr = rvr_;
    const unsigned d0 = d_[0], d1 = d_[1], d2 = d_[2], d3 = d_[3], d4 = d_[4], d5 = d_[5], d6 = d_[6];
    for (int i = 0; i < kBloque; i += 4) {
        std::int32_t e = (M[i] >> 8) + (M[i + 1] >> 8) + (M[i + 2] >> 8) + (M[i + 3] >> 8) + ((L[i] + R[i] + L[i + 2] + R[i + 2]) >> 8);
        A[w & 2047] = std::int16_t(cl((e >> 8) * in >> 6));
        const std::int32_t pre = A[(w - d0) & 2047];
        c1 = (c1 * a2 + B[(w - d1) & 1023] * a1) >> 12; B[w & 1023] = std::int16_t(cl(c1 + (pre * a0 >> 12)));
        c2 = (c2 * b2 + C[(w - d2) & 1023] * b1) >> 12; C[w & 1023] = std::int16_t(cl(c2 + (pre * b0 >> 12)));
        const std::int32_t nl = (B[(w - d3) & 1023] * o0 + C[(w - d4) & 1023] * o2 >> 12) * vl, nr = (B[(w - d5) & 1023] * o1 + C[(w - d6) & 1023] * o3 >> 12) * vr;
        const std::int32_t il = (nl - wl) >> 2, ir = (nr - wr) >> 2;
        L[i] += wl += il; L[i + 1] += wl += il; L[i + 2] += wl += il; L[i + 3] += nl; wl = nl;
        R[i] += wr += ir; R[i + 1] += wr += ir; R[i + 2] += wr += ir; R[i + 3] += nr; wr = nr; ++w;
    }
    w_ = w; c1_ = c1; c2_ = c2; wl_ = wl; wr_ = wr; rv_tail_ -= kBloque / 4;
}
void Scsp::render(std::int16_t* out, const std::int16_t* cd) {
    noise_ = noise_ * 1664525u + 1013904223u; activas = 0;
    std::memset(M, 0, sizeof M); std::memset(L, 0, sizeof L); std::memset(R, 0, sizeof R); suma_e = suma_g = 0;
    if (fx_dirty_) effects();
    for (int i = 0; i < 32; ++i) {
        Slot& s = slots_[i]; if (s.eg == Eg::release && s.level >= 0x3c0) continue;
        if (s.dirty) prepare(i);
        if (s.ended) { eg_block(s, 2 * kBloque); continue; }
        voice(s);
    }
    if (suma_e && rv_on_ && (kind_ != 5 || eco_carrera)) rv_tail_ = 11025;
    if (rv_tail_ > 0) reverb();
    const auto cl = [](std::int32_t v) { return std::int16_t(std::uint32_t(v + 32768) > 65535u ? (v < 0 ? -32768 : 32767) : v); };
    if (cd) {
        const std::int32_t a = cdl_, d = cdr_, x = crl_, y = clr_;  // Q14
        if (!(x | y)) for (int i = 0; i < kBloque; ++i) { const std::int32_t m = M[i]; const std::int32_t l = m + L[i] + cd[2 * i] * a, r = m + R[i] + cd[2 * i + 1] * d; out[2 * i] = cl(l >> 14); out[2 * i + 1] = cl(r >> 14); }
        else for (int i = 0; i < kBloque; ++i) { const std::int32_t m = M[i], u = cd[2 * i], v = cd[2 * i + 1]; out[2 * i] = cl((m + L[i] + u * a + v * y) >> 14); out[2 * i + 1] = cl((m + R[i] + v * d + u * x) >> 14); }
    } else for (int i = 0; i < kBloque; ++i) { const std::int32_t m = M[i]; out[2 * i] = cl((m + L[i]) >> 14); out[2 * i + 1] = cl((m + R[i]) >> 14); }
}
}
