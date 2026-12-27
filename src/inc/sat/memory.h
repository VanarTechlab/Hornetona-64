// Memoria de Saturn para la N64: mismos bytes que en Hornet, acceso directo (la N64 es big-endian como la Saturn).
#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <vector>
namespace spe::sat {
inline constexpr std::uint32_t kWramHBase = 0x06000000, kWramHSize = 0x100000;
inline constexpr std::uint32_t kWramLBase = 0x00200000, kWramLSize = 0x100000;
inline constexpr std::uint32_t kVdp1VramBase = 0x05C00000, kVdp1VramSize = 0x80000;
inline constexpr std::uint32_t kVdp1FbBase = 0x05C80000, kVdp1FbSize = 0x40000;
inline constexpr std::uint32_t kVdp2VramBase = 0x05E00000, kVdp2VramSize = 0x80000;
inline constexpr std::uint32_t kVdp2CramBase = 0x05F00000, kVdp2CramSize = 0x1000;
inline constexpr std::uint32_t kSoundRamBase = 0x05A00000, kSoundRamSize = 0x80000;
inline constexpr std::uint32_t kBackupBase = 0x00180000, kBackupSize = 0x10000;
inline constexpr std::uint32_t kPortStackBase = 0x07E00000, kPortStackSize = 0x2000;  // (en Hornet 0x07F00000)

class Device {
public:
    explicit Device(std::string name, std::uint32_t size) : name_(std::move(name)), regs_(size) {}
    virtual ~Device() = default;
    virtual std::uint32_t read(std::uint32_t offset, int size);
    virtual void write(std::uint32_t offset, int size, std::uint32_t value);
    std::vector<std::uint8_t>& regs() { return regs_; }
    std::uint32_t reg(std::uint32_t offset, int size) const;
    void set_reg(std::uint32_t offset, int size, std::uint32_t value);
private:
    std::string name_;
    std::vector<std::uint8_t> regs_;
};
struct Img {
    std::uint8_t* p; std::size_t n;
    std::uint8_t* data() const { return p; }
    std::size_t size() const { return n; }
    std::uint8_t& operator[](std::size_t i) const { return p[i]; }
};
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
inline std::uint16_t be16(std::uint16_t v) { return v; }
inline std::uint32_t be32(std::uint32_t v) { return v; }
#else
inline std::uint16_t be16(std::uint16_t v) { return __builtin_bswap16(v); }
inline std::uint32_t be32(std::uint32_t v) { return __builtin_bswap32(v); }
#endif
using u16a = std::uint16_t __attribute__((may_alias));
using u32a = std::uint32_t __attribute__((may_alias));
extern std::uint8_t g_wram_h[kWramHSize];
extern std::uint8_t* g_seg[128];  // por MB del bus de 27 bits; nulo = dispositivo
struct MemoryFault { std::uint32_t address; int size; bool write; };

class Memory {
public:
    Memory();
    Memory(const Memory&) = delete;
    static std::uint32_t io_read(std::uint32_t a, int size);
    static void io_write(std::uint32_t a, int size, std::uint32_t v);
#define SPE_IN __attribute__((always_inline)) inline
    static SPE_IN std::uint8_t* direct(std::uint32_t a) {
        if (__builtin_constant_p((a >> 20) & 0x7f) && ((a >> 20) & 0x7f) == 0x60) return g_wram_h + (a & 0xFFFFF);
        std::uint8_t* const s = g_seg[(a >> 20) & 0x7f];
        return __builtin_expect(s != nullptr, 1) ? s + (a & 0xFFFFF) : nullptr;
    }
    SPE_IN std::uint8_t r8(std::uint32_t a) { if (auto* h = direct(a)) return *h; return std::uint8_t(io_read(a, 1)); }
    SPE_IN std::uint16_t r16(std::uint32_t a) { if (auto* h = direct(a)) return be16(*(u16a*)h); return std::uint16_t(io_read(a, 2)); }
    SPE_IN std::uint32_t r32(std::uint32_t a) { if (auto* h = direct(a)) return be32(*(u32a*)h); return io_read(a, 4); }
    SPE_IN void w8(std::uint32_t a, std::uint8_t v) { if (auto* h = direct(a)) *h = v; else io_write(a, 1, v); }
    SPE_IN void w16(std::uint32_t a, std::uint16_t v) { if (auto* h = direct(a)) *(u16a*)h = be16(v); else io_write(a, 2, v); }
    SPE_IN void w32(std::uint32_t a, std::uint32_t v) { if (auto* h = direct(a)) *(u32a*)h = be32(v); else io_write(a, 4, v); }
    static std::uint8_t* host(std::uint32_t a, std::uint32_t len);
    void map_device(std::uint32_t base, std::unique_ptr<Device> dev);
    static Device* device_at(std::uint32_t physical);
    const std::vector<std::unique_ptr<Device>>& devices() const { return devices_; }
    Img wram_h, wram_l, vdp1_vram, vdp1_fb, vdp2_vram, vdp2_cram, sound_ram, backup, port_stack;
    std::vector<MemoryFault> faults;
    static constexpr std::uint32_t physical(std::uint32_t a) {
        const std::uint32_t area = a >> 29;
        return (area == 0 || area == 1) ? (a & 0x07FFFFFF) : a;
    }
private:
    struct Mapping { std::uint32_t base, size; std::uint8_t* plain; Device* dev; };
    static const Mapping* find(std::uint32_t phys, std::uint32_t len);

    std::vector<std::unique_ptr<Device>> devices_;
};
inline bool fatal_throws = false;
struct FatalError { std::string message; };
[[noreturn]] void fatal(const std::string& message);
}  // namespace spe::sat
