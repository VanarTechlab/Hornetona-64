// Sonido del port: el controlador Titan de Hornet sobre el chip de inc/snd/scsp.h.
#pragma once
#include <cstdint>
#include "snd/scsp.h"
#include "snd/titan.h"
namespace spe::snd {
inline constexpr std::uint32_t kSoundRamSize = 0x80000;
class Driver {
public:
    explicit Driver(std::uint8_t* ram) : ram_(ram), chip_(ram) {}
    void start(); void stop();
    void service();                                     // desde el juego (buzon)
    void block(std::int16_t* out, const std::int16_t* cd);  // desde la interrupcion: 32 muestras estereo a 22050 Hz
    void motor2(std::uint8_t n);                        // tono del motor del jugador 2 (0 = callado)
    void vol(int v) { chip_.volumen = v; }
    void ronda(std::int16_t* out, const std::int16_t* mus, std::uint8_t* aux, int naux);  // lo mismo en el RSP: 96 muestras
    const Scsp& chip() const { return chip_; }
private:
    std::uint8_t* ram_; Scsp chip_; Titan titan_; bool on_ = false;
};
}
