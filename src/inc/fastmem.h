#pragma once
#include "game/port.h"
namespace spe::game {
extern bool g_nogeo; extern unsigned g_recs, g_verts;
#define FI __attribute__((always_inline)) inline
FI const sat::u32a* rp(std::uint32_t a) { return (const sat::u32a*)sat::Memory::direct(a); }
FI sat::u32a* wp(std::uint32_t a) { return (sat::u32a*)sat::Memory::direct(a); }
FI std::int32_t bi(const sat::u32a* p, int i) { return std::int32_t(sat::be32(p[i])); }
}
