#pragma once
#include <cstdint>
#include "sat/memory.h"
namespace spe::sat {
void map_default_devices(Memory& mem);
class Vdp1Device final : public Device {
public:
    explicit Vdp1Device(Memory&) : Device("VDP1 regs", 0x18) {}
    void write(std::uint32_t offset, int size, std::uint32_t value) override;
    void vblank();
    std::uint32_t lists = 0, changes = 0;
    bool change_requested = false, erase_requested = false;
};
}
