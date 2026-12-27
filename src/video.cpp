// Dibuja en el RDP lo que en Saturn hacen el VDP1 (poligonos) y el VDP2 (cielo y marcador).
#include "rotulo.h"
#include "video.h"
#include <cstring>
#include <cmath>
#include <malloc.h>
#include "fastmem.h"
#include "campo.h"
#include "game/dos.h"
using namespace spe;
namespace video {
bool oculta;  // cargando la carrera: se dibuja sin ensenarlo y queda en pantalla la imagen anterior
static surface_t* guardado; static bool hay3d; static int nocultos;
static surface_t* lienzo() { surface_t* f = guardado; guardado = nullptr; return f ? f : display_get(); }
int escena;
static const int W = 352, H = 224;  // las 224 lineas de Saturn; el chip de video las estira a toda la pantalla
static int OY = 0;  // en carrera, demo y resultados el juego deja en negro 8 lineas arriba y 16 abajo: se baja 4 para centrarlo
static int Y0 = 0, Y1 = H;  // lineas que se pueden pintar (a dos jugadores, media pantalla)
static uint8_t* vr; static uint8_t* v2; static uint8_t* cram;
static uint8_t* sky; static bool skyd = true; constexpr int FCIELO = 52;  // franjas de 8 lineas guardadas de las 64: de la 51 en adelante el plano esta vacio, y la ultima guardada hace por todas
static struct { int lx, ly, sx, sy, u[4]; } cs;
static inline uint16_t h16(const uint8_t* p) { return *(const sat::u16a*)p; }
static inline int crd(uint16_t v) { return int(int16_t(uint16_t(v << 3))) >> 3; }
static inline uint16_t rgb(uint16_t c, int a) { return uint16_t((c & 31) << 11 | (c >> 5 & 31) << 6 | (c >> 10 & 31) << 1 | a); }
static uint16_t cr(uint32_t i) { return h16(cram + ((i & 0x7ff) * 2)); }

// Paletas: 16 huecos en TMEM; copias convertidas en RAM por cuadro (dos juegos alternos).
struct Pal { uint32_t key; int slot; };
constexpr int NPAL = 224; static uint16_t* pbuf[3]; static int pn, pf; static uint32_t pk[NPAL]; static uint32_t slotkey[16]; static int snext;
// ---- Ordenes del RDP escritas a mano ----
#define OP(c) (uint32_t(0xC0 | (c)) << 24)
static inline void o2(uint32_t a, uint32_t b) { rspq_write(RDPQ_OVL_ID, (a >> 24) & 0x3f, a & 0xffffff, b); }
static inline void o4(uint32_t a, uint32_t b, uint32_t c, uint32_t d) { rspq_write(RDPQ_OVL_ID, (a >> 24) & 0x3f, a & 0xffffff, b, c, d); }
static inline void s_load() { o2(OP(0x26), 0); }
static inline void s_pipe() { o2(OP(0x27), 0); }
static inline void s_tile() { o2(OP(0x28), 0); }
static inline void teximg(uint32_t fmt, int width, const void* p) { s_pipe(); o2(OP(0x3D) | fmt | (width - 1), PhysicalAddr(p)); }
static inline void settile(uint32_t fmt, int line, int tmem, int tile, int pal) { o2(OP(0x35) | fmt | uint32_t(line) << 9 | tmem, uint32_t(tile) << 24 | uint32_t(pal) << 20 | 1u << 19 | 1u << 9); }
static inline void loadtile(int tile, int s0, int t0, int s1, int t1) { o2(OP(0x34) | uint32_t(s0) << 14 | uint32_t(t0) << 2, uint32_t(tile) << 24 | uint32_t(s1 - 1) << 14 | uint32_t(t1 - 1) << 2); }
static inline void tilesize(int tile, int s0, int t0, int s1, int t1) { o2(OP(0x32) | uint32_t(s0) << 14 | uint32_t(t0) << 2, uint32_t(tile) << 24 | uint32_t(s1 - 1) << 14 | uint32_t(t1 - 1) << 2); }
static inline void texrect(int tile, int x0, int y0, int x1, int y1, int s, int t) {
    if (x0 < 0) { s -= x0; x0 = 0; } if (y0 < 0) { t -= y0; y0 = 0; }
    o4(OP(0x24) | uint32_t(x1) << 14 | uint32_t(y1) << 2, uint32_t(tile) << 24 | uint32_t(x0) << 14 | uint32_t(y0) << 2, uint32_t(s * 32) << 16 | uint32_t(t * 32 & 0xffff), 1024u << 16 | 1024u);
}
static inline void copyrect(int tile, int x0, int y0, int x1, int y1, int s, int t) { o4(OP(0x24) | uint32_t(x1 - 1) << 14 | uint32_t(y1 - 1) << 2, uint32_t(tile) << 24 | uint32_t(x0) << 14 | uint32_t(y0) << 2, uint32_t(s * 32) << 16 | uint32_t(t * 32), 4096u << 16 | 1024u); }
enum : uint32_t { F_CI4 = 2u << 21, F_CI8 = 2u << 21 | 1u << 19, F_RGBA16 = 2u << 19 };
static void loadtlut(const uint16_t* p, int idx, int n) { s_load(); s_tile(); teximg(F_RGBA16, n, p); settile(F_CI4, 0, 256 + idx, 7, 0); o2(OP(0x30), 7u << 24 | uint32_t(n - 1) << 14); s_load(); }
static uint32_t lt_key; static int lt_pal, lt_t0;
// Vertice i (0..2) del RSP: x, y en 13.2; s, t en texeles. Sin perspectiva (W = 1).
static inline void vtx(int i, int x, int y, int s, int t) { rspq_write(RDPQ_OVL_ID, RDPQ_CMD_TRIANGLE_DATA, i * 32, uint32_t(x) << 16 | (y & 0xffff), 0, 0, uint32_t(s) << 21 | uint32_t(t * 32 & 0xffff), 0x10000, 0x10000); }
static inline void vtxw(int i, int x, int y, int s, int t, float w) { rspq_write(RDPQ_OVL_ID, RDPQ_CMD_TRIANGLE_DATA, i * 32, uint32_t(x) << 16 | (y & 0xffff), 0, 0, uint32_t(s) << 16 | uint32_t(t & 0xffff), uint32_t(int32_t(w * 65536)), uint32_t(int32_t(65536 / w))); }  // s, t en 1/32
static inline void tri(bool tex) { rspq_write(RDPQ_OVL_ID, RDPQ_CMD_TRIANGLE, 0xC000 | (tex ? 0x0A00 : 0x0800)); }
static int palette(uint32_t key) {
    static int last; if (slotkey[last] == key) return last;
    for (int i = 0; i < 16; ++i) if (slotkey[i] == key) return last = i;
    int k = 0; while (k < pn && pk[k] != key) ++k;
    if (k == NPAL) k = 0;
    uint16_t* d = pbuf[pf] + k * 16;
    if (k == pn) {
        pk[pn++] = key; const uint32_t v = key & 0xffff;
        uint16_t* u = (uint16_t*)UncachedAddr(d);
        if (key & 0x20000) for (int i = 0; i < 16; ++i) u[i] = rgb(cr(v * 16 + i), i != 0);                 // CRAM (VDP2)
        else for (int i = 0; i < 16; ++i) { uint16_t c = h16(vr + ((v * 8 + i * 2) & 0x7ffff)); bool on = i || (key & 0x10000);
            u[i] = (c & 0x8000) ? rgb(c, on) : rgb(cr(c & 0x7ff), on && c); }
    }
    const int s = snext; snext = (snext + 1) & 15; slotkey[s] = key; lt_key = ~0u;
    loadtlut(d, s * 16, 16);
    return last = s;
}
static int mode = -1;
static int filt;  // filtro puesto en el RDP
static inline void filtra(int f) { if (f != filt) { filt = f; s_pipe(); rdpq_mode_filter(f ? FILTER_BILINEAR : FILTER_POINT); s_pipe(); } }
static void combine(uint64_t c) { s_pipe(); o2(OP(0x3C) | (uint32_t(c >> 32) & 0xffffff), uint32_t(c)); }
static inline void texmode() { if (mode != 1) { combine(RDPQ_COMBINER_TEX); mode = 1; } }
static int sci[4];
static void scissor(bool user) {
    int x0 = 0, y0 = 0, x1 = cs.sx, y1 = cs.sy;
    if (user) { if (cs.u[0] > x0) x0 = cs.u[0]; if (cs.u[1] > y0) y0 = cs.u[1]; if (cs.u[2] < x1) x1 = cs.u[2]; if (cs.u[3] < y1) y1 = cs.u[3]; }
    if (x1 >= W) x1 = W - 1; if (y1 >= 224) y1 = 223;
    if (x1 < x0 || y1 < y0) { x0 = y0 = 0; x1 = y1 = 0; }
    if (sci[0] == x0 && sci[1] == y0 && sci[2] == x1 && sci[3] == y1) return;
    sci[0] = x0; sci[1] = y0; sci[2] = x1; sci[3] = y1;
    int a = y0 + OY, b = y1 + 1 + OY; if (a < Y0) a = Y0; if (b > Y1) b = Y1; if (b <= a) { a = Y0; b = Y0 + 1; x0 = 0; x1 = 0; }
    s_pipe(); o2(OP(0x2D) | uint32_t(x0) << 14 | uint32_t(a) << 2, uint32_t(x1 + 1) << 14 | uint32_t(b) << 2);
}
struct P { int x, y; };  // en cuartos de punto
// ---- Texturas estrechadas (1/2 y 1/4 de ancho) para poligonos pequenos, hechas una vez y guardadas ----
struct NT { uint32_t key; const uint8_t* p; uint32_t src, len; bool old; };
static uint32_t ntmin = ~0u;
static NT nt[512]; static uint8_t* pool; static int pused; static const int POOL = 128 * 1024; static bool ntflush;
static bool enmenu;
static const uint8_t* narrow(uint32_t src, int w_, int h, int lv) {
    if (enmenu) return nullptr;  // en los menus la VRAM cambia sin avisar
    const uint32_t key = src | uint32_t(lv) << 30 | uint32_t(w_) << 19 | 1;  // src es multiplo de 8
    uint32_t i = (key * 2654435761u) >> 23; int tries = 0;
    while (nt[i].key && !(nt[i].key == key && nt[i].len == uint32_t(w_ / 2 * h))) { i = (i + 1) & 511; if (++tries > 64) { ntflush = true; return nullptr; } }
    if (nt[i].key && !nt[i].old) return nt[i].p;
    const int nw = w_ >> lv, sz = (nw / 2 * h + 7) & ~7; if (!nt[i].key && pused + sz > POOL) { ntflush = true; return nullptr; }
    uint8_t* d = (uint8_t*)nt[i].p; if (!nt[i].key) { d = pool + pused; pused += sz; }
    const uint8_t* q = vr + src; const int st_ = 1 << lv, half = st_ >> 1;
    for (int y = 0; y < h; ++y, q += w_ / 2) for (int x = 0; x < nw; x += 2) {
        const int a = x * st_ + half, b = a + st_; const int ta = (a & 1) ? q[a >> 1] & 15 : q[a >> 1] >> 4, tb = (b & 1) ? q[b >> 1] & 15 : q[b >> 1] >> 4; d[y * (nw / 2) + x / 2] = ta << 4 | tb; }
    data_cache_hit_writeback(d, sz); nt[i] = {key, d, src, uint32_t(w_ / 2 * h), false}; if (src < ntmin) ntmin = src; return d;
}
void vdp1_dirty(uint32_t a, uint32_t n) { campo::vdp1_sucio(a, n); if (a + n <= ntmin) return; for (auto& e : nt) if (e.key && a < e.src + e.len && e.src < a + n) e.old = true; }
static inline int ab(int v) { return v < 0 ? -v : v; }
static inline int mx(int a, int b) { return a > b ? a : b; }
// Esquinas de camara: recorte exacto contra el plano cercano, los bordes y la tira de textura (ta, tb; -1 = sin limite).
struct E { float x, y, z, s, t; };
static int recorta(const campo::Entero& e, int w, int h, int flip, int ta, int tb, const E** sal) {
    static E pol[2][14]; static const int us[4] = {0, 1, 1, 0}, vs[4] = {0, 0, 1, 1}; const int fu = flip & 1, fv = flip >> 1 & 1; int np = 4, cu = 0;
    for (int i = 0; i < 4; ++i) pol[0][i] = {e.p[i][0] * (1.0f / 65536), e.p[i][1] * (1.0f / 65536), e.p[i][2] * (1.0f / 65536), float((us[i] ^ fu) * w), float((vs[i] ^ fv) * h)};
    for (int pl = 0; pl < 7 && np; ++pl) {
        if ((pl == 5 && ta < 0) || (pl == 6 && tb < 0)) continue;
        const auto D = [&](const E& q) { switch (pl) { case 0: return q.z - 0.6f; case 1: return q.x * 160 + 420 * q.z; case 2: return 420 * q.z - q.x * 160; case 3: return 420 * q.z - q.y * 160; case 4: return q.y * 160 + 320 * q.z; case 5: return q.t - ta; default: return tb - q.t; } };
        const E* f = pol[cu]; E* o = pol[cu ^ 1]; int m = 0; float d0 = D(f[np - 1]); const E* p0 = &f[np - 1];
        for (int i = 0; i < np; ++i) { const float d1 = D(f[i]);
            if ((d0 < 0) != (d1 < 0)) { const E& A = d0 < 0 ? f[i] : *p0; const E& B = d0 < 0 ? *p0 : f[i]; const float da = d0 < 0 ? d1 : d0, db = d0 < 0 ? d0 : d1, k = da / (da - db);  // siempre desde dentro: dos vecinos dan el mismo punto
                o[m++] = {A.x + (B.x - A.x) * k, A.y + (B.y - A.y) * k, A.z + (B.z - A.z) * k, A.s + (B.s - A.s) * k, A.t + (B.t - A.t) * k}; }
            if (d1 >= 0) o[m++] = f[i]; d0 = d1; p0 = &f[i]; }
        np = m; cu ^= 1;
    }
    *sal = pol[cu]; return np;
}
// El circuito cercano solapa un poco lo que tiene al lado: sin esto queda una linea sin pintar en la junta con lo lejano.
// Cada lado se alarga por sus dos puntas (en cuartos de punto): asi una franja fina e inclinada, como un bordillo, sigue recta de una pieza a la siguiente.
static inline void hincha(P* p, int n) {
    int ax[14] = {}, ay[14] = {};
    for (int i = 0, o = n - 1; i < n; o = i++) { const int dx = p[i].x - p[o].x, dy = p[i].y - p[o].y, m = mx(ab(dx), ab(dy)); if (m < 2) continue; const float k = 64.0f / m; const int ex = int(dx * k), ey = int(dy * k); ax[i] += ex; ay[i] += ey; ax[o] -= ex; ay[o] -= ey; }
    for (int i = 0; i < n; ++i) { p[i].x += (ax[i] + 8) >> 4; p[i].y += (ay[i] + 8) >> 4; }
}
static void abanico(const E* f, int np, bool tex) {
    float zm = f[0].z; for (int i = 1; i < np; ++i) if (f[i].z < zm) zm = f[i].z; const float iz = 1 / zm;
    P p[14]; for (int i = 0; i < np; ++i) { const float k = 640 / f[i].z; p[i] = {cs.lx * 4 + int(floorf(f[i].x * k)), (cs.ly + OY) * 4 + int(floorf(-f[i].y * k))}; } hincha(p, np);
    for (int i = 0; i < np; ++i) {
        vtxw(i ? 1 + (i & 1) : 0, p[i].x, p[i].y, int(f[i].s * 32), int(f[i].t * 32), f[i].z * iz); if (i > 1) tri(tex); }
}
static void quad(uint32_t src, int w_, int h, uint32_t key, int flip, const P* p, const campo::Entero* e_ = nullptr) {
    // Un poligono de pocas lineas no necesita todas las filas: se cargan 1 de cada 2, 4 u 8 (en cuartos de punto).
    int lod = 0; const uint8_t* img = vr + src;
    if (!e_) { const int e = mx(mx(ab(p[3].x - p[0].x), ab(p[3].y - p[0].y)), mx(ab(p[2].x - p[1].x), ab(p[2].y - p[1].y)));
      int lv = 0; const uint8_t* np = nullptr;
      const int u = mx(mx(ab(p[1].x - p[0].x), ab(p[1].y - p[0].y)), mx(ab(p[2].x - p[3].x), ab(p[2].y - p[3].y)));
      while (lv < 2 && (w_ >> lv) >= 32 && !((w_ >> lv) & 15) && u * 2 <= (w_ >> lv) * 4) ++lv;
      if (lv && (np = narrow(src, w_, h, lv))) { img = np; w_ >>= lv; }
      while (lod < 3 && h >= 4 && e * 2 <= h * 4) { h >>= 1; ++lod; } }
    texmode(); const bool su = campo::filtro && (key & 0x10000) && !enmenu && campo::suave(src); filtra(su);
    const int pal = palette(key);
    const int pitch = ((w_ / 2) + 7) & ~7, rows = 2048 / pitch - (su && 2048 / pitch < h);  // suavizada y a tiras: una fila de mas, para mezclar con la siguiente
    P a = p[0], b = p[1], c = p[2], d = p[3];
    if (flip & 1) { P t = a; a = b; b = t; t = d; d = c; c = t; }
    if (flip & 2) { P t = a; a = d; d = t; t = b; b = c; c = t; }
    const uint32_t tk = src << 13 ^ uint32_t(w_) << 8 ^ h ^ uint32_t(lod) << 29 ^ uint32_t(su) << 12;
    const uint32_t ih = rows < h ? 65536u / h : 0;
    // Perspectiva a partir de la forma: con un trapecio, dos triangulos planos tuercen el dibujo por la diagonal. Las
    // areas de los cuatro triangulos dan la profundidad relativa de cada esquina.
    float q[4] = {1, 1, 1, 1}; bool per = false;
    if (!e_) { const int abx = b.x - a.x, aby = b.y - a.y, acx = c.x - a.x, acy = c.y - a.y, adx = d.x - a.x, ady = d.y - a.y;
        const int C = abx * ady - aby * adx, D = abx * acy - aby * acx, B = acx * ady - acy * adx, A = D + B - C;  // A = BCD, B = ACD, C = ABD, D = ABC
        const int s_ = A < 0 ? -1 : 1, v[4] = {A * s_, B * s_, C * s_, D * s_}; int lo = v[0], hi = v[0]; for (int i = 1; i < 4; ++i) { if (v[i] < lo) lo = v[i]; if (v[i] > hi) hi = v[i]; }
        if (lo > 400 && hi - lo > (hi >> 5) && hi < lo * 24) { per = true; const float k = 1.0f / lo; for (int i = 0; i < 4; ++i) q[i] = v[i] * k; } }
    int n = 0;
    if (!e_) { vtxw(0, a.x, a.y, 0, 0, q[0]); vtxw(1, b.x, b.y, w_ * 32, 0, q[1]); }
    // Tiras: arriba (0,1), abajo (2) y se reciclan los huecos: 0=izq arriba, 1=der arriba, 2=der abajo, luego 1=izq abajo.
    for (int t0 = 0; t0 < h; t0 += rows, ++n) {
        const bool fin = t0 + rows >= h; const int t1 = fin ? h : t0 + rows, tc = su && !fin ? t1 + 1 : t1;
        const E* pol = nullptr; int np = 0;
        if (e_) {
            np = recorta(*e_, w_, h, flip, t0 ? t0 : -1, fin ? -1 : t1, &pol);
            if (np < 3) continue;
        }
        if (lt_key != tk || lt_t0 != t0) {
            s_load(); s_tile(); teximg(F_CI8, (w_ / 2) << lod, img); settile(F_CI8, pitch / 8, 0, 7, 0); loadtile(7, 0, t0, w_ / 2, tc); s_load();
            settile(F_CI4, pitch / 8, 0, 0, pal); tilesize(0, 0, t0, w_, tc); lt_key = tk; lt_pal = pal; lt_t0 = t0;
        } else if (lt_pal != pal) { s_tile(); settile(F_CI4, pitch / 8, 0, 0, pal); tilesize(0, 0, t0, w_, tc); lt_pal = pal; }
        if (e_) {
            abanico(pol, np, true);
            continue;
        }
        P l = d, r = c; float ql = q[3], qr = q[2];
        if (!fin) {
            if (per) { const float v = float(t1) / h, wa = q[0] * (1 - v), wd = q[3] * v, wb = q[1] * (1 - v), wc = q[2] * v; ql = wa + wd; qr = wb + wc; const float il = 1 / ql, ir = 1 / qr; l = {int((a.x * wa + d.x * wd) * il), int((a.y * wa + d.y * wd) * il)}; r = {int((b.x * wb + c.x * wc) * ir), int((b.y * wb + c.y * wc) * ir)}; }
            else { const int v = t1 * ih; l = {a.x + ((d.x - a.x) * v >> 16), a.y + ((d.y - a.y) * v >> 16)}; r = {b.x + ((c.x - b.x) * v >> 16), b.y + ((c.y - b.y) * v >> 16)}; }
        }
        vtxw(2, r.x, r.y, w_ * 32, t1 * 32, qr); tri(true);
        vtxw(1, l.x, l.y, 0, t1 * 32, ql); tri(true);
        if (!fin) { vtxw(0, l.x, l.y, 0, t1 * 32, ql); vtxw(1, r.x, r.y, w_ * 32, t1 * 32, qr); }
    }
}
static void stdmode(); static surface_t zb; static bool figmenu;
static void vdp1(bool show) {
    if (show) { s_pipe(); rdpq_mode_persp(true); s_pipe(); }
    uint32_t a = 0, ret = 0; bool hr = false; const campo::Lista* L = nullptr; uint32_t l0 = 0; int lz = -1; bool conz = false, tres = false;
    for (int n = 0; n < 6000; ++n) {
        const uint8_t* c = vr + a; const uint16_t ct = h16(c); if (ct & 0x8000) break;
        if (show && !L && a >= 32 && (L = campo::busca(a - 32))) { hay3d = true;  // empieza la escena 3D: primero el circuito, con profundidad
            l0 = a; if (figmenu) goto sigue;  // en los menus la lista conserva la pista de la demo, tapada por el fondo, y su memoria esta prestada
            s_pipe(); s_tile(); s_load(); if (!Y0) rdpq_clear_z(ZBUF_MAX); campo::dibuja(L, cs.lx, cs.ly + OY);
            for (auto& k : slotkey) k = 0; stdmode(); rdpq_mode_begin(); rdpq_mode_persp(true); rdpq_mode_zbuf(true, false); rdpq_mode_zoverride(true, 0, 0); rdpq_mode_end(); s_pipe(); sci[2] = -1; lt_key = ~0u; conz = tres = true; sigue:;
        }
        if (tres && (a < l0 || (a - l0) >> 5 >= L->n)) { tres = false; }
        if (conz) {
            const uint32_t k = (a - l0) >> 5;
            if (k >= L->n || a < l0) { conz = false; s_pipe(); rdpq_mode_begin(); rdpq_mode_zbuf(false, false); rdpq_mode_zoverride(false, 0, 0); rdpq_mode_end(); s_pipe(); }
            else if (L->clave[k] > 0x8000 - 34 * 16) { conz = false; s_pipe(); rdpq_mode_begin(); rdpq_mode_zbuf(false, false); rdpq_mode_zoverride(false, 0, 0); rdpq_mode_end(); s_pipe(); }  // van de lejos a cerca: a partir de aqui nada puede quedar tapado
            else { const int z = campo::zprim(L->clave[k]); if (z != lz) { lz = z; o2(OP(0x2E), uint32_t(z) << 16); } }
        }
        if (!(ct & 0x4000)) {
            const int t = ct & 15; const bool tapada = figmenu && L && a >= l0 && (a - l0) >> 5 < L->n;
            if (t <= 7 && show && !tapada) {
                const uint16_t pm = h16(c + 4), col = h16(c + 6);
                P p[4]; for (int i = 0; i < 4; ++i) p[i] = {(crd(h16(c + 12 + i * 4)) + cs.lx) * 4, (crd(h16(c + 14 + i * 4)) + cs.ly + OY) * 4};
                bool nada = false; if (Y1 - Y0 < H && t != 0 && t != 1) {  // media pantalla: lo que cae entero fuera no se manda
                    const int k_ = h16(c + 28); const uint32_t* q_ = (const uint32_t*)(c + 12); const bool ent = L && a >= l0 && (a - l0) >> 5 < L->n && k_ && !(q_[0] | q_[1] | q_[2] | q_[3]);
                    if (!ent) { const int yy = Y0 * 4 - 8, zz = Y1 * 4 + 8; if ((p[0].y < yy && p[1].y < yy && p[2].y < yy && p[3].y < yy) || (p[0].y > zz && p[1].y > zz && p[2].y > zz && p[3].y > zz)) nada = true; }
                }
                if (!nada) scissor(pm & 0x400);
                const campo::Entero* en = nullptr; if (L && a >= l0 && (a - l0) >> 5 < L->n) {
                    const int k = h16(c + 28); const uint32_t* q = (const uint32_t*)(c + 12);
                    if (k && !(q[0] | q[1] | q[2] | q[3])) { if (k <= campo::NENT) en = &campo::enteros[k - 1]; } else if (k) for (int i = 0; i < 4; ++i) { p[i].x += k >> (14 - 4 * i) & 3; p[i].y += k >> (12 - 4 * i) & 3; }
                    if (k && !en) hincha(p, 4); }
                if (t <= 3 && !nada) {
                    const int w = (h16(c + 10) >> 8 & 63) * 8, h = h16(c + 10) & 255;
                    if (t == 0) { p[1] = {p[0].x + w * 4, p[0].y}; p[2] = {p[0].x + w * 4, p[0].y + h * 4}; p[3] = {p[0].x, p[0].y + h * 4}; }
                    else if (t == 1) {
                        const int zp = ct >> 8 & 15;
                        if (zp == 0) { p[1] = {p[2].x + 4, p[0].y}; p[2] = {p[2].x + 4, p[2].y + 4}; p[3] = {p[0].x, p[2].y}; }
                        else { int zw = (crd(h16(c + 16)) + 1) * 4, zh = (crd(h16(c + 18)) + 1) * 4, x = p[0].x, y = p[0].y; int hx = zp & 3, vy = zp >> 2;
                            if (hx == 2) x -= zw / 2; else if (hx == 3) x -= zw; if (vy == 2) y -= zh / 2; else if (vy == 3) y -= zh;
                            p[0] = {x, y}; p[1] = {x + zw, y}; p[2] = {x + zw, y + zh}; p[3] = {x, y + zh}; }
                    }
                    if (w && h && (pm >> 3 & 7) == 1) { quad(h16(c + 8) * 8, w, h, col | ((pm & 0x40) ? 0x10000 : 0) | 0x80000, ct >> 4 & 3, p, en); }
                } else if (t == 4 && col && !nada) {
                    const uint16_t k = (col & 0x8000) ? rgb(col, 1) : rgb(cr(col & 0x7ff), 1);
                    const bool mesh = pm & 0x100;  // malla de la Saturn: aqui, mitad transparente
                    if (mesh) { s_pipe(); rdpq_mode_begin(); rdpq_mode_combiner(RDPQ_COMBINER_FLAT); rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY); rdpq_mode_end(); s_pipe(); }
                    else if (mode != 0) { combine(RDPQ_COMBINER_FLAT); mode = 0; } else s_pipe();
                    o2(OP(0x3A), uint32_t(k >> 11 & 31) << 27 | uint32_t(k >> 6 & 31) << 19 | uint32_t(k >> 1 & 31) << 11 | (mesh ? 128 : 255));
                    if (en) { const E* f; const int np = recorta(*en, 0, 0, 0, -1, -1, &f); if (np > 2) abanico(f, np, false); }
                    else vtx(0, p[0].x, p[0].y, 0, 0), vtx(1, p[1].x, p[1].y, 0, 0), vtx(2, p[2].x, p[2].y, 0, 0), tri(false), vtx(1, p[3].x, p[3].y, 0, 0), tri(false);
                    if (mesh) { s_pipe(); rdpq_mode_begin(); rdpq_mode_blender(0); rdpq_mode_combiner(RDPQ_COMBINER_TEX); rdpq_mode_end(); s_pipe(); mode = 1; }
                }
            } else if (t == 8) { cs.u[0] = crd(h16(c + 12)); cs.u[1] = crd(h16(c + 14)); cs.u[2] = crd(h16(c + 20)); cs.u[3] = crd(h16(c + 22)); }
            else if (t == 9) { cs.sx = crd(h16(c + 20)); cs.sy = crd(h16(c + 22)); }
            else if (t == 10) { cs.lx = crd(h16(c + 12)); cs.ly = crd(h16(c + 14)); }
        }
        switch (ct >> 12 & 3) {
        case 0: a += 32; break;
        case 1: a = h16(c + 2) * 8; break;
        case 2: ret = a + 32; hr = true; a = h16(c + 2) * 8; break;
        case 3: a = hr ? ret : a + 32; hr = false; break;
        }
        a &= 0x7ffe0;
    }
    if (show) { filtra(0); s_pipe(); rdpq_mode_persp(false); s_pipe(); }
}
struct Layer { uint32_t map[4]; uint32_t ch; int pal, sx, sy; };
static Layer layer(const uint8_t* r, int n) {
    Layer l; const int pnc = h16(r + 0x30 + 2 * n), of = h16(r + 0x3c) >> (4 * n) & 7;
    for (int i = 0; i < 4; ++i) l.map[i] = ((h16(r + 0x40 + 4 * n + (i & 2)) >> (8 * (i & 1)) & 63) | of << 6) * 0x2000 & 0x7ffff;
    l.ch = (pnc & 0x1c) << 10; l.pal = (pnc >> 5 & 7) << 4;
    static const uint8_t ox[4] = {0x70, 0x80, 0x90, 0x94}; l.sx = h16(r + ox[n]) & 0x7ff; l.sy = h16(r + ox[n] + (n < 2 ? 4 : 2)) & 0x7ff;
    return l;
}
static uint16_t* skypal;
static int horizon() {  // el juego borra primero la zona del cielo con un poligono transparente; debajo siempre pinta el suelo
    if ((h16(vr) & 0xc00f) != 4 || h16(vr + 6) != 0) return 224;
    int y = 0; for (int i = 0; i < 4; ++i) y = mx(y, crd(h16(vr + 14 + i * 4)) + cs.ly);
    y += 2; return y > 224 ? 224 : y < 8 ? 8 : y;
}
static uint16_t backcol(const uint8_t* r) { return rgb(h16(v2 + (((h16(r + 0xac) & 7) << 17 | h16(r + 0xae) << 1) & 0x7fffe)), 1); }
static int cielo_x, cielo_y, cielo_y0; static bool cielo_fijo;
static void draw_sky(const uint8_t* r, bool opaque, int SH) {
    Layer l = layer(r, 0); const int YI = cielo_fijo ? cielo_y0 : 0; if (cielo_fijo) { l.sx = cielo_x & 0x7ff; l.sy = cielo_y & 0x7ff; }
    if (skyd) { rspq_wait();  // la imagen anterior puede estar leyendolo
        // plano de 1024x512 a 8 bits
        for (int ty = 0; ty < FCIELO; ++ty) for (int tx = 0; tx < 128; ++tx) {
            const uint16_t pn = h16(v2 + l.map[tx >> 6] + (ty * 64 + (tx & 63)) * 2);
            const uint8_t* g = v2 + ((l.ch | (pn & 0xfff)) * 32 & 0x7ffff); const uint8_t hi = (pn >> 12) << 4;
            for (int y = 0; y < 8; ++y) { uint8_t* d = sky + (ty * 8 + y) * 1024 + tx * 8; for (int x = 0; x < 4; ++x) { d[x * 2] = hi | g[y * 4 + x] >> 4; d[x * 2 + 1] = hi | (g[y * 4 + x] & 15); } }
        }
        data_cache_hit_writeback(sky, FCIELO * 8192); skyd = false;
    }
    uint16_t* p = (uint16_t*)UncachedAddr(skypal + pf * 256); const uint16_t back = opaque ? backcol(r) : 0;
    for (int i = 0; i < 256; ++i) p[i] = (i & 15) ? rgb(cr(l.pal * 16 + i), 1) : back;
    loadtlut(skypal + pf * 256, 0, 256);
    const int x0 = l.sx & 1023, y0 = l.sy & 511;
    for (int x = 0; x < W;) {
        const int sx = (x0 + x) & 1023, c = sx & ~7, off = sx & 7, ww = (W - x < 1024 - sx ? W - x : 1024 - sx) < 256 - off ? (W - x < 1024 - sx ? W - x : 1024 - sx) : 256 - off;
        const int lw = (off + ww + 7) & ~7, rows = 2048 / lw;
        s_tile(); settile(F_CI8, lw / 8, 0, 0, 0);
        for (int y = YI; y < SH;) {
            const int sy = (y0 + y) & 511;
            int hh = rows; if (hh > SH - y) hh = SH - y; if (sy >= FCIELO * 8) { if (hh > 8 - (sy & 7)) hh = 8 - (sy & 7); } else if (hh > FCIELO * 8 - sy) hh = FCIELO * 8 - sy;
            const int fy = sy < FCIELO * 8 ? sy : (FCIELO - 1) * 8 + (sy & 7);
            s_load(); s_tile(); teximg(F_CI8, 1024, sky + fy * 1024 + c); tilesize(0, 0, 0, lw, hh); loadtile(0, 0, 0, lw, hh); s_load();
            copyrect(0, x, y + OY, x + ww, y + hh + OY, off, 0); y += hh;
        }
        x += ww;
    }
}
static uint8_t chst[16384];  // 0 sin mirar, 1 vacio, 2 con dibujo
void vdp2_dirty(uint32_t a, uint32_t n) { const uint32_t e = (a + n + 31) / 32; for (uint32_t i = a / 32; i < e && i < 16384; ++i) chst[i] = 0; if (a < 0x5c000 && a + n > 0x20000) skyd = true; }
// Marcador en carrera: las figuras de 8x8 se guardan ensanchadas (8 octetos por fila) en paginas de 32, y se carga cada
// pagina una vez en lugar de una carga por figura.
struct Fig { uint16_t ci, sitio; }; static Fig fig[4096]; static uint8_t *figpx, *figcar; static int nfig, maxfig; static bool figllena; constexpr int MAXFIG = 480;
static void fig_vacia() { memset(fig, 0xff, sizeof fig); nfig = 0; figllena = false; }
static void fig_modo(bool menu) {  // en carrera, memoria propia; en los menus, la que no usa el circuito
    if (menu == figmenu && maxfig && !figllena) return; if (maxfig) rspq_wait(); figmenu = menu; fig_vacia(); memset(chst, 0, sizeof chst);
    if (menu) { int n; figpx = campo::presta(&n); figpx = (uint8_t*)((uint32_t(figpx) + 63) & ~63); maxfig = (n - 64) / 64 & ~31; if (maxfig > 3200) maxfig = 3200; } else { figpx = figcar; maxfig = MAXFIG; }
}
static bool figesp;
static int figura(uint32_t ci, bool nueva) {  // sitio, o -1 si no cabe
    bool alta = false;
    uint32_t h = (ci * 40503u >> 4) & 4095; while (fig[h].ci != 0xffff && fig[h].ci != ci) h = (h + 1) & 4095;
    if (fig[h].ci == 0xffff) { if (nfig >= maxfig) { figllena = true; return -1; } fig[h] = {uint16_t(ci), uint16_t(nfig++)}; nueva = alta = true; }
    const int s = fig[h].sitio; if (nueva) { uint8_t* d = figpx + s * 64; const uint32_t* q = (const uint32_t*)(v2 + ci * 32);
        if (!alta) { int y = 0; while (y < 8 && ((uint32_t*)d)[y * 2] == q[y]) ++y; if (y == 8) return s; if (figmenu && !figesp) { rspq_wait(); figesp = true; } }  // igual que antes: no se toca; si cambia, que acabe antes la imagen que la usa
        for (int y = 0; y < 8; ++y) { ((uint32_t*)d)[y * 2] = q[y]; ((uint32_t*)d)[y * 2 + 1] = 0; } data_cache_hit_writeback(d, 64); }
    return s;
}
// Pantalla de titulo: el rotulo del juego (capa 3) y su sombra gris (capa 2) se cambian por el propio (rotulo.h).
static bool titulo; static int sombra;  // sombra: capa que la lleva, o 0
static int es_sombra(const uint8_t* r) { for (int n = 2; n < 4; ++n) { const uint8_t* m = v2 + layer(r, n).map[0]; if ((h16(m + (14 * 64 + 1) * 2) & 0xfff) == 0xd72 && (h16(m + (4 * 64 + 1) * 2) & 0xfff) == 0xc16) return n; } return 0; }
static void pinta_rotulo(int color, int x) {
    surface_t f = surface_make_linear((void*)rotulo::kPx, FMT_CI8, rotulo::kW, rotulo::kH);
    s_pipe(); s_tile(); s_load(); rdpq_set_scissor(0, 0, W, H); rdpq_set_mode_copy(true); rdpq_mode_tlut(TLUT_RGBA16);
    rdpq_tex_upload_tlut((uint16_t*)rotulo::kColor[color], 0, rotulo::kN); rdpq_tex_blit(&f, x, 32, nullptr); s_pipe(); s_tile(); s_load(); rdpq_mode_tlut(TLUT_NONE);
}
static bool tiles_paginas(const uint8_t* r, int n) {
    const Layer l = layer(r, n); struct T { int16_t x, y, sig; uint8_t k, pal; }; static T t[1500]; int m = 0; static int16_t cab[101]; memset(cab, 0xff, sizeof cab);
    for (int y = -(l.sy & 7); y < 224; y += 8) for (int x = -(l.sx & 7); x < W; x += 8) {
        const int px = (l.sx + x) & 1023, py = (l.sy + y) & 1023; uint16_t pn = h16(v2 + l.map[(py >> 9) * 2 + (px >> 9)] + (((py & 511) >> 3) * 64 + ((px & 511) >> 3)) * 2); if ((titulo && n == 3) || (sombra && n == sombra)) { const int f = (py & 511) >> 3; if (f >= 4 && f <= 22) { if (n != sombra) continue; pn = (pn & 0xf000) | 0xc16; } }
        const uint32_t ci = (l.ch | (pn & 0xfff)) & 16383; uint8_t& c = chst[ci]; if (c == 1) continue; const bool nueva = !c;
        if (!c) { const uint32_t* q = (const uint32_t*)(v2 + ci * 32); c = (q[0] | q[1] | q[2] | q[3] | q[4] | q[5] | q[6] | q[7]) ? 2 : 1; if (c == 1) continue; }
        const int s = figura(ci, nueva); if (s < 0 || m >= 1500) return false; t[m] = {int16_t(x), int16_t(y), cab[s >> 5], uint8_t(s & 31), uint8_t(l.pal | pn >> 12)}; cab[s >> 5] = int16_t(m++);
    }
    for (int p = 0; p <= (nfig - 1) >> 5; ++p) { if (cab[p] < 0) continue; int lp = -1;
        s_load(); s_tile(); teximg(F_RGBA16, 1, figpx + p * 2048); settile(F_RGBA16, 0, 0, 7, 0); o2(OP(0x33), 7u << 24 | 1023u << 12 | 2048u); s_load();
        for (int i = cab[p]; i >= 0; i = t[i].sig) { lt_key = 0; const int pal = palette(0xA0000 | t[i].pal); if (pal != lp) { s_tile(); settile(F_CI4, 1, 0, 0, pal); tilesize(0, 0, 0, 8, 256); lp = pal; } texrect(0, t[i].x, t[i].y + OY, t[i].x + 8, t[i].y + 8 + OY, 0, t[i].k * 8); }
    }
    lt_key = ~0u; return true;
}
static void draw_tiles(const uint8_t* r, int n) {
    const Layer l = layer(r, n); int lp = -1; lt_key = ~0u;
    for (int y = -(l.sy & 7); y < 224; y += 8) for (int x = -(l.sx & 7); x < W; x += 8) {
        const int px = (l.sx + x) & 1023, py = (l.sy + y) & 1023;
        uint16_t pn = h16(v2 + l.map[(py >> 9) * 2 + (px >> 9)] + (((py & 511) >> 3) * 64 + ((px & 511) >> 3)) * 2); if ((titulo && n == 3) || (sombra && n == sombra)) { const int f = (py & 511) >> 3; if (f >= 4 && f <= 22) { if (n != sombra) continue; pn = (pn & 0xf000) | 0xc16; } }
        const uint32_t ci = (l.ch | (pn & 0xfff)) & 16383; uint8_t& cs_ = chst[ci]; if (cs_ == 1) continue;
        uint8_t* g = v2 + ci * 32;
        if (!cs_) { const uint32_t* q = (const uint32_t*)g; cs_ = (q[0] | q[1] | q[2] | q[3] | q[4] | q[5] | q[6] | q[7]) ? 2 : 1; if (cs_ == 1) continue; }
        const int pal = palette(0xA0000 | (l.pal | pn >> 12)); if (lt_key == ~0u) { lp = -1; lt_key = 0; }
        s_load(); s_tile(); teximg(F_CI8, 4, g);
        if (lp != pal) { settile(F_CI8, 1, 0, 7, 0); settile(F_CI4, 1, 0, 0, pal); tilesize(0, 0, 0, 8, 8); lp = pal; }
        loadtile(7, 0, 0, 4, 8); s_load();
        texrect(0, x, y + OY, x + 8, y + 8 + OY, 0, 0);
    }
}
extern "C" void __rsp_crash_libera() { free(sky); free(pool); }  // la pantalla de error necesita 600 KB
void init() {
    resolution_t rs = {}; rs.width = W; rs.height = H; rs.interlaced = INTERLACE_OFF; display_init(rs, DEPTH_16_BPP, 3, GAMMA_NONE, FILTERS_RESAMPLE);
    rdpq_init();
    auto& m = sat::machine().mem; vr = m.vdp1_vram.p; v2 = m.vdp2_vram.p; cram = m.vdp2_cram.p;
    pool = (uint8_t*)memalign(64, POOL); figcar = (uint8_t*)memalign(64, MAXFIG * 64);
    sky = (uint8_t*)memalign(64, FCIELO * 8192); skypal = (uint16_t*)memalign(64, 3 * 512);
    for (auto& p : pbuf) p = (uint16_t*)memalign(64, NPAL * 32);
    data_cache_hit_writeback_invalidate(skypal, 3 * 512); for (auto* p : pbuf) data_cache_hit_writeback_invalidate(p, NPAL * 32);
    {   // el bufer de profundidad, en otro banco de 1 MB que las imagenes: asi el RDP no cierra y abre pagina en cada punto
        uint32_t usados = 0; for (int i = 0; i < 3; ++i) { surface_t* f = display_get(); const uint32_t a = PhysicalAddr(f->buffer); usados |= 1u << (a >> 20) | 1u << ((a + W * H * 2 - 1) >> 20); display_show(f); }
        void* p = nullptr; void* fuera[24]; int nf = 0; const uint32_t sz = W * H * 2;
        for (; nf < 24; ++nf) { void* q = memalign(64, 64 * 1024); if (!q) break; fuera[nf] = q; const uint32_t e = PhysicalAddr(q) + 65536; void* z = memalign(64, sz); if (!z) { ++nf; break; } const uint32_t a = PhysicalAddr(z); if (!(usados >> (a >> 20) & 1) && !(usados >> ((a + sz - 1) >> 20) & 1)) { p = z; ++nf; break; } free(z); (void)e; }
        for (int i = 0; i < nf; ++i) free(fuera[i]);
        if (!p) p = memalign(64, sz); zb = surface_make_linear(p, FMT_RGBA16, W, H); data_cache_hit_writeback_invalidate(p, sz);
    } campo::init(&zb);
    rdpq_text_register_font(1, rdpq_font_load_builtin(FONT_BUILTIN_DEBUG_MONO));
    const color_t c[4] = {RGBA32(255, 255, 255, 255), RGBA32(255, 216, 32, 255), RGBA32(64, 255, 64, 255), RGBA32(255, 64, 40, 255)};
    for (int f = 2; f < 4; ++f) { rdpq_font_t* q = rdpq_font_load(f == 2 ? "rom:/huda.font64" : "rom:/hudb.font64"); for (int i = 0; i < 4; ++i) { rdpq_fontstyle_t e = {}; e.color = c[i]; e.outline_color = RGBA32(0, 0, 0, 255); rdpq_font_style(q, i, &e); } rdpq_text_register_font(f, q); }
}
static const char* avisa; static bool avisa_ya; static uint32_t avisa_t; static uint32_t vis_n() { return sat::machine().field; }
void aviso(const char* t, int ya) { avisa = t; avisa_ya = ya; avisa_t = 0u - 1; }
void reset(const int32_t* c) { cs = {int(c[0]), int(c[1]), int(c[2]), int(c[3]), {int(c[4]), int(c[5]), int(c[6]), int(c[7])}}; memset(chst, 0, sizeof chst); skyd = ntflush = true; }
static void stdmode() {
    s_pipe(); filt = 0;
    rdpq_set_mode_standard(); rdpq_mode_tlut(TLUT_RGBA16); rdpq_mode_alphacompare(1); rdpq_mode_combiner(RDPQ_COMBINER_TEX); mode = 1; s_pipe();
}
static void fullclip() { s_pipe(); o2(OP(0x2D) | uint32_t(OY) << 2, uint32_t(W) << 14 | uint32_t(H) << 2); sci[2] = -1; }
// ---- Dos jugadores ----
static const uint8_t* regs() { static const uint8_t* r = sat::machine().mem.device_at(0x05F80000)->regs().data(); return r; }
static void empieza_cuadro() { pf = (pf + 1) % 3; pn = 0; for (auto& k : slotkey) k = 0; snext = 0; lt_key = ~0u; mode = -1; sci[2] = -1; }
void vista(int p, int sx, int sy, int CORTE) {  // CORTE: primera linea de la imagen del juego que se ve
    if (!p) {
        surface_t* fb = lienzo(); escena = 0x11; titulo = enmenu = false; sombra = 0; campo::fin = false; figesp = false; fig_modo(false);
        if (ntflush) { if (pused) rspq_wait(); memset(nt, 0, sizeof nt); pused = 0; ntmin = ~0u; ntflush = false; }
        empieza_cuadro(); data_cache_writeback_invalidate_all(); rdpq_attach(fb, &zb);
    } else data_cache_writeback_invalidate_all();
    const uint8_t* r = regs();
    Y0 = p ? 113 : 0; Y1 = p ? H : 111; OY = Y0 - CORTE; campo::techo = Y0; campo::suelo = Y1; campo::ojo = p;
    int hz = horizon(); if (hz > CORTE + Y1 - Y0) hz = CORTE + Y1 - Y0;
    s_pipe(); rdpq_set_scissor(0, Y0, W, Y1); if (hz < CORTE + Y1 - Y0) { rdpq_set_mode_fill(RGBA32(116, 116, 116, 255)); rdpq_fill_rectangle(0, hz + OY > Y0 ? hz + OY : Y0, W, Y1); }
    if (hz > CORTE)
    { cielo_x = sx; cielo_y = sy; cielo_y0 = CORTE; cielo_fijo = true; rdpq_set_mode_copy(false); rdpq_mode_tlut(TLUT_RGBA16); s_pipe(); draw_sky(r, true, hz); s_pipe(); s_tile(); s_load(); cielo_fijo = false; for (auto& k : slotkey) k = 0; lt_key = ~0u; }
    sci[2] = -1; stdmode(); vdp1(true); s_pipe(); s_tile(); s_load(); lt_key = ~0u;
}
// Letras del marcador a dos jugadores (gen_fuente): 2 pequena, 3 grande. Estilos: 0 blanco, 1 amarillo, 2 verde, 3 rojo.
static void rotula(int f, int st, int x, int y, int an, rdpq_align_t al, const char* t) { rdpq_textparms_t p = {}; p.style_id = st; p.width = an; p.align = al; rdpq_text_print(&p, f, x, y, t); }
static const char* hora(int c) { static char b[4][16]; static int n; char* s = b[n = (n + 1) & 3]; snprintf(s, 16, "%d'%02d\"%02d", c / 6000, c / 100 % 60, c % 100); return s; }
static const char* ord(int n) { static const char* o[] = {"ST", "ND", "RD", "TH"}; return o[n > 3 || n < 1 ? 3 : n - 1]; }
// La ficha de un jugador (1 roja, 2 azul): la misma en el mapa y junto a su velocidad.
static void ficha(int p, int x, int y) {
    rdpq_set_mode_fill(RGBA32(255, 255, 255, 255)); rdpq_fill_rectangle(x - 1, y - 1, x + 10, y + 11); rdpq_set_fill_color(p ? RGBA32(0, 60, 220, 255) : RGBA32(210, 0, 0, 255)); rdpq_fill_rectangle(x, y, x + 9, y + 10);
    rotula(2, 0, x, y + 9, 9, ALIGN_CENTER, p ? "2" : "1");
}
void fin_vistas() {
    using namespace spe::game; Y0 = 0; Y1 = H; campo::techo = 0; campo::suelo = H; rdpq_set_scissor(0, 0, W, H);
    rdpq_set_mode_fill(RGBA32(0, 0, 0, 255)); rdpq_fill_rectangle(0, 111, W, 113); char b[40]; static int k; ++k; const bool fin = dos::estado();
    for (int p = 0; p < 2; ++p) {
        const auto q = dos::panel(p); const int y = p ? 113 : 6;
        snprintf(b, sizeof b, "LAP %d/%d", q.vuelta, q.vueltas); rotula(2, 0, 22, y + 14, 0, ALIGN_LEFT, b);
        snprintf(b, sizeof b, "%d%s", q.puesto, ord(q.puesto)); rotula(3, 2, 230, y + 22, 100, ALIGN_RIGHT, b);
        if (q.ultima && !q.fin && (k & 4)) rotula(2, 1, 22, y + 28, 0, ALIGN_LEFT, hora(q.ultima));
        if (!q.fin) {
            if (q.tiempo >= 0) { snprintf(b, sizeof b, "%d", q.tiempo); rotula(3, q.tiempo < 10 && (k & 4) ? 3 : 1, 126, y + 22, 100, ALIGN_CENTER, b); }
            const int z = p ? 213 : 102; ficha(p, 22, z - 10); snprintf(b, sizeof b, "%d", q.vel); rotula(3, 0, 26, z, 60, ALIGN_RIGHT, b); rotula(2, 0, 90, z, 0, ALIGN_LEFT, q.millas ? "mph" : "km/h");
            if (q.manual) { rotula(2, 2, 22, z - 19, 0, ALIGN_LEFT, "GEAR"); snprintf(b, sizeof b, "%d", q.marcha); rotula(3, 1, 62, z - 19, 0, ALIGN_LEFT, b); }
            if (const int c = dos::cuenta(p); c >= 0) { snprintf(b, sizeof b, "HURRY UP! %d", c); rotula(3, (k & 4) ? 3 : 1, 76, y + 56, 200, ALIGN_CENTER, b); }
            else if (q.contra && (k & 4)) rotula(3, 3, 76, y + 56, 200, ALIGN_CENTER, "WRONG WAY");
        } else {
            rotula(3, q.fin == 2 ? 3 : 1, 76, y + 50, 200, ALIGN_CENTER, q.fin == 2 ? "TIME OUT" : dos::gana(p) ? "WINNER!" : q.fin == 3 ? "YOU LOSE" : "FINISH");
            if (q.fin == 1) rotula(2, 0, 76, y + 68, 200, ALIGN_CENTER, hora(q.total));
            if (fin && (k & 8)) rotula(2, 1, 26, y + 88, 300, ALIGN_CENTER, "A: RACE AGAIN    B: MENU");
        }
    }
    if (const auto& m = dos::mapa(46); m.n && !fin) {  // un mapa para los dos, a la derecha y pegado a la raya del medio
        const int mx_ = 284, my_ = 62; rdpq_set_mode_fill(RGBA32(0, 0, 0, 255)); for (int i = 0; i < m.n; i += 2) rdpq_fill_rectangle(mx_ + m.x[i] - 1, my_ + m.y[i] - 1, mx_ + m.x[i] + 3, my_ + m.y[i] + 3);
        rdpq_set_fill_color(RGBA32(255, 255, 255, 255)); for (int i = 0; i < m.n; ++i) rdpq_fill_rectangle(mx_ + m.x[i], my_ + m.y[i], mx_ + m.x[i] + 2, my_ + m.y[i] + 2);
        for (int p = 1; p >= 0; --p) ficha(p, mx_ + m.cx[p] - 4, my_ + m.cy[p] - 4);
    }
    if (dos::pausado) { rdpq_set_mode_fill(RGBA32(0, 0, 32, 255)); rdpq_fill_rectangle(56, 74, 296, 150); rotula(3, 1, 56, 100, 240, ALIGN_CENTER, "PAUSE"); rotula(2, 0, 56, 122, 240, ALIGN_CENTER, "C LEFT + UP + RIGHT: RESTART"); rotula(2, 0, 56, 141, 240, ALIGN_CENTER, "B: MAIN MENU"); }
    rdpq_detach_show();
}
// ---- Eleccion de coche a pantalla partida ----
void vista_coche(int p) {
    if (!p) { surface_t* fb = lienzo(); enmenu = true; titulo = false; sombra = 0; empieza_cuadro(); rdpq_attach(fb, &zb); }
    data_cache_writeback_invalidate_all(); Y0 = p ? 113 : 0; Y1 = p ? H : 111; OY = Y0 + 58 - cs.ly;
    rdpq_set_scissor(0, Y0, W, Y1); rdpq_set_mode_fill(p ? RGBA32(16, 84, 72, 255) : RGBA32(24, 40, 112, 255)); rdpq_fill_rectangle(0, Y0, W, Y1);
    rdpq_set_fill_color(p ? RGBA32(8, 44, 40, 255) : RGBA32(12, 20, 60, 255)); rdpq_fill_rectangle(0, Y0 + 82, W, Y1);  // el suelo
    sci[2] = -1; stdmode(); vdp1(true); s_pipe(); s_tile(); s_load(); lt_key = ~0u;
}
void fin_coches() {
    using namespace spe::game; Y0 = 0; Y1 = H; OY = 0; rdpq_set_scissor(0, 0, W, H); rdpq_set_mode_fill(RGBA32(0, 0, 0, 255)); rdpq_fill_rectangle(0, 111, W, 113); static int k; ++k; char b[40];
    for (int p = 0; p < 2; ++p) {
        const auto& q = dos::elec[p]; const int y = p ? 113 : 6, x = 214, a = 122; rotula(2, 1, 24, y + 16, 0, ALIGN_LEFT, p ? "PLAYER 2" : "PLAYER 1");
        snprintf(b, sizeof b, q.listo ? "CAR %d" : "<  CAR %d  >", q.coche + 1); rotula(2, 0, x, y + 38, a, ALIGN_CENTER, b); if (q.cambio) rotula(2, 2, x, y + 53, a, ALIGN_CENTER, "MANUAL");
        if (q.acel) { snprintf(b, sizeof b, "ACCEL %c  GRIP %c", q.acel, q.agarre); rotula(2, 1, x - 10, y + 68, a + 20, ALIGN_CENTER, b); } else if (!q.listo) rotula(2, 1, x - 10, y + 68, a + 20, ALIGN_CENTER, "UP / DOWN: GEARS");
        if (q.listo) rotula(3, 2, x, y + 97, a, ALIGN_CENTER, "READY!"); else if (k & 32) rotula(2, 1, x, y + 95, a, ALIGN_CENTER, "PRESS A");
    }
    snprintf(b, sizeof b, "%d", dos::segundos); rotula(3, 1, 280, 28, 52, ALIGN_RIGHT, b);
    rdpq_detach_show();
}
void frame(sat::Memory& mem, bool race) {
    Y0 = 0; Y1 = H; campo::suelo = H; campo::ojo = 0; hay3d = false; if (escena == 14 && mem.r32(0x0605ad08)) oculta = true;  // reinicio desde la pausa: igual que la carga
    surface_t* fb = lienzo();
    static const uint8_t* r = mem.device_at(0x05F80000)->regs().data();
    pf = (pf + 1) % 3; pn = 0; for (auto& k : slotkey) k = 0; snext = 0; lt_key = ~0u; mode = -1; sci[2] = -1;
    sombra = es_sombra(r); titulo = escena == 5 || (escena == 6 && sombra);
    OY = (escena >= 1 && escena <= 3) || (escena >= 0xf && escena <= 0x19) || escena == 0x1d ? 4 : 0; campo::techo = OY;
    figesp = false; fig_modo(escena >= 4 && escena <= 14); const bool meta = escena >= 0x14 && escena <= 0x17; campo::fin = escena >= 0x16 && meta; enmenu = !race && !meta && !(escena >= 1 && escena <= 3);
    { static int ant; const auto pista_ = [](int e) { return e >= 15 && e <= 19; }; if (escena != ant && pista_(ant) && pista_(escena)) ant = escena; /* pausa o salida: no se carga nada */ if (escena != ant) { ant = escena; ntflush = skyd = true; memset(chst, 0, sizeof chst); } }  // al cambiar de escena se ha cargado todo de nuevo
    if (!race || escena == 15) { if (!race) { if (pused && !meta) ntflush = true; memset(chst, 0, sizeof chst); }  // en los menus la CPU escribe suelto en la VRAM: no fiarse de las copias
        static uint32_t last; const Layer l = layer(r, 0); uint32_t h = l.ch; for (int k = 0; k < 2; ++k) { const uint32_t* q = (const uint32_t*)(v2 + l.map[k]); for (int i = 0; i < 2048; ++i) h = h * 31 + q[i]; } if (h != last) { last = h; skyd = true; } }
    if (ntflush) { if (pused) rspq_wait(); memset(nt, 0, sizeof nt); pused = 0; ntmin = ~0u; ntflush = false; }
    data_cache_writeback_invalidate_all();
    rdpq_attach(fb, &zb); rdpq_set_scissor(0, 0, W, H);
    const bool on = r[0] & 0x80; const int sp = r[0xf1] & 7, pr[4] = {r[0xf9] & 7, r[0xf8] & 7, r[0xfb] & 7, r[0xfa] & 7};
    int low = 8, lown = -1; for (int n = 3; n >= 0; --n) if (pr[n] && pr[n] < low) { low = pr[n]; lown = n; }
    const bool skylow = lown == 0 && (!sp || low <= sp);
    rdpq_set_mode_fill(RGBA32(0, 0, 0, 255)); if (!on) rdpq_fill_rectangle(0, 0, W, H); else if (OY) rdpq_fill_rectangle(0, 0, W, OY);
    if (on) {
        const bool porfig = figmenu;  // en los menus el fondo tambien va por figuras: cambia a menudo y rehacerlo entero cuesta 150 ms
        const int hz = race && skylow ? horizon() : 224;
        if (!skylow || porfig) { rdpq_set_fill_color(color_from_packed16(titulo && !sombra ? 1 : backcol(r))); rdpq_fill_rectangle(0, OY, W, H); }
        else if (hz < 224) { rdpq_set_fill_color(RGBA32(116, 116, 116, 255)); rdpq_fill_rectangle(0, hz + OY, W, H); }  // suelo que el juego deja sin pintar al inclinarse
        bool std = false;
        if (!sp) vdp1(false);
        for (int p = 1; p < 8; ++p) {
            for (int n = 3; n >= 0; --n) if (pr[n] == p) {
                if (n == 0 && !porfig) { fullclip(); rdpq_set_mode_copy(!skylow); rdpq_mode_tlut(TLUT_RGBA16); s_pipe(); draw_sky(r, skylow, hz); s_pipe(); s_tile(); s_load(); std = false; for (auto& k : slotkey) k = 0; lt_key = ~0u; }
                else { if (!std) { stdmode(); std = true; } fullclip(); texmode(); if (!tiles_paginas(r, n)) draw_tiles(r, n); s_pipe(); s_tile(); s_load(); lt_key = ~0u;
                    if (sombra && n == sombra) { const int d = (int(layer(r, n).sx) + 1024 & 2047) - 1024; if (d > -W && d < W) pinta_rotulo(1, 4 - d); std = false; for (auto& k : slotkey) k = 0; } }
            }
            if (sp == p) { if (!std) { stdmode(); std = true; } vdp1(true); s_pipe(); s_tile(); s_load(); lt_key = ~0u; }
        }
    }
    else vdp1(false);  // pantalla apagada: la lista aun puede fijar el centro y los recortes
    static int firmado, quieto;  // 1: el rotulo esta entrando; 2: ya ha llegado
    const int dx = titulo ? (int(layer(r, 3).sx) + 1024 & 2047) - 1024 : 0;
    if (!titulo) firmado = quieto = 0; else { if (!firmado && dx > 100) firmado = 1; quieto = dx ? 0 : quieto + 1; if ((firmado == 1 && dx < 3 && dx > -3) || quieto > 20) firmado = 2; }
    if (on && titulo && firmado) pinta_rotulo(0, 4 - dx);
    if (avisa && on && (avisa_ya || firmado == 2)) {
        avisa_ya = true; rdpq_set_scissor(0, 0, W, H); const int an = int(strlen(avisa)) * 6 + 8, x = (W - an) / 2;
        rdpq_set_mode_fill(RGBA32(0, 0, 0, 255)); rdpq_fill_rectangle(x, 205, x + an, 219); rdpq_text_print(NULL, 1, x + 4, 215, avisa);
        if (vis_n() - avisa_t > 100000) avisa_t = vis_n(); if (vis_n() - avisa_t > 240) avisa = nullptr;
    }

    static int listos; if (!oculta || escena < 15) listos = 0; else if (hay3d && on) ++listos;  // los dos primeros cuadros traen restos junto al coche
    if (oculta && (listos > 2 || escena < 14 || ++nocultos > 200)) oculta = false;
    if (oculta) { rdpq_detach_wait(); guardado = fb; } else { nocultos = 0; rdpq_detach_show(); }
}

}
