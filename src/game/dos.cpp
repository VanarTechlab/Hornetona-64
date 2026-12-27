#include "game/dos.h"
#include <algorithm>
#include "fastmem.h"
#include "game/functions.h"
#include "game/game.h"
#include "sat/machine.h"
#include "campo.h"
#include "video.h"
#include <libdragon.h>
std::uint32_t barridos();
namespace spe::game {
void al_menu();  // code_06008.cpp
void lista_dos();  // code_06007.cpp: ordena y manda la lista de una vista
namespace dos {
bool pedido, activo, pausado, dibujada; int segundos; int coche2 = 2, cambio2;
namespace {
// Variables que en el juego son "del jugador" (medidas comparando la memoria antes y despues de cada paso).
constexpr std::uint32_t kVars[][2] = {
    {0x06059f30, 4}, {0x0602fd98, 12}, {0x0605a014, 4}, {0x0605a21c, 4}, {0x0605a228, 4}, {0x0605de3c, 4}, {0x06063e1c, 0x1c}, {0x06063e4c, 0xc0}, {0x06063f10, 0x18},
    {0x06063f44, 4}, {0x06063f4c, 4}, {0x06078654, 4}, {0x06078668, 8}, {0x06078698, 0x1c}, {0x060786b8, 0x14}, {0x0607e940, 12}, {0x0607eaac, 4}, {0x0607eabc, 8}, {0x0607eae4, 4},
    {0x0607ebbc, 4}, {0x0607ebd4, 12}, {0x0607ebec, 4}, {0x0607ebf4, 0x4c}, {0x0607ed88, 4}, {0x06082a24, 4}, {0x06083258, 12}, {0x0608604c, 0x10}, {0x06089594, 8}, {0x060a3df8, 8}};
constexpr int total() { int n = 0; for (const auto& v : kVars) n += int(v[1]); return n; }
alignas(8) std::uint8_t ctx[2][total()]; int puesto = -1; std::uint16_t mando[2][4]; int plazo; bool cortado[2]; int recorte; bool nueva; bool ha_acabado[2], agotado[2]; int final_[2], sitio[2], espera; std::uint32_t antes; int debe;
void copia(int p, bool sale) { std::uint8_t* c = ctx[p]; for (const auto& v : kVars) { auto* m = (std::uint32_t*)sat::Memory::direct(v[0]); auto* k = (std::uint32_t*)c; for (std::uint32_t i = 0; i < v[1] / 4; ++i) if (sale) k[i] = m[i]; else m[i] = k[i]; c += v[1]; } }
void pon(int p) { if (puesto == p) return; if (puesto >= 0) copia(puesto, true); copia(p, false); puesto = p; }
void botones(int p) { for (int i = 0; i < 4; ++i) G<ushort>(0x06063d98 + i * 2) = mando[p][i]; }
void lee() { for (int p = 0; p < 2; ++p) for (int i = 0; i < 4; ++i) mando[p][i] = G<ushort>(0x06063d98 + p * 8 + i * 2).get(); }
std::uint32_t coche(int p) { return p ? kDos : kUno; }

// Coloca el coche 0x0607e940 en su carril (+0x1fc) del trozo de circuito en que esta, como el final de 0x0600e1d4.
void coloca(std::uint32_t o) {
    f_0600ca96(Ptr<int>(0x06078680)); G<uint>(o + 0x10) = G<uint>(0x06078680).get(); G<uint>(o + 0x18) = G<uint>(0x06078688).get();
    const int cell = f_06006838(G<int>(o + 0x10).get(), G<int>(o + 0x18).get()); SatStack frame; const auto face = frame.alloc<undefined2>(4); f_06027ede(cell, Ptr<int>(o + 0x10), face);
    G<int>(o + 0x1c) = G<short>(0x0607868c).get(); G<int>(o + 0x20) = G<short>(0x0607868e).get(); G<int>(o + 0x24) = G<short>(0x06078690).get();
    for (const std::uint32_t k : {0x30u, 0x34u, 0x28u, 0x1b0u}) G<uint>(o + k) = G<uint>(o + 0x20).get();
}

// --- Dibujo de una vista
constexpr int kBanco = 1;  // juego de texturas del coche del jugador 2: las mismas figuras con otra paleta
void modelo(int v, std::uint16_t flag) { f_06032158(P<uint>(G<uint>(0x0606212c + v * 4).get()), G<int>(0x060621d8 + v * 4).get()); f_06031df4(int(G<uint>(0x060620d8 + v * 4).get()), flag, G<int>(0x06062180 + v * 4).get()); }
void postura(std::uint32_t o) {
    f_06027080(); f_060270f2(G<uint>(o + 0x10).get(), G<uint>(o + 0x14).get() + G<uint>(o + 0x1b4).get(), G<uint>(o + 0x18).get());
    f_060271a2(0x8000 + G<int>(o + 0x20).get()); f_060271ee(-G<int>(o + 0x24).get()); f_06027158(-G<int>(o + 0x1c).get());
    if (G<int>(o + 0x1bc).get() + G<int>(o + 0xb8).get() != 0) { f_060271a2(-G<int>(o + 0x1cc).get() - G<int>(o + 0x1d8).get()); f_060271ee(-G<int>(o + 0x1d0).get()); f_06027158(-G<int>(o + 0x1c8).get()); }
}
void baja() { G<uint>(0x0608a52c) = G<uint>(0x0608a52c).get() - 0x30; }
void heroe(int p) { const ushort b = G<ushort>(0x06089e44).get(); if (p) G<ushort>(0x06089e44) = kBanco; f_0600afb2(); G<ushort>(0x06089e44) = b; }
void coches_vista(int p) {
    const std::uint32_t n = G<uint>(0x0607ea98).get(), otro = coche(!p);
    for (std::uint32_t i = 0; i < n; ++i) {
        const std::uint32_t o = kUno + i * 0x268; if (o == coche(p)) continue; const std::uint8_t f = G<byte>(o + 1).get(); if (!(f & 0xe0)) continue;
        if (o == otro) {
            const int d = std::abs(G<int>(o + 0x10).get() - G<int>(coche(p) + 0x10).get()) + std::abs(G<int>(o + 0x18).get() - G<int>(coche(p) + 0x18).get());
            if (d < (recorte > 1 ? 0xa0000 : 0x160000)) {  // el otro jugador, de cerca: su propio coche
                const uint yo = G<uint>(0x0607e944).get(), lean = G<uint>(0x06078668).get(), ve = G<uint>(0x06059f30).get(); G<uint>(0x0607e944) = o; G<uint>(0x06078668) = 0; G<uint>(0x06059f30) = 1;
                heroe(!p); G<uint>(0x0607e944) = yo; G<uint>(0x0607e940) = yo; G<uint>(0x06078668) = lean; G<uint>(0x06059f30) = ve; continue;
            }
        }
        {   // casi encima de la camara: el modelo sencillo se deshace en trozos sueltos, mejor no pintarlo
            const auto* m = (const sat::u32a*)sat::Memory::direct(G<uint>(0x0608a52c).get()); std::int64_t z = std::int32_t(sat::be32(m[11])); for (int a = 0; a < 3; ++a) z += std::int64_t(std::int32_t(sat::be32(m[6 + a]))) * G<int>(o + 0x10 + a * 4).get() >> 16;
            if (z < 0x80000) continue;
        }
        postura(o); const std::uint32_t k = G<byte>(0x06047fc4 + i).get(); const ushort flag = G<ushort>(0x06089e44 + 2 * k).get();
        if (f & 0x40) { if (G<int>(o + 0x1bc).get() < 1) modelo(10, G<ushort>(0x06089e48).get()); modelo(11, flag); } else modelo(12, flag);
        baja();
    }
}
// Las marcas de cercania de los rivales (0x03e00000) se calculan para cada vista, pero la simulacion las usa despues: a un
// coche sin marca el juego le pone la altura a 0 (queda bajo el asfalto). Al simular valen las de los dos jugadores.
std::uint32_t cerca1[40];
void cercania(int p) {
    if (p == 0) for (std::uint32_t i = 0; i < 40; ++i) cerca1[i] = G<uint>(kUno + i * 0x268).get() & 0x03e00000;
}
void junta() { const std::uint32_t n = std::min<uint>(G<uint>(0x0607ea98).get(), 40); for (std::uint32_t i = 0; i < n; ++i) G<uint>(kUno + i * 0x268) = G<uint>(kUno + i * 0x268).get() | cerca1[i]; }
void dibuja(int p) {
    campo::todo = true;
    f_0600d50c(); cercania(p);
    const std::uint32_t top = G<uint>(0x0608a52c).get() + 0x30; G<uint>(0x0608a52c) = top; f_06027630(int(top), int(G<uint>(0x06089edc).get()), 0x30);
    heroe(p); coches_vista(p); f_06006cdc(); f_060058fa(); f_06006868();
    G<uint>(0x0608a52c) = G<uint>(0x0608a52c).get() - 0x30;
    lista_dos();
    static int corte[2] = {40, 40}; const int v = G<int>(0x06063e1c).get(), quiere = v >= 3 ? 40 : v == 2 ? 52 : 44; corte[p] += quiere > corte[p] ? 1 : quiere < corte[p] ? -1 : 0;
    video::vista(p, G<int>(0x060a3df8).get() >> 16, G<int>(0x060a3dfc).get() >> 16, corte[p]);
}
void acaba(int p, bool tiempo) { if (ha_acabado[p]) return; ha_acabado[p] = true; agotado[p] = tiempo; final_[p] = G<int>(0x060786b0).get(); sitio[p] = G<int>(coche(p) + 0x224).get(); }
// Quien ya ha terminado sigue rodando tranquilo por el centro (o se para, si se le acabo el tiempo).
void piloto(int p) {
    const std::uint32_t o = coche(p); const int n = G<int>(0x0607ea9c).get() + 1; const std::uint32_t q = G<uint>(0x0607eb88).get() + std::uint32_t((G<int>(o + 0x1ec).get() + 3) % n * 8 + 3) * 16;
    const int rumbo = std::int16_t(-f_0602744c(G<int>(q).get() - G<int>(o + 0x10).get(), G<int>(q + 4).get() - G<int>(o + 0x18).get())), d = std::int16_t(rumbo - G<int>(o + 0x20).get()), v = G<int>(o + 8).get();
    uint b = 0; if (agotado[p]) b = v > 0 ? G<ushort>(0x0608188e).get() : 0; else if (v < 140) b = G<ushort>(0x0608188c).get();
    if (d > 0x180) b |= 0x4000; else if (d < -0x180) b |= 0x8000;
    G<ushort>(0x06063d98) = ushort(b); G<ushort>(0x06063d9a) = 0;
}
// El motor del jugador 2: el mismo calculo de tono que f_0602f7ea, y sus cambios de marcha.
void motor2(std::uint32_t o) {
    const int t = std::clamp(G<int>(o + 0xe4).get(), 0x708, 0x2134), n = f_0602eccc(0x14b4, int(std::uint32_t((t - 0x708) << 8) >> 1)); sat::machine().sound.motor2(std::uint8_t(std::clamp(n, 1, 0x7f)));
    if (G<byte>(0x06083255).get() == 0 && G<int>(o + 0x1bc).get() == 0) { const bool alt = G<byte>(0x0605d241).get() != 0; const int c = G<short>(o + 0x166).get(); if (c == 10) f_0601d5f4(0, alt ? 0xae1142ff : 0xae111eff); else if (c == 3) f_0601d5f4(0, alt ? 0xae1140ff : 0xae111cff); }
}
void paso() {
    const bool corre = G<uint>(0x0607ead0).get() == 0; if (corre) G<uint>(0x0607ebd0) = G<uint>(0x0607ebd0).get() + 1;
    pon(0); if (G<uint>(0x0607ead8).get() == 2) f_06033bc8();
    for (int p = 0; p < 2; ++p) {
        pon(p); botones(p); G<uint>(0x0607ed88) = 8;
        if (!ha_acabado[p]) {
            if (corre && G<byte>(0x06085ff4).get() == 0) { G<int>(0x0607eaac) = G<int>(0x0607eaac).get() - 1; if (G<int>(0x0607eaac).get() < 1) acaba(p, true); }
            f_0600e4f2(); if (G<uint>(0x0607ebf4).get() & 1) { G<uint>(0x0607ebf4) = 0; acaba(p, false); }
        } else { piloto(p); f_0600e4f2(); G<uint>(0x0607ebf4) = 0; }
        G<uint>(0x0607e940) = coche(p); f_0600a8bc();
        if (p == 0) { if (G<byte>(0x06083255).get() == 0) f_0602f7ea(); else f_06034900(); f_0602f99c(); }
        else motor2(coche(p));
    }
    pon(0); f_0600e0c0(); f_0600a914(); f_0600d37c(); f_0600d3c4();
    for (int p = 0; p < 2; ++p) { pon(p); botones(p); f_0600bb94(); for (int i = 1; i < 4; ++i) if (i != 3) mando[p][i] = 0; }  // las pulsaciones nuevas valen para un solo paso
    if (ha_acabado[0] && ha_acabado[1]) ++espera;
    else if (ha_acabado[0] || ha_acabado[1]) {  // en cuanto uno llega a la meta, al otro le quedan 10 segundos (si al primero se le acabo el tiempo, el otro corre hasta el final)
        const int q = ha_acabado[0]; if (!agotado[!q] && --plazo <= 0) { pon(q); acaba(q, false); cortado[q] = true; }
    }
}
}  // namespace
std::uint32_t valor(int p, std::uint32_t a);
Panel panel(int p) {
    const std::uint32_t o = coche(p); const auto V = [&](std::uint32_t a) { return int(valor(p, a)); };
    Panel r{}; r.puesto = (ha_acabado[p] ? sitio[p] : G<int>(o + 0x224).get()) + 1; r.vueltas = G<int>(0x06063f28).get(); r.vuelta = std::min(V(0x06063f24) + 1, r.vueltas); r.millas = G<uint>(0x06078644).get() == 0; r.vel = r.millas ? int((G<uint>(o + 8).get() * 0x9f1au) >> 16) : G<int>(o + 8).get();  /* la misma unidad que a un jugador */ r.tiempo = G<byte>(0x06085ff4).get() ? -1 : (V(0x0607eaac) + 19) / 20;
    r.marcha = G<ushort>(o + 0xde).get() + 1; r.manual = G<ushort>(o + 0x9c).get() != 0; r.fin = ha_acabado[p] ? agotado[p] ? 2 : cortado[p] ? 3 : 1 : 0; r.total = final_[p]; r.mejor = G<int>(o + 0x240).get(); r.contra = G<ushort>(0x0607869a).get(); r.ultima = V(0x0607eac0) > 0 ? G<int>(o + 0x220).get() : 0; return r;
}
// Mapa: los puntos del carril central de cada tramo (los mismos que siguen los rivales), encajados en un cuadro. Se calcula una vez por circuito.
const Mapa& mapa(int lado) {
    static Mapa m; static std::uint32_t base = 0, tramos = 0; static float x0, z0, e; static int dx, dy;
    const std::uint32_t b = G<uint>(0x0607eb88).get(), n = G<uint>(0x0607ea9c).get() + 1; // Girado como el mapa de un jugador: el intermedio con el norte arriba; los otros dos, un cuarto de vuelta.
    const bool gira = G<uint>(0x0607ead8).get() != 1; const auto gir = [&](int x, int z, int c) { return gira ? float(c ? -x : -z) : float(c ? -z : x); };
    const auto X = [&](std::uint32_t k, int c) { const std::uint32_t a = b + (k % n * 8 + 3) * 16; return gir(G<int>(a).get(), G<int>(a + 4).get(), c); };
    if (b != base || n != tramos) {
        base = b; tramos = n; m.n = 0; if (!b || n < 4 || n > 5000) { m.n = 0; return m; }
        float x1 = -1e12f, z1 = -1e12f; x0 = z0 = 1e12f; for (std::uint32_t k = 0; k < n; ++k) { const float x = X(k, 0), z = X(k, 1); x0 = std::min(x0, x); x1 = std::max(x1, x); z0 = std::min(z0, z); z1 = std::max(z1, z); }
        e = float(lado - 1) / std::max(x1 - x0, z1 - z0); dx = int((lado - 1 - (x1 - x0) * e) / 2); dy = int((lado - 1 - (z1 - z0) * e) / 2);
        for (std::uint32_t k = 0; k < n; ++k) { const float ax = (X(k, 0) - x0) * e, ay = (X(k, 1) - z0) * e, bx = (X(k + 1, 0) - x0) * e, by = (X(k + 1, 1) - z0) * e; const int p = 1 + int(std::max(std::abs(bx - ax), std::abs(by - ay)));
            for (int i = 0; i < p; ++i) { const int x = dx + int(ax + (bx - ax) * i / p + 0.5f), y = dy + int(ay + (by - ay) * i / p + 0.5f); if (m.n && m.x[m.n - 1] == x && m.y[m.n - 1] == y) continue; if (m.n < 400) { m.x[m.n] = std::uint8_t(x); m.y[m.n++] = std::uint8_t(y); } } }
    }
    for (int p = 0; p < 2; ++p) { const std::uint32_t o = coche(p); const int wx = G<int>(o + 0x10).get(), wz = G<int>(o + 0x18).get(); m.cx[p] = std::clamp(dx + int((gir(wx, wz, 0) - x0) * e + 0.5f), 0, lado - 1); m.cy[p] = std::clamp(dy + int((gir(wx, wz, 1) - z0) * e + 0.5f), 0, lado - 1); }
    if (std::abs(m.cx[0] - m.cx[1]) < 9 && std::abs(m.cy[0] - m.cy[1]) < 10) { const int c = (m.cx[0] + m.cx[1]) / 2; m.cx[0] = c - 5; m.cx[1] = c + 5; }  // juntos: una ficha al lado de la otra
    return m;
}
void cambia(int p) { pon(p); }
std::uint32_t valor(int p, std::uint32_t a) { const std::uint8_t* k = ctx[p]; if (puesto != p) for (const auto& v : kVars) { if (a >= v[0] && a < v[0] + v[1]) return sat::be32(*(const std::uint32_t*)(k + (a - v[0]))); k += v[1]; } return G<uint>(a).get(); }
bool gana(int p) { return ha_acabado[p] && !agotado[p] && (!ha_acabado[!p] || agotado[!p] || (!cortado[p] && (cortado[!p] || sitio[p] < sitio[!p]))); }
int cuenta(int p) { return !ha_acabado[p] && ha_acabado[!p] && !agotado[!p] ? (plazo + 19) / 20 : -1; }
int estado() { return ha_acabado[0] && ha_acabado[1]; }
bool mando2() {
    if (joypad_is_connected(JOYPAD_PORT_2)) return true; video::aviso("CONNECT CONTROLLER 2", 1); return false;
}
bool eligiendo; int coche1; Eleccion elec[2];
// Eleccion de coche a pantalla partida: ocupa los estados 9 a 11 de la seleccion del juego. Devuelve falso si no es el caso.
bool seleccion() {
    static bool antes_; static std::uint32_t reloj, hechos; const int e = G<byte>(0x0607887f).get(); eligiendo = pedido && e == 9; if (!eligiendo) { antes_ = false; return false; }
    const bool n64 = G<byte>(0x06085ff4).get() != 0; int* coche_[2] = {&coche1, &coche2}; static int cambio1; int* cambio_[2] = {&cambio1, &cambio2};
    if (!antes_) { antes_ = true; elec[0].listo = elec[1].listo = false; reloj = barridos(); hechos = 0; if (coche1 == coche2) coche2 = (coche1 + 2) % 10; }
    const std::uint32_t v = barridos(); const int n = std::clamp(int(v - reloj), 1, 10); reloj = v; G<int>(0x0607ebcc) = std::max(0, G<int>(0x0607ebcc).get() - n); G<short>(0x06078878) = short(G<short>(0x06078878).get() + 0x100 * n);
    const bool fuera = G<int>(0x0607ebcc).get() == 0;
    for (int p = 0; p < 2; ++p) {
        const uint b = G<ushort>(p ? 0x06063da2 : 0x06063d9a).get(); Eleccion& q = elec[p]; int& c = *coche_[p]; int& t = *cambio_[p]; const int otro = *coche_[!p];
        if (!q.listo) {
            const int d = b & 0x8000 ? 1 : b & 0x4000 ? -1 : 0; if (d) { c = (c + d + 10) % 10; if (c == otro) c = (c + d + 10) % 10; }
            if (n64) t = c & 1; else if (b & 0x3000) t = !t;
            if ((b & 0xa00) || fuera) { q.listo = true; f_0601d5f4(0, 0xab1101ff); }
            else if ((b & 0x100) && !hechos) { if (p == 0) { G<byte>(0x0607887f) = 0; eligiendo = antes_ = false; return false; } }
        } else if ((b & 0x100) && !hechos) q.listo = false;
        q.coche = c; q.cambio = t; const auto letra = [&](std::uint32_t tabla) { return n64 ? char(G<byte>(G<uint>(tabla + std::uint32_t(c) * 4).get()).get()) : char(0); }; q.acel = letra(0x0605ab28); q.agarre = letra(0x0605ab60);
    }
    if (elec[0].listo && elec[1].listo) {
        if (!hechos) { hechos = 1; G<uint>(0x0607eadc) = G<uint>(0x06078868) = uint(coche1); G<uint>(0x0607eab8) = uint(cambio1); G<uint>(0x0607eae0) = 0; G<ushort>(0x06063f42) = 0; f_06010b54(); }
        else if ((hechos += n) > 60) { eligiendo = antes_ = false; G<byte>(0x0607887f) = 0xc; f_0602853e(0xc); f_0602853e(4); G<uint>(0x0607ebcc) = 0x14; return false; }
    }
    for (int p = 0; p < 2; ++p) {
        f_0602766c(G<uint>(p ? 0x06078880 : 0x06078884).get(), G<uint>(0x0605d05c + std::uint32_t(*coche_[p]) * 4).get(), 0xc0);  // la pintura de cada uno
        const uint g = G<uint>(0x060788a0).get(); G<uint>(0x060788a0) = 0; f_06010d94(p, uint(-0x18000), 0xffff4000, 0x58000); G<uint>(0x060788a0) = g; lista_dos();
        video::vista_coche(p);
    }
    segundos = G<int>(0x0607ebcc).get() / 60;
    video::fin_coches(); dibujada = true;
    f_06026ce0(); G<uint>(0x06059f44) = 0; dibujada = false; return true;
}
int coches() { return G<int>(0x0607ea98).get(); }
void prepara() { activo = pedido; if (!activo) return; puesto = -1; G<uint>(0x0607ea98) = std::min<uint>(G<uint>(0x0607ea98).get(), 12 /* rivales */ + 2); G<uint>(0x0607eae0) = 0; }
void empieza() {
    if (!activo) return;
    const uint uno = G<uint>(0x0607e944).get(); const bool c0 = G<uint>(0x0607ead8).get() == 0;
    // El jugador 2 sale junto al 1, en el carril de al lado.
    G<uint>(0x0607e940) = kDos; G<uint>(kDos + 4) = 0; f_0600e1d4(); G<uint>(kDos + 4) = 1; G<uint>(kDos + 0x1fc) = G<uint>(kDos + 0x1f8) = G<uint>(kUno + 0x1fc).get() == 0x580 ? 0x180 : 0x580; coloca(kDos);
    for (const std::uint32_t o : {0x74u, 0x90u}) G<uint>(kDos + o) = 0x38;
    G<ushort>(kDos + 0x9c) = ushort(cambio2); G<ushort>(kDos + 0x9e) = G<ushort>(kUno + 0x9e).get(); { const bool n64 = G<byte>(0x06085ff4).get() != 0; G<ushort>(kDos + 0x7c) = ushort(n64 ? coche2 : cambio2); if (!n64) G<ushort>(kUno + 0x7c) = ushort(G<uint>(0x0607eab8).get()); }  /* en Arcade el color no cambia el coche: solo cuenta automatico o manual */ G<ushort>(kDos + 0xdc) = G<ushort>(kDos + 0xde) = c0 ? 3 : 0;
    for (std::uint32_t k = 0; k < 4; ++k) G<uint>(kDos + 0x120 + k * 4) = 1;
    f_06010a5c(coche2);  // el color de su coche: el juego ya guarda un segundo juego de texturas con otra paleta (banco 1)
    G<uint>(0x0607e940) = uno; f_0600d280();
    G<uint>(0x0607ebf4) = 0; copia(0, true); G<uint>(0x0607e944) = G<uint>(0x0607e940) = kDos; G<byte>(0x0607ebbc) = 1; G<uint>(0x06063ef0) = G<uint>(kDos + 0x20).get(); copia(1, true); copia(0, false); puesto = 0;
    for (int p = 0; p < 2; ++p) { ha_acabado[p] = agotado[p] = cortado[p] = false; plazo = 200; final_[p] = sitio[p] = 0; } espera = 0; antes = barridos(); debe = 0; nueva = true;
}
void salida() {
    if ((G<ushort>(0x06063d9a).get() | G<ushort>(0x06063da2).get()) & 0x800) { G<uint>(0x0607eacc) = 15; G<uint>(0x0605ad10) = 0x12; }
    G<int>(0x0607ebcc) = G<int>(0x0607ebcc).get() - 1; lee(); const bool c0 = G<uint>(0x0607ead8).get() == 0;
    for (int p = 0; p < 2; ++p) {
        pon(p); botones(p); G<uint>(0x0607ed88) = 8; f_060302c6(); f_0602eff0(); f_0602f0e8(); G<uint>(0x0607e940) = coche(p); f_0600e99c();
        if (!c0) f_0600c302();
    }
    pon(0); botones(0); f_0600e0c0();
    if (c0 ? G<uint>(0x0607ead0).get() == 0 : G<uint>(0x0607ebcc).get() == 0) G<uint>(0x0605ad10) = 0x10;
    if (G<byte>(0x06083255).get() == 0) f_0602f7ea(); else f_06034900(); motor2(coche(1));
    f_06012198(); const int modo = G<byte>(0x06078654).get();
    if (modo == 1) { f_0600bb94(); f_060053ac(Ptr<int>(0x06063ef8), Ptr<int>(0x06063eec), G<uint>(0x06063e24)); } else f_060055bc();
    f_0600bffc(); f_060078dc(); antes = barridos(); debe = 0;
}
void carrera() {
    if (G<byte>(0x06078636).get()) {  // primer cuadro: se acaba la presentacion y cada uno pasa a su camara
        G<byte>(0x06078636) = 0; G<uint>(0x0605b714) = 0; f_0601d5f4(0, 0xae110fff);
        for (int p = 0; p < 2; ++p) { pon(p); G<byte>(0x06078654) = 1; G<uint>(0x06063ef0) = G<uint>(coche(p) + 0x30).get(); G<uint>(0x06063e20) = 3; }
    }
    lee();
    pausado = false; const uint nuevo = mando[0][1] | mando[1][1];
    if (estado()) {  // han acabado los dos: otra carrera igual, o al menu
        if (espera > 30 && (nuevo & 0xa00)) { pon(0); f_060192ca(); activo = false; G<uint>(0x0605ad08) = 1; G<uint>(0x0605ad10) = 0xe; G<uint>(0x0605b6d8) = G<uint>(0x0605b6d8).get() | 0x80000000u; return; }
        if (espera > 30 && (nuevo & 0x100)) { pon(0); f_060192ca(); al_menu(); return; }
    } else if (nuevo & 0x800) { pausado = true; pon(0); G<uint>(0x0607eacc) = 0x11; G<uint>(0x0605ad10) = 0x12; }
    // La carrera va a 20 pasos por segundo; si el dibujo no llega, se dan dos o tres pasos seguidos y no se ralentiza.
    {   // si las imagenes tardan mas de la cuenta (menos de unas 14 por segundo) se quita distancia y modelos; vuelve solo
        static float m = 3; static int q; if (nueva) { nueva = false; m = 3; q = 0; recorte = 0; } m += (std::min(float(barridos() - antes), 8.0f) - m) * 0.2f;  /* tope: una pausa no cuenta */ if (++q > 6) { if (m > 4.3f && recorte < 3) { ++recorte; q = 0; } else if (m < 3.5f && recorte > 0) { --recorte; q = -14; } }
        campo::recorte = recorte;
    }
    const std::uint32_t v = barridos(); debe += int(v - antes); antes = v; int n = std::clamp((debe + 1) / 3, 1, 3); debe = std::clamp(debe - n * 3, -3, 3);
    for (int i = 0; i < n; ++i) paso();
    for (int p = 0; p < 2; ++p) { pon(p); f_0600a33c(); f_060053ac(Ptr<int>(0x06063ef8), Ptr<int>(0x06063eec), G<uint>(0x06063e24)); dibuja(p); }
    pon(0); junta();
    campo::todo = false; video::fin_vistas();
    G<uint>(0x0605a008) = 0; G<uint>(0x060620d0) = 0;
    G<uint>(0x0605b6d8) = G<uint>(0x0605b6d8).get() | 0x20000004; f_06026ce0(); G<uint>(0x0606bdf8) = G<uint>(0x06059f44).get(); G<uint>(0x06059f44) = 0;
}
}  // namespace dos
}  // namespace spe::game
