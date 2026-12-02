#pragma once
#include <stdint.h>

namespace panel {
void begin();
void show(const uint16_t* pixels);
void setBacklight(uint8_t duty);
void setRotation(uint8_t quarterTurns);
}
