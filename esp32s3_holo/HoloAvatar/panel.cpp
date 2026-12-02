#include "panel.h"
#include <Arduino.h>
#include <SPI.h>

namespace panel {
namespace {
// ESP32-S3-LCD-0.85-SD. See the board example linked in the README.
constexpr int sclk = 40, mosi = 39, cs = 41, dc = 42, rst = 38, bl = 14;
constexpr int side = 128;
const SPISettings settings(40000000, MSBFIRST, SPI_MODE0);
uint8_t orientation = 0;

void command(uint8_t opcode, const uint8_t* bytes = nullptr, size_t count = 0) {
    digitalWrite(dc, LOW);
    SPI.write(opcode);
    digitalWrite(dc, HIGH);
    if (count) SPI.writeBytes(bytes, count);
}

void select() {
    SPI.beginTransaction(settings);
    digitalWrite(cs, LOW);
}

void release() {
    digitalWrite(cs, HIGH);
    SPI.endTransaction();
}
}

void setBacklight(uint8_t duty) {
    ledcWrite(bl, duty);
}

void setRotation(uint8_t quarterTurns) {
    constexpr uint8_t modes[] = {0x08, 0x68, 0xc8, 0xa8};
    orientation = quarterTurns % 4;
    select();
    command(0x36, &modes[orientation], 1);
    release();
}

void begin() {
    rgbLedWrite(13, 0, 0, 0);  // The board's separate RGB LED can also reflect in the cube.
    pinMode(cs, OUTPUT);
    digitalWrite(cs, HIGH);
    pinMode(dc, OUTPUT);
    pinMode(rst, OUTPUT);
    ledcAttach(bl, 5000, 8);
    setBacklight(0);
    SPI.begin(sclk, -1, mosi, -1);
    digitalWrite(rst, LOW);
    delay(50);
    digitalWrite(rst, HIGH);
    delay(120);
    select();
    command(0x11);  // Sleep out
    release();
    delay(120);

    // Panel power, gamma and inversion values from the 0.85-SD RGB_LCD example.
    static const struct { uint8_t reg, size, data[14]; } init[] = {
        {0x3a,1,{0x05}}, {0xb0,2,{0x00,0xe8}},
        {0xb2,5,{0x0c,0x0c,0x00,0x33,0x33}}, {0xb7,1,{0x35}},
        {0xbb,1,{0x35}}, {0xc0,1,{0x2c}}, {0xc2,1,{0x01}},
        {0xc3,1,{0x13}}, {0xc4,1,{0x20}}, {0xc6,1,{0x0f}},
        {0xd0,2,{0xa4,0xa1}}, {0xd6,1,{0xa1}},
        {0xe0,14,{0xf0,0,4,4,4,5,0x29,0x33,0x3e,0x38,0x12,0x12,0x28,0x30}},
        {0xe1,14,{0xf0,7,0x0a,0x0d,0x0b,7,0x28,0x33,0x3e,0x36,0x14,0x14,0x29,0x32}},
    };
    select();
    for (const auto& entry : init) command(entry.reg, entry.data, entry.size);
    command(0x21);  // IPS inversion
    command(0x29);  // Display on, BL still off until the first frame
    release();
    setRotation(0);
}

void show(const uint16_t* pixels) {
    uint8_t x = orientation % 2 ? 1 : 2;
    uint8_t y = orientation % 2 ? 2 : 1;
    const uint8_t columns[] = {0, x, 0, uint8_t(x + side - 1)};
    const uint8_t rows[] = {0, y, 0, uint8_t(y + side - 1)};
    select();
    command(0x2a, columns, sizeof(columns));
    command(0x2b, rows, sizeof(rows));
    command(0x2c);
    SPI.writePixels(pixels, side * side * sizeof(uint16_t));
    release();
}
}
