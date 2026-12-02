#pragma once
#include <stdint.h>

namespace holo {
constexpr int side = 128;

// Output is a row-major, host-endian RGB565 frame. Mirror once for the cube.
void render(uint16_t* out, uint32_t nowMs, bool mirror);
}
