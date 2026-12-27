#include "vibra.h"
#include "game/dos.h"
#include <libdragon.h>
#include <algorithm>
#include <cstdlib>
#include "sat/machine.h"
extern "C" void joybus_accessory_write_async(int port, uint16_t addr, const uint8_t* data, joybus_callback_t callback, void* ctx);
namespace vibra {
bool activa = true;
struct Pak { bool motor, puesto; int fuerte, golpe, prueba, repite, fase; std::uint32_t choques, giro, roce, muro; }; static Pak paks[2]; static int q;  // q: mando que se esta tratando
#define motor paks[q].motor
#define puesto paks[q].puesto
#define fuerte paks[q].fuerte
#define golpe paks[q].golpe
#define prueba paks[q].prueba
#define repite paks[q].repite
#define fase paks[q].fase
#define choques paks[q].choques
#define giro paks[q].giro
#define roce paks[q].roce
#define muro paks[q].muro
// Ordenes directas al Pak: no dependen de lo que conteste (algunos responden mal y la biblioteca los da por quitados).
static void orden(std::uint16_t dir, std::uint8_t v) { alignas(8) static std::uint8_t d[32]; for (auto& x : d) x = v; joybus_accessory_write_async(q, dir, d, [](std::uint64_t*, void*) {}, nullptr); }
static void pon(bool x) {
    if (x == motor && (!x || ++repite < 10)) return;  // encendido: la orden se repite por si se pierde una
    motor = x; repite = 0; orden(0xC000, x);
}
bool hay() { return joypad_get_accessory_type(joypad_port_t(q)) == JOYPAD_ACCESSORY_TYPE_RUMBLE_PAK; }
static void para1() { fuerte = golpe = prueba = fase = 0; if (motor) { motor = false; orden(0xC000, 0); orden(0xC000, 0); } }
static void ensaya1() { if (hay()) { orden(0x8000, 0x80); prueba = 40; } }
void para() { for (q = 0; q < 2; ++q) para1(); q = 0; }
void ensaya() { for (q = 0; q < 2; ++q) ensaya1(); q = 0; }
// Una vez por campo. El motor solo sabe encenderse y apagarse: la fuerza se da con la parte del tiempo que esta encendido.
static void campo1() {
    auto& m = spe::sat::machine(); const auto R = [&](std::uint32_t a) { return m.mem.r32(a); };
    if (!hay()) { puesto = false; motor = false; return; }
    if (!puesto) { puesto = true; ensaya1(); }  // recien puesto (o al encender): dos tercios de segundo, para saber que va
    if (prueba) { pon(--prueba > 0); return; }
    if (!activa || R(0x0605ad10) != 0x11) { if (motor || fuerte || golpe) para1(); return; }
    const auto J = [&](std::uint32_t a) { return spe::game::dos::activo ? spe::game::dos::valor(q, a) : R(a); };  // variables de ese jugador
    const std::uint32_t o = J(0x0607e944); if (o < 0x06078900 || o > 0x0607e800) return;
    const int v = int(R(o + 8)), giros = std::abs(int(R(o + 0x40))), cola = std::abs(int(R(o + 0x5c))); const std::uint32_t ru[4] = {R(o + 0x120), R(o + 0x124), R(o + 0x128), R(o + 0x12c)};
    int pasto = 0, arcen = 0; for (auto r : ru) { pasto += (r & 4) != 0; arcen += (r & 2) != 0; }
    // Golpes: duran un momento aunque la causa ya haya pasado.
    const std::uint32_t ch = R(o + 0x1d4), gi = R(o + 0x1bc), ro = J(0x0602fd98) & 0xffffff00, mu = J(0x06089594) >> 16 & 0xff;
    if (ch != choques || (gi && !giro)) { if (ch) fuerte = 60; }                     // choque de verdad: un segundo seguido
    if (ro && !roce) golpe = std::max(golpe, ro & 0xff00 ? 26 : 18);                  // otro coche: mas largo si es de frente
    if (mu && !muro) golpe = std::max(golpe, v > 100 ? 26 : 15);                        // primer toque con el muro
    choques = ch; giro = gi; roce = ro; muro = mu;
    float f = 0;
    if (v > 15) {
        if (pasto) f = std::max(f, 0.55f + 0.05f * pasto + std::min(v, 160) * 0.0012f);
        else if (arcen) f = std::max(f, 0.50f);
        const float lat = float(v) * float(giros); if (lat > 300000) f = std::max(f, std::min(0.63f, 0.38f + (lat - 300000) * 8e-7f));   // curva cerrada
        if (v > 40 && cola > 1500) f = std::max(f, std::min(1.0f, 0.63f + float(cola - 1500) * 1.2e-4f));                                 // se va de atras
        if (mu) f = std::max(f, 0.85f);                                                 // rozando el muro
    }
    if (fuerte) { --fuerte; f = 1; } else if (golpe) { --golpe; f = 1; } else if (gi) f = std::max(f, 0.75f);  // dando vueltas tras el choque
    // De cada 8 campos, encendido al menos 3 seguidos (50 ms): con menos, el motor no llega a arrancar.
    fase = (fase + 1) & 7; const int n = f <= 0 ? 0 : std::max(3, int(f * 8 + 0.5f)); pon(fase < n);
}
void campo() { campo1(); q = 1; if (spe::game::dos::activo || motor || puesto) campo1(); q = 0; }
}
