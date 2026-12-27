#include "snd/driver.h"
#include <cstring>
#include <cmath>
#include <libdragon.h>
struct Cierra { Cierra() { disable_interrupts(); } ~Cierra() { enable_interrupts(); } };
namespace spe::snd {
void Driver::start() { Cierra c; if (std::memcmp(ram_ + 0x111, "Titan", 5)) return; chip_.reset(); titan_.bind(ram_, &chip_); titan_.reset(); on_ = true; }
void Driver::stop() { Cierra c; on_ = false; chip_.reset(); }
void Driver::motor2(std::uint8_t n) { Cierra c; if (on_) titan_.motor2(n); }
void Driver::service() { Cierra c; if (on_) titan_.service(); }
void Driver::block(std::int16_t* out, const std::int16_t* cd) { chip_.render(out, cd); if (on_) titan_.run(2 * kBloque); }
void Driver::ronda(std::int16_t* out, const std::int16_t* mus, std::uint8_t* aux, int naux) {
    chip_.render_rsp(out, mus, aux, naux);
    if (on_) titan_.run(2 * kRonda);
}
}
