// Chip de sonido de la Saturn para N64: 32 voces PCM a 22050 Hz, calculadas por bloques de 32 muestras (envolvente,
// LFO y volumen una vez por bloque). Misma cara que src/snd/scsp.h de Hornet, que es la referencia. Daytona no usa FM.
#pragma once
#include <cstdint>
namespace spe::snd {
inline constexpr int kBloque = 32;  // muestras de salida (64 del chip)
inline constexpr int kRonda = 96;   // en el RSP
void rsp_init(); int rsp_atraso(); void rsp_olvida();
class Scsp {
public:
    explicit Scsp(const std::uint8_t* ram) : ram_(ram) { reset(); }
    void reset();
    std::uint8_t read8(std::uint32_t a) const { return a < kRegs ? regs_[a] : 0; }
    std::uint16_t read16(std::uint32_t a) const { return std::uint16_t(read8(a) << 8 | read8(a + 1)); }
    void write8(std::uint32_t a, std::uint8_t v);
    void write16(std::uint32_t a, std::uint16_t v) { write8(a, std::uint8_t(v >> 8)); write8(a + 1, std::uint8_t(v)); }
    void write32(std::uint32_t a, std::uint32_t v) { write16(a, std::uint16_t(v >> 16)); write16(a + 2, std::uint16_t(v)); }
    // Un bloque estereo intercalado. `cd`: 32 muestras de musica estereo, o nulo.
    void render(std::int16_t* out, const std::int16_t* cd);
    void adelanta() { for (auto& s : slots_) { s.p += 1 << 14; } }  // solo para la prueba COMPARA: el filtro del RSP va una muestra por delante
    void render_rsp(std::int16_t* out, const std::int16_t* mus, std::uint8_t* aux, int naux);  // 96 muestras, sin eco (rsp.cpp)
    bool con_eco() const { return rv_on_ && kind_ != 5; }
    enum class Eg : std::uint8_t { attack, decay1, decay2, release };
    struct SlotView { Eg eg; std::uint16_t level; bool sounding; std::uint32_t pos; };
    SlotView slot(int n) const { const Slot& s = slots_[n]; return {s.eg, s.level, !s.ended && s.level < 0x3c0, s.p >> 14}; }
    std::uint8_t ca(int n) const { return std::uint8_t(slots_[n].p >> 26 & 15); }
    static inline bool eco_carrera = false;  // en carrera el eco casi no se oye y cuesta un 3 % de la CPU
    int activas = 0;       // voces del ultimo bloque
    int volumen = 3 * 256; // la mezcla de la Saturn es muy baja: x3
private:
    static constexpr std::uint32_t kRegs = 0xEE4;
    struct Slot {
        Eg eg; bool ended, alt, dirty; std::uint16_t level; std::uint32_t acc, p; std::uint8_t lfo_phase; std::int32_t lfo_left;
        // sacado de los registros cuando cambian
        std::uint32_t sa; std::uint16_t lsa, lea; std::uint8_t lp, b16, ks, dl, rate[4]; bool hold, link;
        std::int32_t step, gl, gr, ge; std::uint16_t tl, lfo_n; bool nueva; std::int32_t vl, vr;
    };
    std::uint16_t reg(int s, int r) const { const auto* q = regs_ + s * 0x20 + r; return std::uint16_t(q[0] << 8 | q[1]); }
    void prepare(int s);
    void key_execute();
    void eg_block(Slot& s, int n);
    void voice(Slot& s);
    void lfo(Slot& s, int i, int n, std::int32_t& step, int& att);
    void reverb();
    std::uint32_t avanza(std::uint32_t p, std::int32_t step, std::uint32_t top, std::uint32_t loop, Slot& s);
    void effects();
    const std::uint8_t* ram_;
    std::uint8_t regs_[kRegs];
    Slot slots_[32];
    std::uint32_t noise_ = 1;
    bool fx_dirty_ = true, mpro_dirty_ = true; int kind_ = 0;
    struct Send { std::int32_t l, r, e; } send_[4];  // lo que cada entrada del efecto devuelve (Q12)
    std::int32_t mv_ = 0, cdl_ = 0, cdr_ = 0, crl_ = 0, clr_ = 0, rvl_ = 0, rvr_ = 0;
    int d_[8], cg_[6], og_[4]; std::int32_t c1_ = 0, c2_ = 0, wl_ = 0, wr_ = 0; std::uint32_t w_ = 0; bool rv_on_ = false; int rv_tail_ = 0;
};
}
