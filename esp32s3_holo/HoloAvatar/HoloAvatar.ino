#include <Arduino.h>
#include <esp_random.h>
#include "rocky_motion.h"
#include "panel.h"
#include "rocky_render.h"

namespace {
constexpr uint8_t bootButton = 0;
constexpr uint32_t framePeriodUs = 40000;
constexpr uint8_t lightSteps[] = {32, 62, 102, 160};
alignas(4) uint16_t frame[holo::side * holo::side];
enum class View { Rocky, Black, Dark };
View view = View::Rocky;
uint8_t lightStep = 1;
uint8_t orientation = 0;
bool mirrorForCube = true;
bool needsRedraw = true;
uint32_t frames = 0;
uint32_t renderUs = 0;
uint32_t nextFrame = 0;

void draw() {
    if (view == View::Rocky) {
        const uint32_t start = micros();
        holo::render(frame, millis(), mirrorForCube);
        renderUs = micros() - start;
    } else {
        memset(frame, 0, sizeof(frame));
    }
    panel::show(frame);
    panel::setBacklight(view == View::Dark ? 0 : lightSteps[lightStep]);
    needsRedraw = false;
    ++frames;
}

void report() {
    uint32_t lit = 0;
    for (uint16_t pixel : frame) lit += pixel != 0;
    const char* name = view == View::Rocky ? "rocky" : view == View::Black ? "black" : "dark";
    Serial.printf("ROCKY mode=%s frames=%lu render_us=%lu pixels=%lu light=%u mirror=%u rotation=%u action=%s event=%lu air=%u\n",
                  name, (unsigned long)frames, (unsigned long)renderUs, (unsigned long)lit,
                  view == View::Dark ? 0 : lightSteps[lightStep], mirrorForCube, orientation,
                  holo::motion::currentAction(), (unsigned long)holo::motion::actionNumber(), holo::motion::airborne());
}

void nextLight() {
    lightStep = (lightStep + 1) % sizeof(lightSteps);
    needsRedraw = true;
}

void pollButton() {
    static bool raw = HIGH, stable = HIGH;
    static uint32_t changed = 0, pressed = 0;
    const uint32_t now = millis();
    const bool sample = digitalRead(bootButton);
    if (sample != raw) {
        raw = sample;
        changed = now;
    }
    if (raw == stable || now - changed < 30) return;
    stable = raw;
    if (stable == LOW) {
        pressed = now;
    } else if (now - pressed >= 850) {
        view = view == View::Rocky ? View::Black : view == View::Black ? View::Dark : View::Rocky;
        needsRedraw = true;
    } else {
        nextLight();
    }
}

void pollUsb() {
    while (Serial.available()) {
        const int key = Serial.read();
        switch (key) {
            case '?': report(); continue;
            case 'f':
                Serial.print("RGB565LE 128 128\n");
                Serial.write(reinterpret_cast<const uint8_t*>(frame), sizeof(frame));
                continue;
            case 'a': view = View::Rocky; break;
            case 'b': view = View::Black; break;
            case 'd': view = View::Dark; break;
            case 'l': nextLight(); break;
            case 'm': mirrorForCube = !mirrorForCube; break;
            case 'r': orientation = (orientation + 1) % 4; panel::setRotation(orientation); break;
            default: continue;
        }
        needsRedraw = true;
    }
}
}

void setup() {
    Serial.begin(115200);
    holo::motion::reset(esp_random());
    pinMode(bootButton, INPUT_PULLUP);
    panel::begin();
    draw();
}

void loop() {
    pollButton();
    pollUsb();
    const uint32_t now = micros();
    if (needsRedraw || (view == View::Rocky && int32_t(now - nextFrame) >= 0)) {
        nextFrame = now + framePeriodUs;
        draw();
    }
    delay(1);
}
