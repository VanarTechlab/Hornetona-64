#include "boot.h"
#include <libdragon.h>
#include <cstdio>
#include <cstring>
#include "cd/iso9660.h"
#include "cd/sector_source.h"
#include "game/functions.h"
#include "game/lib.h"
#include "sat/bios.h"
#include "sat/devices.h"
using namespace spe;
namespace spe::sat { extern void (*g_on_vdp2)(std::uint32_t, std::uint32_t); }
struct RomDisc final : cd::SectorSource {
    FILE* f = nullptr; std::uint32_t n = 0;
    std::uint32_t user_sector_count() const override { return n; }
    bool read_user_sector(std::uint32_t lba, std::span<std::uint8_t, 2048> o) override { return lba < n && fseek(f, lba * 2048, SEEK_SET) == 0 && fread(o.data(), 1, 2048, f) == 2048; }
};
static RomDisc disc; static std::vector<cd::FileEntry> files;
namespace spe::game {
void register_ported(sat::Machine&);
void copy_to_saturn(std::uint32_t a, const std::uint8_t* d, std::uint32_t n) { if (auto* p = mem().host(a, n)) { std::memcpy(p, d, n); return; } for (std::uint32_t i = 0; i < n; ++i) mem().w8(a + i, d[i]); }
int f_0603ac1c(int open_max, uint work, Ptr<int>) { if (open_max < 1 || open_max > 24) return -5; if (work & 3) return -21; return int(files.size()) + 2; }
int f_0603ae08(undefined4 name) {
    char s[33] = {}; for (int i = 0; i < 32 && (s[i] = char(mem().r8(name + i))); ++i) {}
    for (std::size_t i = 0; i < files.size(); ++i) if (files[i].path == s) return int(i) + 2;
    return -1;
}
int f_0603b1b6(undefined4 fid, int offset, undefined4 buffer, int size) {
    const int id = int(fid); if (id < 2 || id >= int(files.size()) + 2) return -9;
    const auto& e = files[id - 2]; const std::uint32_t start = std::uint32_t(offset) * 2048; if (offset < 0 || start >= e.size) return 0;
    std::uint32_t n = e.size - start; if (size >= 0 && std::uint32_t(size) < n) n = std::uint32_t(size);
    fseek(disc.f, e.lba * 2048 + start, SEEK_SET);
    const std::uint32_t ph = sat::Memory::physical(buffer);
    if (ph >= sat::kSoundRamBase && ph < sat::kSoundRamBase + sat::kSoundRamSize) {  // la interrupcion de sonido lee esta memoria: se copia con la CPU
        std::uint8_t* q = sat::machine().mem.sound_ram.p + (ph - sat::kSoundRamBase); alignas(16) static std::uint8_t b[8192];
        for (std::uint32_t i = 0; i < n;) { const std::uint32_t k = n - i < sizeof b ? n - i : std::uint32_t(sizeof b); if (fread(b, 1, k, disc.f) != k) sat::fatal("ROM: lectura corta de " + e.path); std::memcpy(q + i, b, k); i += k; }
        data_cache_hit_writeback(q, n); snd::rsp_olvida();  // tambien la lee el RSP
    } else if (auto* p = mem().host(buffer, n)) { if (fread(p, 1, n, disc.f) != n) sat::fatal("ROM: lectura corta de " + e.path); }
    else { std::uint8_t b[512]; for (std::uint32_t i = 0; i < n;) { const std::uint32_t k = n - i < 512 ? n - i : 512; fread(b, 1, k, disc.f); for (std::uint32_t j = 0; j < k; ++j) mem().w8(buffer + i + j, b[j]); i += k; } }
    if (sat::g_on_vdp2) { const std::uint32_t q = ph & 0x07F80000; if (q == 0x05E00000) sat::g_on_vdp2(ph & 0x7ffff, n); else if (q == 0x05C00000) sat::g_on_vdp2(0x80000000u | (ph & 0x7ffff), n); }
    return int(n);
}
}
void boot_game(sat::Machine& m, const char* dir) {
    std::string err; const std::string d = dir;
    if (!disc.f) {
        disc.f = fopen((d + "disco.bin").c_str(), "rb"); if (!disc.f) sat::fatal("no encuentro los datos del disco");
        fseek(disc.f, 0, SEEK_END); disc.n = ftell(disc.f) / 2048;
        FILE* t = fopen((d + "toc.bin").c_str(), "rb"); if (!t) sat::fatal("no encuentro toc.bin");
        for (int i = 0; i < 100 && i < int(m.cd.toc.size()); ++i) { std::uint8_t b[8]; fread(b, 1, 8, t); auto r = [&](int k) { return std::uint32_t(b[k]) << 24 | b[k + 1] << 16 | b[k + 2] << 8 | b[k + 3]; }; m.cd.toc[i].start = r(0); m.cd.toc[i].end = r(4); }
        fclose(t);
    }
    auto fs = cd::Iso9660::mount(disc, err); if (!fs) sat::fatal(err);
    files = fs->files(); sat::BootInfo info;
    if (!sat::boot_load(m, disc, *fs, info, err)) sat::fatal(err);
    if (info.first_file != "APROG.BIN" || info.first_read_address != 0x06003000) sat::fatal("este disco no es Daytona USA (USA)");
    game::register_ported(m); m.register_code(m.mem.r32(0x06000358), &game::bup_init_slot, "bup");
    game::f_06003000();
}
