#include "snd/ima.h"
namespace audio {
static inline std::uint32_t be(std::uint32_t w) {
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    return w;
#else
    return __builtin_bswap32(w);
#endif
}
static const std::int8_t kIdx[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
static std::uint32_t g_t[89 * 8];
void ima_init() { for (int s = 0; s < 89; ++s) for (int n = 0; n < 8; ++n) { int k = s + kIdx[n]; k = k < 0 ? 0 : k > 88 ? 88 : k; g_t[s * 8 + n] = std::uint32_t(k * 8) << 16 | std::uint32_t(kStep[s] * (2 * n + 1) >> 3); } }
void ima_block(const std::uint32_t* in, std::int16_t* out) {
    for (int c = 0; c < 2; ++c) {
        const std::uint32_t h = be(in[c]); std::int32_t p = std::int16_t((h >> 24) | (h >> 8 & 0xff00)); int k = h >> 8 & 0xff; if (k > 88) k = 88;
        k *= 8; const std::uint32_t* const T = g_t; std::int16_t* o = out + c; *o = std::int16_t(p); o += 2;
        for (const std::uint32_t* q = in + 2 + c; q < in + kBlk / 4; q += 2) {
            const std::uint32_t w = be(*q);
            const auto one = [&](std::uint32_t n) {
                const std::uint32_t e = T[k + (n & 7)]; const std::int32_t d = e & 0xffff; k = e >> 16; p += n & 8 ? -d : d;
                if (std::uint32_t(p + 32768) > 65535u) p = p < 0 ? -32768 : 32767;
                *o = std::int16_t(p); o += 2;
            };
            one(w >> 24); one(w >> 28); one(w >> 16); one(w >> 20); one(w >> 8); one(w >> 12); one(w); one(w >> 4);
        }
    }
}
}
