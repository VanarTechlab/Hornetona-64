#include <cstdio>
#include <cstdlib>
#include "sat/bios.h"
#include "sat/devices.h"
#include "sat/machine.h"
#include "sat/scu.h"
namespace spe::sat {
alignas(16) std::uint8_t g_wram_h[kWramHSize];
std::uint8_t* g_seg[128];
alignas(16) static std::uint8_t g_wram_l[kWramLSize], g_v1[kVdp1VramSize], g_v2[kVdp2VramSize], g_cram[kVdp2CramSize],
    g_stk[kPortStackSize], g_snd[kSoundRamSize];
std::uint32_t Device::reg(std::uint32_t o, int size) const { std::uint32_t v = 0; for (int i = 0; i < size; ++i) v = (v << 8) | (o + i < regs_.size() ? regs_[o + i] : 0); return v; }
void Device::set_reg(std::uint32_t o, int size, std::uint32_t v) { for (int i = size - 1; i >= 0; --i, v >>= 8) if (o + i < regs_.size()) regs_[o + i] = std::uint8_t(v); }
std::uint32_t Device::read(std::uint32_t o, int s) { return reg(o, s); }
void Device::write(std::uint32_t o, int s, std::uint32_t v) { set_reg(o, s, v); }
struct MapE { std::uint32_t base, size; std::uint8_t* plain; Device* dev; };
static std::vector<MapE>& maps() { static std::vector<MapE> v; return v; }
#define maps_ maps()
Memory::Memory() : wram_h{g_wram_h, kWramHSize}, wram_l{g_wram_l, kWramLSize}, vdp1_vram{g_v1, kVdp1VramSize}, vdp1_fb{nullptr, 0},
    vdp2_vram{g_v2, kVdp2VramSize}, vdp2_cram{g_cram, kVdp2CramSize}, sound_ram{g_snd, sizeof g_snd}, backup{nullptr, 0}, port_stack{g_stk, kPortStackSize} {
    auto add = [&](std::uint32_t b, Img i) { maps_.push_back({b, std::uint32_t(i.n), i.p, nullptr}); };
    add(kPortStackBase, port_stack); add(kWramHBase, wram_h); add(kWramLBase, wram_l); add(kVdp1VramBase, vdp1_vram);
    add(kVdp2VramBase, vdp2_vram); add(kVdp2CramBase, vdp2_cram); add(kSoundRamBase, sound_ram);
    g_seg[0x60] = g_wram_h; g_seg[0x02] = g_wram_l; g_seg[0x5C] = g_v1; g_seg[0x5E] = g_v2; g_seg[0x7E] = g_stk;
}
void Memory::map_device(std::uint32_t base, std::unique_ptr<Device> d) { maps_.push_back({base, std::uint32_t(d->regs().size()), nullptr, d.get()}); devices_.push_back(std::move(d)); }
const Memory::Mapping* Memory::find(std::uint32_t p, std::uint32_t len) { for (auto& m : maps_) if (p >= m.base && p - m.base + len <= m.size) return (const Mapping*)&m; return nullptr; }
Device* Memory::device_at(std::uint32_t p) { auto* m = find(physical(p), 1); return m ? m->dev : nullptr; }
std::uint8_t* Memory::host(std::uint32_t a, std::uint32_t len) { auto* m = find(physical(a), len); return m && m->plain ? m->plain + (physical(a) - m->base) : nullptr; }
std::uint32_t Memory::io_read(std::uint32_t a, int size) {
    const std::uint32_t p = physical(a);
    if (auto* m = find(p, std::uint32_t(size))) {
        if (m->dev) return m->dev->read(p - m->base, size);
        std::uint32_t v = 0; for (int i = 0; i < size; ++i) v = v << 8 | m->plain[p - m->base + i]; return v;
    }
    if (p + std::uint32_t(size) <= kBiosVectorBytes) { const std::uint32_t w = bios_rom_vector(p / 4), sh = 8 * (4 - (p & 3) - std::uint32_t(size)); return size == 4 ? w : (w >> sh) & ((1u << (8 * size)) - 1); }
    if (p >= kBackupBase && p < kBackupBase + kBackupSize) return 0;  // la partida va por la biblioteca, nunca directa
    if (p >= kSoundRamBase && p < kSoundRamBase + kSoundRamSize) return 0;  // bancos de sonido: aun no estan
    char b[80]; std::snprintf(b, sizeof b, "lectura sin mapa %d en %08X", size, (unsigned)a); fatal(b);
}
void Memory::io_write(std::uint32_t a, int size, std::uint32_t v) {
    const std::uint32_t p = physical(a);
    if (auto* m = find(p, std::uint32_t(size))) {
        if (m->dev) return m->dev->write(p - m->base, size, v);
        for (int i = size - 1; i >= 0; --i, v >>= 8) m->plain[p - m->base + i] = std::uint8_t(v);
        return;
    }
    if (p >= kBackupBase && p < kBackupBase + kBackupSize) return;
    if (p >= kSoundRamBase && p < kSoundRamBase + kSoundRamSize) return;
    char b[80]; std::snprintf(b, sizeof b, "escritura sin mapa %d en %08X", size, (unsigned)a); fatal(b);
}
class Smpc final : public Device { public: Smpc() : Device("SMPC", 0x80) {}
    void write(std::uint32_t o, int s, std::uint32_t v) override { Device::write(o, s, v); if (o + std::uint32_t(s) - 1 == 0x1f) { if ((v & 0xff) == 6) machine().sound.start(); if ((v & 0xff) == 7) machine().sound.stop(); set_reg(0x5f, 1, v & 0xff); set_reg(0x61, 1, 0x40); set_reg(0x63, 1, 0); } } };
void (*g_on_draw)() = nullptr;
static void drew(std::uint32_t& l) { ++l; if (g_on_draw) g_on_draw(); }
void Vdp1Device::write(std::uint32_t o, int s, std::uint32_t v) {
    Device::write(o, s, v); const std::uint32_t last = o + std::uint32_t(s) - 1;
    if (o <= 3 && last >= 2) { const std::uint32_t f = reg(2, 2) & 3; if (f == 3) change_requested = true; if (f == 2) erase_requested = true; }
    if (o <= 5 && last >= 4 && (reg(4, 2) & 3) == 1) drew(lists);
}
void Vdp1Device::vblank() { const bool ch = (reg(2, 2) & 2) == 0 || change_requested; change_requested = erase_requested = false; if (ch) { ++changes; if ((reg(4, 2) & 3) == 2) drew(lists); } }
static Vdp1Device* g_vdp1; static ScuDevice* g_scu;
void map_default_devices(Memory& mem) {
    auto dev = [&](std::uint32_t b, const char* n, std::uint32_t s) { mem.map_device(b, std::make_unique<Device>(n, s)); };
    mem.map_device(0x00100000, std::make_unique<Smpc>()); dev(0x01000000, "MINIT", 4); dev(0x01800000, "SINIT", 4);
    dev(0x05890000, "CD block", 0x40); dev(0x05898000, "CD data", 4); dev(0x05B00000, "SCSP", 0x1000);
    auto v = std::make_unique<Vdp1Device>(mem); g_vdp1 = v.get(); mem.map_device(0x05D00000, std::move(v));
    dev(0x05F80000, "VDP2 regs", 0x120);
    auto s = std::make_unique<ScuDevice>(mem); g_scu = s.get(); mem.map_device(0x05FE0000, std::move(s));
    dev(0xFFFFFE00, "SH-2 on-chip", 0x200);
}
Machine& machine() { static Machine m; return m; }
Machine::Machine() = default;
// Tabla hash de direcciones de codigo (1078 funciones).
static struct { std::uint32_t a; Thunk f; } g_code[4096];
static inline std::uint32_t hsh(std::uint32_t a) { return (a >> 1) * 2654435761u >> 20; }
void Machine::register_code(std::uint32_t a, Thunk fn, const char*) { std::uint32_t h = hsh(a); while (g_code[h].f && g_code[h].a != a) h = (h + 1) & 4095; g_code[h] = {a, fn}; }
std::uint32_t Machine::call(std::uint32_t a, std::uint32_t r4, std::uint32_t r5, std::uint32_t r6, std::uint32_t r7) {
    std::uint32_t h = hsh(a);
    while (g_code[h].f) { if (g_code[h].a == a) return g_code[h].f(r4, r5, r6, r7); h = (h + 1) & 4095; }
    char b[80]; std::snprintf(b, sizeof b, "llamada a codigo sin portar %08X campo %u", (unsigned)a, (unsigned)field); fatal(b);
}
std::string Machine::recent_calls() const { return {}; }
void Machine::vblank_out() {
    if (vblank_out_done) vblank();
    g_scu->start_factor(1);
    if (vectors[0x41] && !(scu_mask & 2)) call(vectors[0x41], 0, 0, 0, 0);
    g_vdp1->vblank();
    vblank_out_done = true;
}
void Machine::vblank() {
    if (!vblank_out_done) vblank_out();
    vblank_out_done = false;
    g_scu->start_factor(0);
    if (vectors[0x40] && !(scu_mask & 1)) call(vectors[0x40], 0, 0, 0, 0);
    ++field;
    cd.advance_field();
    sound.service();
    if (on_field) on_field(*this);
    if (stop_at_field && field >= stop_at_field) throw StopRun{};
}
}  // namespace spe::sat
namespace spe::game { char g_nomem[8]; }
