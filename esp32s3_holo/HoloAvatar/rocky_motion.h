#pragma once
#include <stdint.h>

namespace holo {
namespace motion {

constexpr int boneCount = 11;  // Torso and two bones on each of the five limbs

struct Vec {
    float x, y, z;
    Vec operator+(Vec v) const { return {x+v.x, y+v.y, z+v.z}; }
    Vec operator-(Vec v) const { return {x-v.x, y-v.y, z-v.z}; }
    Vec operator*(float s) const { return {x*s, y*s, z*s}; }
};
inline float dot(Vec a, Vec b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
struct Basis {
    Vec x, y, z;
    Vec apply(Vec v) const { return x*v.x + y*v.y + z*v.z; }
    Vec transpose(Vec v) const { return {dot(x,v), dot(y,v), dot(z,v)}; }
};
struct Transform {
    Basis basis;
    Vec offset;
    Vec apply(Vec v) const { return basis.apply(v) + offset; }
};
struct Skin {
    float attachment, lower;
};
struct Pose {
    Transform body;
    Transform bones[boneCount];  // Deform rest geometry in body space
};
Skin bind(unsigned group, Vec point);
void reset(uint32_t seed);
void nextAction(uint32_t nowMs);
void evaluate(uint32_t nowMs, Pose& pose);
const char* currentAction();
uint32_t actionNumber();
bool airborne();
Vec deform(const Pose& pose, unsigned group, Skin skin, Vec rest);

}
}
