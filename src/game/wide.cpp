// (N64) los ganchos de la imagen ampliada de Hornet, vacios: aqui el circuito lejano lo dibuja campo.cpp.
#include "game/functions.h"
#include "game/wide.h"
namespace spe::game::wide {
void set_capture(int, bool) {} int margin() { return 0; } bool modern() { return false; }
void kept(bool, std::uint32_t, const Corners&) {}
void dropped(bool, std::uint32_t, const std::int32_t (&)[8], std::uint16_t, std::uint16_t, std::uint8_t, std::uint32_t, const Corners&) {}
bool wide_on_screen(const std::int32_t (&)[8]) { return false; }
void set_far(int) {} void course_view() {} void cell_drawn(std::uint32_t) {} void set_best_lod(bool) {}
void car_begin(bool, std::uint32_t, bool) {} void car_end() {} void car_parts(bool) {} void piece_begin(bool, std::uint32_t, std::uint8_t) {} void piece_end() {}
void cars_frame() {} std::int32_t car_height(std::uint32_t obj) { return G<int>(obj + 0x14).get(); } void seal(std::uint32_t) {}
const std::deque<Frame>& sealed() { static std::deque<Frame> d; return d; }
}
