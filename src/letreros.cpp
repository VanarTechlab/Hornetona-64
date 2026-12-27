// Carteles propios de la pista intermedia: datos/letreros.bin (lo hace herramientas/letreros.py) va encima de las texturas del juego, en la VRAM.
#include "letreros.h"
#include <cstdio>
#include "sat/machine.h"
#include "video.h"
using namespace spe;
namespace letreros {
// Los colores de cada uno: los que ya usaba el juego, salvo el 1134, que los compartia con el 1135. Los suyos van en su propia memoria, detras del
// dibujo, que por eso tiene una linea menos.
constexpr std::uint32_t PROPIA = 1134;
void pon() {
    auto& m = sat::machine().mem; if (m.r32(0x0607ead8) != 1) return;
    FILE* f = fopen("rom:/letreros.bin", "rb"); if (!f) return;
    std::uint16_t c[20]; std::uint8_t b[40];
    while (fread(c, 2, 20, f) == 20) {
        const std::uint32_t e = 0x06063f64 + c[0] * 8u, src = (m.r32(e) & 0xffff) * 8, n = c[1] / 2u * c[2];
        if (c[0] == PROPIA) { const std::uint32_t p = (src + n + 7) & ~7u; m.w16(e + 4, std::uint16_t(c[1] / 8 << 8 | c[2])); m.w16(e + 6, std::uint16_t(p / 8 - m.r32(0x06059ffc))); }
        const std::uint32_t col = std::uint16_t(m.r32(0x06059ffc) + m.r16(e + 6)) * 8u;
        for (int i = 0; i < 16; ++i) m.w16(0x25c00000 + col + 2 * i, c[4 + i]);
        for (std::uint32_t i = 0; i < n;) { const std::uint32_t k = n - i < sizeof b ? n - i : sizeof b; fread(b, 1, k, f); for (std::uint32_t j = 0; j < k; ++j) m.w8(0x25c00000 + src + i + j, b[j]); i += k; }
        video::vdp1_dirty(src, n); video::vdp1_dirty(col, 32);
    }
    fclose(f);
}
}
