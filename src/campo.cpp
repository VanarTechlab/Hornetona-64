#include "campo.h"
#include <t3d/t3d.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <malloc.h>
#include <vector>
#include "fastmem.h"
#include "sat/machine.h"
#include "game/functions.h"
using namespace spe;
// Ajustes del dibujo de lejos (en celdas de 32 unidades, 1/32 de unidad o microsegundos).
constexpr int RADIO = 25;                       // celdas hacia cada lado a un jugador
constexpr int CERCA2 = 3;                       // plano cercano a dos jugadores
constexpr int RMIN = 10, RPASO = 2;             // a dos: radio minimo y lo que baja cada recorte
constexpr float VENTAJA = 0.0007f;              // profundidad que ganan las lineas y bordillos pegados al asfalto
constexpr int KTRO = 760;                       // trozos de 8 poligonos en memoria
constexpr float INFS = 24.0f, HUNDE = 0.15f;    // cuanto crece el suelo (cierra rendijas) y cuanto se hunde lo que sobra
constexpr int INFLA = 4;                        // lo que crece el resto: con 10 se comia los carteles pegados a las gradas
constexpr int ALZA = 10;                        // lo que se levantan las lineas finas
constexpr int NTANDA = 10;                      // celdas por tanda, de cerca a lejos
constexpr int TOPE2 = 1500;                     // tiempo por imagen para preparar celdas nuevas
namespace campo {
extern void* zbuf; Cuenta st; bool todo = false, fin = false, filtro = true; int techo = 0, suelo = 224, ojo = 0, recorte = 0, freno = 0;  // freno: celdas que se quitan cuando el RDP no llega
namespace {
float CERCA = 12;  /* a dos jugadores, 3: el RSP dibuja tambien las celdas de al lado del coche */ constexpr float LEJOS = 1100; constexpr int PAGMAX = 70, MAXMEM = 720 * 1024; constexpr int NTRO = KTRO; constexpr int NPAG = 134, TPAG = 2048 + 256 + 112; /* paginas de texturas: el experto usa 116 */ std::uint8_t* lote;  // trozos de 8 poligonos
struct Vista { bool ok; float m[12]; std::uint32_t course, col, row, flag; float ey, ojo; bool carrera; };
Vista ultima; struct Par { Lista l; Vista v; }; Par pares[2]; int sig;
inline std::uint32_t r32(std::uint32_t a) { return sat::be32(*(const sat::u32a*)sat::Memory::direct(a)); }
inline std::uint16_t r16(std::uint32_t a) { return sat::be16(*(const sat::u16a*)sat::Memory::direct(a)); }
// --- Texturas reducidas a 16 o 32 de lado (los carteles propios, 32x64 y 64x32), en paginas de 2 KB de indices de 8 bits con una paleta de 256.
constexpr int TW[6] = {16, 32, 32, 16, 32, 64}, TH[6] = {16, 16, 32, 32, 64, 32}, PORP[6] = {8, 4, 2, 4, 1, 1}; int abierta[22], ocupa[22];  // las suavizadas (4 a 19) van en paginas aparte; 20 y 21, los carteles propios (letreros.cpp), con una pagina entera cada uno para que se lean
// Texturas que se suavizan, por su numero en la tabla del juego: asfalto con sus lineas y rocas de las tres pistas (elegidas a la vista).
constexpr std::uint16_t SUAVES[][2] = {{2094, 2109}, {2142, 2143}, {2174, 2182}, {1187, 1212}, {1229, 1229}, {1250, 1252}, {1255, 1256}, {1258, 1258}, {1330, 1333}, {1335, 1365}, {1375, 1375}, {1626, 1627}, {1711, 1718}, {1723, 1724}, {1908, 1935}
    , {2081, 2082}, {2171, 2171}, {1108, 1109}, {1158, 1158}, {1271, 1271}, {1273, 1273}, {1381, 1381}, {1649, 1650}, {1887, 1887}  // pasto
};
// Dibujos pegados sobre el asfalto a su misma altura (lineas y marcas; lista sacada con -DENCIMA). La Saturn los pintaba despues por orden;
// con bufer Z hay que pintarlos al final y con ventaja, o aparecen y desaparecen.
constexpr std::uint16_t PEGADAS[][2] = {{2098, 2101}, {2104, 2104}, {2117, 2119}, {1191, 1194}, {1233, 1234}, {1268, 1268}, {1333, 1333}, {1626, 1627}, {1714, 1717}, {1721, 1721}, {1887, 1887}, {1938, 1938}};
inline bool es_pegada(int tn) { for (const auto& r : PEGADAS) if (tn >= r[0] && tn <= r[1]) return true; return false; }
inline bool es_fina(int tn) { return tn == 2098 || tn == 1191 || tn == 1333 || tn == 1714; }  // lineas: sin agrandar y algo levantadas; lo demas (bordillos) se agranda como el resto
// Clase de una textura suavizada: 0 asfalto, 1 pasto, 2 roca, 3 lineas y bordillos. Cada clase va en sus paginas: en un poligono lejano y
// diminuto el RDP llega a leer del dibujo vecino, y si es de otro color deja motas.
inline int clase(int tn) {
    static constexpr std::uint16_t C[][3] = {{2081, 2082, 1}, {2171, 2171, 1}, {1108, 1109, 1}, {1158, 1158, 1}, {1649, 1650, 1}, {1887, 1887, 1},
        {2105, 2109, 2}, {2174, 2182, 2}, {1200, 1212, 2}, {1271, 1273, 2}, {1335, 1365, 2}, {1381, 1381, 2}, {1908, 1935, 2},
        {2098, 2101, 3}, {2142, 2143, 3}, {2104, 2104, 3}, {1191, 1194, 3}, {1333, 1333, 3}, {1626, 1627, 3}, {1714, 1717, 3}};
    for (const auto& c : C) if (tn >= c[0] && tn <= c[1]) return c[2]; return 0;
}
inline bool es_suave(int tn) { for (const auto& r : SUAVES) if (tn >= r[0] && tn <= r[1]) return true; return false; }
std::uint32_t marca[2048];  // un bit por cada 8 octetos de la VRAM del VDP1
struct Tex { std::uint32_t key, huella; std::uint32_t src, len; std::uint16_t w, h, col, pag; std::uint8_t tipo, sitio, veces; bool sucia, suave; };
struct Pagina { std::uint8_t* px; std::uint16_t* pal; int tipo; bool suave; int n = 0; }; void prepara(const Pagina&); std::vector<Tex> texs; std::vector<Pagina> pags; std::int16_t tabla_tex[4096 * 2];
std::uint32_t tmin = ~0u, tmax = 0;
inline std::uint16_t rgba(std::uint16_t c, int a) { return std::uint16_t((c & 31) << 11 | (c >> 5 & 31) << 6 | (c >> 10 & 31) << 1 | a); }
// Lo que dice ahora la tabla del juego para esta textura, y una huella de sus datos: si cambia, se rehace.
std::uint32_t mira(Tex& t) {
    const std::uint32_t tn = t.key >> 1; if (tn == 4095) { t.w = 0; return 1; }
    const std::uint32_t e = 0x06063f64 + tn * 8; const std::uint16_t sz = r16(e + 4); t.w = (sz >> 8 & 63) * 8; t.h = sz & 255; t.src = (r32(e) & 0xffff) * 8; t.len = t.w / 2 * t.h; t.col = std::uint16_t(r32(0x06059ffc) + r16(e + 6));
    if (!t.h || !t.w || t.src + t.len > 0x80000) { t.w = 0; return 2; } tmin = std::min(tmin, t.src); tmax = std::max(tmax, t.src + t.len);
    const std::uint8_t* vr = sat::machine().mem.vdp1_vram.p; std::uint32_t h = t.src ^ std::uint32_t(sz) << 16 ^ t.col; const auto* q = (const std::uint32_t*)(vr + t.src); const std::uint32_t n = t.len / 4;
    for (int k = 0; k < 6; ++k) h = (h ^ q[(n * (2 * k + 1)) / 12]) * 16777619u; const auto* p = (const std::uint32_t*)(vr + (t.col * 8u & 0x7fffc)); return (h ^ p[1]) * 16777619u ^ p[5];
}
void reduce(int i) {
    Tex& t = texs[i]; t.huella = mira(t);
t.sucia = false; const Pagina& p = pags[t.pag]; const int s = t.sitio, tw = TW[t.tipo], th = TH[t.tipo], nb = tw * th; const std::uint8_t* vr = sat::machine().mem.vdp1_vram.p; const auto* cr = (const sat::u16a*)sat::machine().mem.vdp2_cram.p;
    std::uint16_t* pal = p.pal + s * 16; std::uint8_t* d = p.px + s * nb;
    if (!t.w) { for (int k = 0; k < 16; ++k) pal[k] = 1; std::memset(d, s << 4, nb); }
    else {
        const bool opaco = t.key & 1; std::uint8_t rgb[16][3]; static std::uint8_t memo[512]; static std::uint16_t clave[512]; std::memset(clave, 0, sizeof clave);
        for (int k = 0; k < 16; ++k) { std::uint16_t c = sat::be16(*(const sat::u16a*)(vr + ((t.col * 8u + k * 2) & 0x7fffe))); if (!(c & 0x8000)) c = sat::be16(cr[c & 0x7ff]); pal[k] = rgba(c, k || opaco); rgb[k][0] = c & 31; rgb[k][1] = c >> 5 & 31; rgb[k][2] = c >> 10 & 31; }
        const std::uint8_t* q = vr + t.src; const int w = t.w, h = t.h;
        if (t.veces < 9) ++t.veces;
        if (t.veces > 3) {  // animada: un punto de cada bloque, sin buscar colores
            for (int y = 0; y < th; ++y) { const std::uint8_t* f = q + ((2 * y + 1) * h / (2 * th)) * (w / 2); std::uint32_t u = (w << 15) / tw; for (int x = 0; x < tw; ++x, u += (w << 16) / tw) { const std::uint8_t z = f[u >> 17]; d[y * tw + x] = std::uint8_t(s << 4 | (u >> 16 & 1 ? z & 15 : z >> 4)); } }
        } else for (int y = 0; y < th; ++y) for (int x = 0; x < tw; ++x) {
            const int x0 = x * w / tw, x1 = std::max(x0 + 1, (x + 1) * w / tw), y0 = y * h / th, y1 = std::max(y0 + 1, (y + 1) * h / th);
            int r = 0, g = 0, b = 0, n = 0, tr = 0; int uno = 0; const int py = std::max(1, (y1 - y0) / 2), px = std::max(1, (x1 - x0) / 2);
            for (int v = y0; v < y1; v += py) for (int u = x0; u < x1; u += px) { const std::uint8_t z = q[v * (w / 2) + (u >> 1)]; const int k = u & 1 ? z & 15 : z >> 4; if (!k && !opaco) { ++tr; continue; } uno = k; r += rgb[k][0]; g += rgb[k][1]; b += rgb[k][2]; ++n; }
            int k = 0; if (n == 1 && !tr) k = uno; else if (n >= tr && n) { r /= n; g /= n; b /= n; std::uint8_t& me = memo[(r << 7 ^ g << 4 ^ b * 3) & 511]; std::uint16_t& cl = clave[&me - memo]; const std::uint16_t cc = std::uint16_t(r << 10 | g << 5 | b | 0x8000); if (cl == cc) k = me; else { int best = 1 << 30; for (int j = opaco ? 0 : 1; j < 16; ++j) { const int dr = rgb[j][0] - r, dg = rgb[j][1] - g, db = rgb[j][2] - b, e = dr * dr + dg * dg + db * db; if (e < best) { best = e; k = j; } } cl = cc; me = k; } }
            d[y * tw + x] = std::uint8_t(s << 4 | k);
        }
    }
    data_cache_hit_writeback(d, nb); data_cache_hit_writeback(pal, 32);
    // Los huecos libres de la pagina son transparentes: si un poligono diminuto lee de ahi, se ve el cielo. Se llenan con el ultimo dibujo.
    if (s == p.n - 1) for (int k = s + 1; k < PORP[t.tipo]; ++k) { std::memcpy(p.px + k * nb, d, nb); data_cache_hit_writeback(p.px + k * nb, nb); }
}
int textura(std::uint16_t word6, std::uint32_t flag, bool opaco) {
    std::uint32_t tn = 4095;
    if (word6 != 9) { tn = r16(0x060684ec + std::uint32_t(std::int32_t(std::int16_t(word6)) + std::int32_t(flag << 6)) * 2) & 0xfff; }
    std::int16_t& t = tabla_tex[tn * 2 + opaco]; if (t >= 0) return t;
    t = std::int16_t(texs.size()); Tex x{}; x.key = tn * 2 + opaco;
    mira(x); const int grande = int(pags.size()) < PAGMAX; x.tipo = !grande ? 0 : x.w >= 28 ? (x.h >= 28 ? 2 : 1) : x.h >= 28 ? 3 : 0;
    const int cartel = !x.w ? 0 : tn >= 1134 && tn <= 1136 ? 4 : tn == 1218 || tn == 1219 ? 5 : 0; if (cartel) x.tipo = cartel;
    x.suave = opaco && es_suave(int(tn)); if (x.suave && x.w) marca[x.src >> 8] |= 1u << (x.src >> 3 & 31); if (int(pags.size()) >= NPAG - 4) x.suave = false; int f = cartel ? 16 + cartel : x.tipo + (x.suave ? 4 + 4 * clase(int(tn)) : 0);
    if (ocupa[f] >= PORP[x.tipo] && int(pags.size()) == NPAG) { x.suave = false; f = x.tipo = x.tipo & 3; if (ocupa[f] == 99) { f = x.tipo = 0; if (ocupa[0] == 99) abierta[0] = 0; } ocupa[f] = PORP[x.tipo] - 1; }  // sin paginas: se comparte un hueco (un dibujo cambiado, nunca un cuelgue)
    if (ocupa[f] >= PORP[x.tipo]) { ocupa[f] = 0; abierta[f] = pags.size(); Pagina p; p.suave = x.suave; p.px = lote + pags.size() * TPAG; p.pal = (std::uint16_t*)(p.px + 2048); p.tipo = x.tipo; std::memset(p.pal, 0, 256); std::memset(p.px, 0, 2048); data_cache_hit_writeback(p.px, 2048); data_cache_hit_writeback(p.pal, 256); data_cache_hit_invalidate(p.px + 2304, 112); prepara(p); pags.push_back(p); }
    x.pag = abierta[f]; x.sitio = ocupa[f]++; pags[x.pag].n = std::max(pags[x.pag].n, int(x.sitio) + 1); x.sucia = true; texs.push_back(x); return t;
}
// Las ordenes del RDP que cargan una pagina se preparan una vez y van guardadas detras de su paleta.
void prepara(const Pagina& p) {
    const std::uint32_t tw = TW[p.tipo]; volatile std::uint32_t* o = (volatile std::uint32_t*)UncachedAddr(p.px + 2048 + 256); int n = 0; const auto w = [&](std::uint32_t a, std::uint32_t b) { o[n++] = a; o[n++] = b; };
    w(0xE6000000, 0); w(0xE8000000, 0); w(0xE7000000, 0);
    w(0xFD000000 | 2 << 19, PhysicalAddr(p.px)); w(0xF5000000 | 2 << 19, 7 << 24); w(0xF3000000, 7 << 24 | 1023 << 12 | 2048 / (tw / 8)); w(0xE6000000, 0);
    w(0xF5000000 | 2 << 21 | 1 << 19 | (tw / 8) << 9, 0); w(0xF2000000, (tw - 1) << 14 | (2048 / tw - 1) << 2);
    w(0xFD000000 | 2 << 19 | 255, PhysicalAddr(p.pal)); w(0xF5000000 | 2 << 21 | 256, 6 << 24); w(0xF0000000, 6 << 24 | std::uint32_t(PORP[p.tipo] * 16 - 1) << 14); w(0xE6000000, 0);
}
void carga(const Pagina& p) { rdpq_exec(p.px + 2048 + 256, 13 * 8); }
// --- Celdas
struct Grupo { std::uint16_t pag; std::uint16_t n; bool dos, encima; };
struct Trozo { T3DVertPacked v[16]; std::uint16_t ix[8]; };  // ix: numero del poligono en las listas del juego, para la mascara de lo visible
struct Celda { std::vector<std::uint16_t> t; std::vector<Grupo> g; int polis; std::uint32_t uso; };
Trozo* tro; std::vector<std::uint16_t> libres; std::vector<Celda*> ociosas;  // las celdas se reciclan: en carrera no se pide memoria
struct Esfera { float x, y, z, r; };
Celda* celda[4096]; Esfera esf[4096]; std::vector<std::uint16_t> vivas; std::uint32_t cuadro = 100, clave_pista[4]; bool hay, nuevas, primera;
// Lo que se ve desde cada celda del circuito, calculado de antemano (vis0..2.bin; la hace pvs.cpp).
std::uint32_t vis_base[3]; struct Vis { alignas(16) std::uint8_t reg[4096]; int v = -1, n; std::uint16_t de[4096], cel[1200]; float lo, hi; }; Vis viss[2];  // una por jugador
#define vis_reg viss[ojo].reg
#define vis_v viss[ojo].v
#define vis_n viss[ojo].n
#define vis_de viss[ojo].de
#define vis_cel viss[ojo].cel
#define vis_lo viss[ojo].lo
#define vis_hi viss[ojo].hi
inline int v16(const std::uint8_t* p) { return std::int16_t(p[0] << 8 | p[1]); }
void lee(std::uint32_t rom, int n) { data_cache_hit_writeback_invalidate(vis_reg, n); dma_read_async(vis_reg, rom, n); dma_wait(); data_cache_hit_invalidate(vis_reg, n); }
bool visibles(const Vista& v) {  // verdadero: hay mascara para este ojo
    if (!v.carrera || v.course > 2 || !vis_base[v.course]) return false; const int V = int(v.row * 64 + v.col), k = V | int(v.course) << 12;
    if (k != vis_v) {
        for (int i = 0; i < vis_n; ++i) vis_de[vis_cel[i]] = 0; vis_n = 0; vis_v = k; lee(vis_base[v.course] + (V * 4 & ~15), 16); const std::uint8_t* p = vis_reg + (V * 4 & 15); const std::uint32_t at = std::uint32_t(p[0]) << 24 | p[1] << 16 | p[2] << 8 | p[3];
        if (!at) { vis_lo = 1e9f; vis_hi = -1e9f; return false; }
        lee(vis_base[v.course] + at, 4096); vis_lo = v16(vis_reg) * 0.125f; vis_hi = v16(vis_reg + 2) * 0.125f; const int n = v16(vis_reg + 4); int o = 6;
        for (int i = 0; i < n && i < 1200 && o < 4060; ++i) { const std::uint16_t w = std::uint16_t(v16(vis_reg + o)); vis_cel[vis_n++] = w & 4095; vis_de[w & 4095] = std::uint16_t(o + 2); o += 2 + (w >> 12) * 4; }
    }
    return v.ojo >= vis_lo && v.ojo <= vis_hi;
}
struct Tablas { std::uint32_t cn[2], of[2], li[2], ve[2]; bool corto; };
Tablas tablas(std::uint32_t k) { Tablas t; const std::uint32_t b = 0x06062260 + 16 * k; for (int l = 0; l < 2; ++l) { t.cn[l] = r32(b + 8 * l); t.of[l] = r32(b + 8 * l + 4); t.li[l] = r32(0x06062230 + 8 * k + 4 * l); t.ve[l] = r32(0x06062248 + 8 * k + 4 * l); } t.corto = k == 2; return t; }
inline void vertice(const Tablas& t, int l, const sat::u16a* rec, int k, std::int32_t* o) {  // en 1/32 de unidad
    if (t.corto) { const auto* a = (const sat::u16a*)sat::Memory::direct(t.ve[l] + sat::be16(rec[8 + k]) * 6u); for (int i = 0; i < 3; ++i) o[i] = std::int16_t(sat::be16(a[i])); }
    else { const auto* a = (const sat::u32a*)sat::Memory::direct(t.ve[l] + std::uint32_t(std::int16_t(sat::be16(rec[8 + k])) * 12)); for (int i = 0; i < 3; ++i) o[i] = (std::int32_t(sat::be32(a[i])) + 1024) >> 11; }
}
inline void centro(int c, float* o) { o[0] = float((c & 63) * 32 - 1024 + 16); o[1] = 0; o[2] = float(1024 - (c >> 6) * 32 - 16); }
void suelta(int c) { Celda* q = celda[c]; if (!q) return; for (auto k : q->t) libres.push_back(k); q->t.clear(); q->g.clear(); ociosas.push_back(q); celda[c] = nullptr; for (auto& v : vivas) if (v == c) { v = vivas.back(); vivas.pop_back(); break; } }
// Sitio para n poligonos: se sueltan celdas que hace rato no se dibujan (el RSP ya no las lee).
bool sitio(int n) { n = (n + 7) / 8; while (int(libres.size()) < n) { int m = -1; for (int w : vivas) if (celda[w]->uso + 5 < cuadro && (m < 0 || celda[w]->uso < celda[m]->uso)) m = w; if (m < 0) return false; suelta(m); } return true; }
Celda* nueva_celda() { auto* q = new Celda; q->t.reserve(14); q->g.reserve(22); return q; }
Celda* hornea(const Tablas& t, int c, std::uint32_t flag) {
    struct Q { std::uint16_t orden, l, i, tex, ix; bool dos; }; static std::vector<Q> qs; qs.clear(); int n0 = 0;
    for (int l = 0; l < 2; ++l) {
        const int n = std::int16_t(r16(t.cn[l] + c * 2)); const std::uint32_t li = t.li[l] + r32(t.of[l] + c * 4);
        const int ba = n0; if (n > 0) n0 += n;
        for (int i = 0; i < n; ++i) { const std::uint16_t md = r16(li + i * 24 + 12); if ((md & 7) > 4) continue; const int tx = textura(r16(li + i * 24 + 14), flag, r16(0x06028174 + (md >> 4 & 1) * 2) & 0x40); const bool dos = md & 8; qs.push_back({std::uint16_t(texs[tx].pag * 2 + dos | (es_pegada(int(texs[tx].key >> 1)) ? 0x8000 : 0)), std::uint16_t(l), std::uint16_t(i), std::uint16_t(tx), std::uint16_t(ba + i), dos}); }
    }
    std::stable_sort(qs.begin(), qs.end(), [](const Q& a, const Q& b) { return a.orden < b.orden; });
    if (!sitio(int(qs.size()))) { return nullptr; }  // no cabe: se vuelve a intentar en la imagen siguiente
    Celda* q; if (ociosas.empty()) { q = nueva_celda(); } else { q = ociosas.back(); ociosas.pop_back(); } q->polis = qs.size(); q->uso = cuadro; for (int i = 0; i < q->polis; i += 8) { q->t.push_back(libres.back()); libres.pop_back(); }
    float ce[3]; centro(c, ce); const std::int32_t o[3] = {std::int32_t(ce[0] * 32), 0, std::int32_t(ce[2] * 32)}; int ult = -1, num = 0;
    for (const Q& e : qs) {
        Trozo& tz = tro[q->t[num >> 3]]; T3DVertPacked* v = tz.v + (num & 7) * 2; tz.ix[num & 7] = e.ix; ++num;
        const auto* rec = (const sat::u16a*)sat::Memory::direct(t.li[e.l] + r32(t.of[e.l] + c * 4) + e.i * 24); const std::uint16_t md = sat::be16(rec[6]);
        std::int32_t p[4][3]; for (int k = 0; k < 4; ++k) vertice(t, e.l, rec, k, p[k]);
        // Cada poligono crece un poco por sus cuatro lados: las juntas entre vecinos (y sobre todo entre celdas) dejaban ver el fondo en puntos sueltos.
        const bool fina = (e.orden & 0x8000) && es_fina(int(texs[e.tex].key >> 1));
        // El suelo (casi horizontal, y no pegado encima) crece mucho mas: a 300 unidades medio punto de pantalla es casi una unidad. Lo que sobra
        // queda un poco hundido: en la junta gana siempre cada uno en su lado, y por una rendija se ve el vecino y no el cielo.
        float f[4][3]; for (int k = 0; k < 4; ++k) for (int i = 0; i < 3; ++i) f[k][i] = float(p[k][i]);
        bool llano = false; if (!(e.orden & 0x8000)) { const float ax = f[2][0] - f[0][0], ay = f[2][1] - f[0][1], az = f[2][2] - f[0][2], bx = f[3][0] - f[1][0], by = f[3][1] - f[1][1], bz = f[3][2] - f[1][2], nx = ay * bz - az * by, ny = az * bx - ax * bz, nz = ax * by - ay * bx; llano = ny * ny > 1.0f * (nx * nx + nz * nz); }
        if (const float INF = llano && !todo ? INFS : INFLA; INF && !fina) {
            float a[4][3] = {};
            for (int k = 0; k < 4; ++k) { const int o = (k + 1) & 3; const float x = f[k][0] - f[o][0], y = f[k][1] - f[o][1], z = f[k][2] - f[o][2], l2 = x * x + y * y + z * z; if (l2 < 1) continue; const float l = INF / __builtin_sqrtf(l2); a[k][0] += x * l; a[k][1] += y * l; a[k][2] += z * l; a[o][0] -= x * l; a[o][1] -= y * l; a[o][2] -= z * l; }
            const float baja = llano && !todo ? INF * HUNDE : 0; for (int k = 0; k < 4; ++k) for (int i = 0; i < 3; ++i) p[k][i] += int(a[k][i] - (i == 1 ? baja : 0) + 1024.5f) - 1024;
        }
        if (fina) for (auto& q : p) q[1] += ALZA;  // en curvas peraltadas el asfalto no es plano y taparia la linea
        // El sentido de giro sale de la normal del juego: la cara buena es la que mira hacia ella.
        bool gira = false;
        if (!e.dos) { float a[3], b[3], n[3]; for (int i = 0; i < 3; ++i) { a[i] = float(p[2][i] - p[0][i]); b[i] = float(p[3][i] - p[1][i]); n[i] = float(std::int32_t(sat::be32(((const sat::u32a*)rec)[i]))); } gira = (a[1] * b[2] - a[2] * b[1]) * n[0] + (a[2] * b[0] - a[0] * b[2]) * n[1] + (a[0] * b[1] - a[1] * b[0]) * n[2] < 0; }
        // El volteo sale de la tabla del juego (va en el orden nada, vertical, horizontal, ambos).
        const Tex& tx = texs[e.tex]; const int fl = r32(0x06028178 + (md >> 6 & 3) * 4) >> 4 & 3, tw = TW[tx.tipo], th = TH[tx.tipo]; const bool su = tx.suave; const std::int16_t t0 = std::int16_t(tx.sitio * th * 32 + (su ? 0 : 6)), t1 = std::int16_t(t0 + th * 32 - (su ? 32 : 12)), s0 = su ? 0 : 6, s1 = std::int16_t(tw * 32 - (su ? 32 : 6));  // suavizada: sin tocar el dibujo vecino
        std::int16_t uv[4][2] = {{s0, t0}, {s1, t0}, {s1, t1}, {s0, t1}}; if (fl & 1) for (auto& u : uv) u[0] = std::int16_t(s0 + s1 - u[0]); if (fl & 2) for (auto& u : uv) u[1] = std::int16_t(t0 + t1 - u[1]);
        static const int normal[4] = {0, 1, 3, 2}, reves[4] = {0, 3, 1, 2}; const int* w = gira ? reves : normal;
        for (int k = 0; k < 4; k += 2, ++v) {
            for (int i = 0; i < 3; ++i) { v->posA[i] = std::int16_t(std::clamp<std::int32_t>(p[w[k]][i] - o[i], -32768, 32767)); v->posB[i] = std::int16_t(std::clamp<std::int32_t>(p[w[k + 1]][i] - o[i], -32768, 32767)); }
            v->normA = v->normB = 0; v->rgbaA = v->rgbaB = 0xffffffff; for (int i = 0; i < 2; ++i) { v->stA[i] = uv[w[k]][i]; v->stB[i] = uv[w[k + 1]][i]; }
        }
        if (ult != e.orden) { ult = e.orden; q->g.push_back({std::uint16_t((e.orden & 0x7fff) >> 1), 0, e.dos, (e.orden & 0x8000) != 0}); } ++q->g.back().n;
    }
    for (auto k : q->t) data_cache_hit_writeback(&tro[k], sizeof(Trozo));
    celda[c] = q; vivas.push_back(std::uint16_t(c)); ++st.hechas; return q;
}
void pista(const Vista& v) {
    const Tablas t = tablas(v.course); const std::uint32_t k[4] = {v.course + 1, t.cn[0], t.li[0], v.flag}; if (hay && !std::memcmp(k, clave_pista, sizeof k)) return;
    olvida(); std::memcpy(clave_pista, k, sizeof k); hay = nuevas = primera = true;
    // Todas las texturas del circuito, de una vez y por orden de aparicion (las vecinas caen en la misma pagina).
    for (int c = 0; c < 4096; ++c) for (int l = 0; l < 2; ++l) { const int n = std::int16_t(r16(t.cn[l] + c * 2)); if (n <= 0) continue; const std::uint32_t li = t.li[l] + r32(t.of[l] + c * 4); for (int i = 0; i < n; ++i) { const std::uint16_t md = r16(li + i * 24 + 12); if ((md & 7) <= 4) textura(r16(li + i * 24 + 14), v.flag, r16(0x06028174 + (md >> 4 & 1) * 2) & 0x40); } }
    for (int c = 0; c < 4096; ++c) {
        std::int32_t lo[3] = {1 << 30, 1 << 30, 1 << 30}, hi[3] = {-(1 << 30), -(1 << 30), -(1 << 30)};
        for (int l = 0; l < 2; ++l) { const int n = std::int16_t(r16(t.cn[l] + c * 2)); if (n <= 0) continue; const std::uint32_t li = t.li[l] + r32(t.of[l] + c * 4); for (int i = 0; i < n; ++i) for (int q = 0; q < 4; ++q) { std::int32_t p[3]; vertice(t, l, (const sat::u16a*)sat::Memory::direct(li + i * 24), q, p); for (int a = 0; a < 3; ++a) { lo[a] = std::min(lo[a], p[a]); hi[a] = std::max(hi[a], p[a]); } } }
        Esfera& e = esf[c]; e.r = -1; if (lo[0] > hi[0]) continue;
        const float dx = (hi[0] - lo[0]) / 64.0f, dy = (hi[1] - lo[1]) / 64.0f, dz = (hi[2] - lo[2]) / 64.0f; e = {(hi[0] + lo[0]) / 64.0f, (hi[1] + lo[1]) / 64.0f, (hi[2] + lo[2]) / 64.0f, sqrtf(dx * dx + dy * dy + dz * dz)};
    }
}
T3DMat4FP* mats; int mi; constexpr int NM = 160;
T3DViewport vp;
}
Entero enteros[NENT]; std::uint16_t ent_de[2048];
int entero(std::uint32_t registro) { static int n; n = n + 1 >= NENT ? 0 : n + 1; ent_de[registro & 2047] = std::uint16_t(n + 1); return n; }
std::uint8_t* presta(int* n) { if (!vivas.empty()) { rspq_wait(); while (!vivas.empty()) suelta(vivas.back()); primera = true; } *n = int(sizeof(Trozo) * NTRO); return (std::uint8_t*)tro; }
void olvida() {
    while (!vivas.empty()) suelta(vivas.back());
    if (!pags.empty()) rspq_wait();
    pags.clear(); texs.clear(); for (int& o : ocupa) o = 99; std::memset(tabla_tex, 0xff, sizeof tabla_tex); tmin = ~0u; tmax = 0; hay = false; std::memset(marca, 0, sizeof marca);
}
void* zbuf;
void init(surface_t* z) { zbuf = z; tro = (Trozo*)memalign(16, sizeof(Trozo) * NTRO); lote = (std::uint8_t*)memalign(16, NPAG * TPAG); pags.reserve(NPAG); texs.reserve(640); vivas.reserve(NTRO); ociosas.reserve(NTRO); for (int i = 0; i < 180; ++i) ociosas.push_back(nueva_celda()); libres.reserve(NTRO); for (int i = 0; i < NTRO; ++i) libres.push_back(std::uint16_t(i)); for (int i = 0; i < 3; ++i) { char n[12] = "vis0.bin"; n[3] = char('0' + i); vis_base[i] = dfs_rom_addr(n); } t3d_init(T3DInitParams{}); vp = t3d_viewport_create_buffered(12); for (int& o : ocupa) o = 99; mats = (T3DMat4FP*)malloc_uncached(sizeof(T3DMat4FP) * NM * 6); std::memset(tabla_tex, 0xff, sizeof tabla_tex); }
void vista() {
    Vista& v = ultima; const auto* m = (const sat::u32a*)sat::Memory::direct(r32(0x0608a52c)); for (int i = 0; i < 12; ++i) v.m[i] = float(std::int32_t(sat::be32(m[i]))) * (1.0f / 65536);
    v.course = r32(0x0607ead8); v.flag = r16(0x06089e96) & 255; v.col = (r32(0x06063df8) + 0x04000000u) >> 21 & 63; v.row = (0x03ffffffu - r32(0x06063e00)) >> 21 & 63; v.ok = v.course <= 2; v.ojo = float(std::int32_t(r32(0x06063dfc))) * (1.0f / 65536); { const std::uint32_t e = r32(0x0605ad10); v.carrera = e >= 0xf && e <= 0x13; }
    v.ey = -(v.m[1] * v.m[9] + v.m[4] * v.m[10] + v.m[7] * v.m[11]);
}
void lista(std::uint32_t tabla, const std::uint16_t* k, std::uint32_t n) {
    Par& p = pares[sig = !sig]; p.l.tabla = tabla & 0x7ffff; p.l.n = std::min<std::uint32_t>(n, 2048); p.l.con = ultima.ok; std::memcpy(p.l.clave, k, p.l.n * 2); p.v = ultima; ultima.ok = false; if (pares[!sig].l.tabla == p.l.tabla) pares[!sig].l.tabla = ~0u;
}
const Lista* busca(std::uint32_t t) { for (auto& p : pares) if (p.l.con && p.l.tabla == t) return &p.l; return nullptr; }
std::uint16_t zprim(std::uint16_t clave) {
    const float d = float(0x8000 - clave) * (1.0f / 16) - 6.0f;  // un poco hacia la camara: el coche va encima del suelo
    if (d <= CERCA) return 0; const float z = ((LEJOS + CERCA) - 2 * LEJOS * CERCA / d) / (LEJOS - CERCA); const int q = int((z * 0.5f + 0.5f) * 32767); return std::uint16_t(q < 0 ? 0 : q > 32767 ? 32767 : q);
}
void vdp1_sucio(std::uint32_t a, std::uint32_t n) { if (a >= tmax || a + n <= tmin) return; for (auto& t : texs) if (t.w && a < t.src + t.len && t.src < a + n) t.sucia = true; }
// Los puntos sueltos que ningun poligono lejano ha llegado a tocar (profundidad sin escribir) copian el de la linea de abajo, que es suelo.
// La propia imagen hace de textura, en tandas de 5 lineas; de arriba abajo, para leer siempre lineas sin retocar.
void tapa(int hor, int hor2) {
    const int a = hor > suelo ? techo : std::max(techo, hor2 - 14), b = hor > suelo ? suelo - 1 : std::min(suelo - 1, hor + 12); if (a >= b) return;
    const surface_t* fb = rdpq_get_attached(); rdpq_mode_begin(); rdpq_set_mode_standard(); rdpq_mode_combiner(RDPQ_COMBINER_TEX); rdpq_mode_filter(FILTER_POINT); rdpq_mode_zbuf(true, false); rdpq_mode_zoverride(true, 1.0f, 0); rdpq_mode_end();
    rdpq_sync_tile(); rdpq_set_tile(TILE0, FMT_RGBA16, 0, 704, nullptr);
    for (int y = a; y < b; y += 5) { const int h = std::min(5, b - y); rdpq_sync_pipe(); rdpq_sync_load(); rdpq_sync_tile(); rdpq_set_texture_image_raw(0, PhysicalAddr((std::uint8_t*)fb->buffer + (y + 1) * fb->stride), FMT_RGBA16, 352, 8); rdpq_load_tile(TILE0, 0, 0, 352, h); rdpq_texture_rectangle(TILE0, 0, y, 352, y + h, 0, 0); }
    rdpq_mode_begin(); rdpq_mode_zbuf(false, false); rdpq_mode_zoverride(false, 0, 0); rdpq_mode_end(); rdpq_sync_pipe(); rdpq_sync_tile(); rdpq_sync_load();
}
void dibuja(const Lista* l, int cx, int cy) {
    const std::uint32_t t0 = TICKS_READ(); const Vista& v = ((const Par*)l)->v; ++cuadro; const bool masc = visibles(v); const int radio = todo ? std::max(RMIN, std::min(RADIO, 16 - recorte * RPASO) - freno) : std::max(5, std::min(RADIO, masc ? 99 : fin ? 9 : 13) - freno); st.faltan = 0; st.hechas = 0; pista(v); const Tablas t = tablas(v.course);
    { int k = 0; const int tope = nuevas ? 100000 : 6; for (std::size_t i = 0; i < texs.size() && k < tope && (nuevas || TICKS_READ() - t0 < TICKS_FROM_US(1500)); ++i) if (texs[i].sucia) { reduce(int(i)); ++k; } nuevas = false; }
    { static std::size_t r; for (int k = 0; k < 40 && !texs.empty(); ++k) { if (++r >= texs.size()) r = 0; const std::uint32_t h = texs[r].huella; if (mira(texs[r]) != h) texs[r].sucia = true; } }
    int hor = 999, hor2 = 0;  // la linea mas baja y la mas alta del horizonte (la camara se inclina)
    {   // Horizonte de la camara: por debajo solo puede haber suelo. Junto a esa linea se tapan los puntos sueltos (tapa).
        const float q = v.m[4] > 0.2f ? 1 / v.m[4] : 0; const int y = q ? int(std::max(float(cy) + 160 * (v.m[7] + v.m[1] * 1.1f) * q, float(cy) + 160 * (v.m[7] - v.m[1] * 1.1f) * q)) - 1 : 999; hor = y; if (q) hor2 = int(std::min(float(cy) + 160 * (v.m[7] + v.m[1] * 1.1f) * q, float(cy) + 160 * (v.m[7] - v.m[1] * 1.1f) * q)); else hor2 = techo;
    }
    CERCA = todo ? CERCA2 : 12; vp.offset[0] = cx - 176; vp.offset[1] = cy - 112; vp.size[0] = 352; vp.size[1] = 224; t3d_viewport_set_w_normalize(&vp, CERCA, LEJOS);
    T3DMat4 P{}, I{}; P.m[0][0] = 160.0f / 176; P.m[1][1] = 160.0f / 112; P.m[2][2] = (LEJOS + CERCA) / (LEJOS - CERCA); P.m[2][3] = 1; P.m[3][2] = -2 * LEJOS * CERCA / (LEJOS - CERCA); for (int i = 0; i < 4; ++i) I.m[i][i] = 1; {  /* el centro de la camara no siempre es el de la ventana (baja en las cuestas, y a media pantalla): la ventana queda fija y se desplaza la proyeccion */
    const float m = (suelo + techo) * 0.5f, h = (suelo - techo) * 0.5f; vp.offset[1] = techo; vp.size[1] = suelo - techo; P.m[1][1] = 160 / h; P.m[2][1] = (m - cy) / h; } vp.matProj = P; vp.matCamera = I;
    t3d_viewport_attach(&vp); rdpq_set_scissor(0, techo, 352, suelo);
    rdpq_mode_begin(); rdpq_set_mode_standard(); rdpq_mode_tlut(TLUT_RGBA16); rdpq_mode_combiner(RDPQ_COMBINER_TEX); rdpq_mode_alphacompare(1); rdpq_mode_persp(true); rdpq_mode_zbuf(true, true); rdpq_mode_filter(FILTER_POINT); rdpq_mode_end();
    struct V { float z; int c; }; static V vis[400]; int nv = 0; const float tx = 192.0f / 160, ya = float(cy - techo + 4) / 160, yb = float(cy - suelo - 4) / 160, kx = sqrtf(1 + tx * tx), ka = sqrtf(1 + ya * ya), kb = sqrtf(1 + yb * yb);
    const auto mira_celda = [&](int r, int c) {
        const int dr = r - int(v.row), dc = c - int(v.col); const bool al = dr >= -1 && dr <= 1 && dc >= -1 && dc <= 1; if (al && !todo) return;
        const Esfera& e = esf[r * 64 + c]; if (e.r < 0 || (masc && !al && !vis_de[r * 64 + c])) return;
        const float z = v.m[6] * e.x + v.m[7] * e.y + v.m[8] * e.z + v.m[11]; if (z + e.r < CERCA || z - e.r > LEJOS) return;
        const float x = v.m[0] * e.x + v.m[1] * e.y + v.m[2] * e.z + v.m[9]; if (fabsf(x) - tx * z > e.r * kx) return;
        const float y = v.m[3] * e.x + v.m[4] * e.y + v.m[5] * e.z + v.m[10];
        if (y - ya * z > e.r * ka || yb * z - y > e.r * kb) return;

        if (nv < 400) vis[nv++] = {z, r * 64 + c};
    };
    if (masc) { for (int i = 0; i < vis_n; ++i) { const int r = vis_cel[i] >> 6, c = vis_cel[i] & 63; if (std::max(std::abs(r - int(v.row)), std::abs(c - int(v.col))) <= radio && !(todo && std::abs(r - int(v.row)) <= 1 && std::abs(c - int(v.col)) <= 1)) mira_celda(r, c); }
        if (todo) for (int r = std::max(0, int(v.row) - 1); r <= std::min(63, int(v.row) + 1); ++r) for (int c = std::max(0, int(v.col) - 1); c <= std::min(63, int(v.col) + 1); ++c) mira_celda(r, c); }
    else { for (int r = std::max(0, int(v.row) - radio); r <= std::min(63, int(v.row) + radio); ++r) for (int c = std::max(0, int(v.col) - radio); c <= std::min(63, int(v.col) + radio); ++c) mira_celda(r, c); }
    std::sort(vis, vis + nv, [](const V& a, const V& b) { return a.z < b.z; });  // de cerca a lejos: el RDP descarta lo tapado
    mi = (mi + 1) % 6; T3DMat4FP* mt = mats + mi * NM; int pag = -1, dos = -1, fil = 0;
    if (nv > NM) nv = NM;
    // Primero se preparan las que faltan: siempre unas cuantas por imagen, pase lo que pase, y al entrar en el circuito todas.
    const std::uint32_t th = TICKS_READ(); const int minimo = 4; const auto sigue = [&] { return primera || st.hechas < minimo || TICKS_READ() - th < TICKS_FROM_US(TOPE2); };
    for (int i = 0; i < nv; ++i) if (Celda* q = celda[vis[i].c]) q->uso = cuadro;
    for (int i = 0; i < nv; ++i) if (!celda[vis[i].c]) { if (!sigue()) { ++st.faltan; continue; } if (!hornea(t, vis[i].c, v.flag)) { ++st.faltan; break; } }
    if (!st.faltan) {  // por adelantado: lo que se veria desde aqui mirando a otro lado, o las celdas de alrededor
        static int e = 0; for (int k = 0; k < 40 && st.hechas < 2; ++k) {
            int q; if (masc) { if (!vis_n) break; if (++e >= vis_n) e = 0; q = vis_cel[e]; } else { const int lado = 2 * radio + 3; if (++e >= lado * lado) e = 0; const int r = int(v.row) - radio - 1 + e / lado, c = int(v.col) - radio - 1 + e % lado; if (r < 0 || c < 0 || r > 63 || c > 63) continue; q = r * 64 + c; }
            if (esf[q].r < 0) continue; if (Celda* w = celda[q]) { if (masc && w->uso + 5 < cuadro) w->uso = cuadro - 5; continue; } if (!hornea(t, q, v.flag)) break; }
    }
    primera = false;
    // Por tandas de cerca a lejos; dentro de cada tanda, por pagina de texturas para cargar menos veces.
    struct G { std::uint16_t orden; std::uint8_t cel; std::uint8_t n; const T3DVertPacked* p; }; static G gs[2000], gp[400]; int np = 0; constexpr int TANDA = NTANDA;
    const auto pinta = [&](G* gs, int ng) {
        std::sort(gs, gs + ng, [](const G& a, const G& b) { return a.orden != b.orden ? a.orden < b.orden : a.cel < b.cel; }); const int entra = pag;
        for (int k = 0, cel = -1; k < ng; ++k) {
            const G& g = gs[k]; const int pg = (g.orden & 0x3fff) ? (g.orden & 0x3fff) - 1 : entra, d2 = g.orden >> 15;
            if (pag != pg) { pag = pg; carga(pags[pag]); }
            if (const int su = filtro && pags[pag].suave; su != fil) { fil = su; rdpq_sync_pipe(); rdpq_change_other_modes_raw(SOM_SAMPLE_MASK, fil ? SOM_SAMPLE_BILINEAR : SOM_SAMPLE_POINT); }
            if (dos != d2) { dos = d2; t3d_state_set_drawflags(T3DDrawFlags(T3D_FLAG_TEXTURED | T3D_FLAG_DEPTH | (dos ? 0 : T3D_FLAG_CULL_BACK))); }
            if (cel != g.cel) { cel = g.cel; t3d_matrix_set(&mt[cel], false); }
            t3d_vert_load(g.p, 0, g.n * 4); t3d_quad_draw_unindexed(0, g.n);
        }
    };
    for (int i0 = 0; i0 < nv; i0 += TANDA) {
        int ng = 0;
        for (int i = i0; i < std::min(nv, i0 + TANDA); ++i) {
            const int c = vis[i].c; const Celda* q = celda[c]; if (!q || !q->polis) continue;
            float o[3]; centro(c, o); T3DMat4 M{}; for (int a = 0; a < 3; ++a) { for (int b = 0; b < 3; ++b) M.m[b][a] = v.m[a * 3 + b] * (1.0f / 32); M.m[3][a] = v.m[a * 3] * o[0] + v.m[a * 3 + 2] * o[2] + v.m[9 + a]; } M.m[3][3] = 1;
            t3d_mat4_to_fixed(&mt[i], &M); const std::uint8_t* m = masc && vis_de[c] && !(std::abs((c >> 6) - int(v.row)) <= 1 && std::abs((c & 63) - int(v.col)) <= 1) ? vis_reg + vis_de[c] : nullptr; int p = 0;
            for (const Grupo& g : q->g) {
                const std::uint16_t o = std::uint16_t(g.dos << 15 | pags[g.pag].suave << 14 | (g.pag == pag && !g.encima ? 0 : g.pag + 1)); const int fin = p + g.n;
                while (p < fin) {  // tramos seguidos de poligonos que se ven, sin salir de un trozo
                    const Trozo& z = tro[q->t[p >> 3]]; const int tope = std::min(fin, (p | 7) + 1); if (m) while (p < tope && !(m[z.ix[p & 7] >> 3] & 128 >> (z.ix[p & 7] & 7))) ++p; if (p >= tope) continue;
                    const int a = p; ++p; while (p < tope && (!m || (m[z.ix[p & 7] >> 3] & 128 >> (z.ix[p & 7] & 7)))) ++p; const G tr{o, std::uint8_t(i), std::uint8_t(p - a), z.v + (a & 7) * 2}; if (g.encima) { if (np < 400) gp[np++] = tr; } else if (ng < 2000) gs[ng++] = tr; }
            }
        }
        pinta(gs, ng);
    }
    if (np) {  // lo pegado al asfalto, con la profundidad algo mas cerca
        P.m[2][2] -= VENTAJA * CERCA; vp.matProj = P; t3d_viewport_attach(&vp); rdpq_set_scissor(0, techo, 352, suelo); pinta(gp, np);
    }
    if (fil) { rdpq_sync_pipe(); rdpq_change_other_modes_raw(SOM_SAMPLE_MASK | SOM_AA_ENABLE, SOM_SAMPLE_POINT); }
    t3d_tri_sync(); rdpq_sync_pipe(); rdpq_sync_tile(); rdpq_sync_load(); tapa(hor, hor2);
}
bool suave(std::uint32_t src) { return marca[src >> 8 & 2047] >> (src >> 3 & 31) & 1; }
}
