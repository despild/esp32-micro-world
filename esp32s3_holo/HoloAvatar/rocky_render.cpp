#include "rocky_render.h"
#include "rocky_mesh.h"
#include "rocky_motion.h"
#include "rocky_detail.h"
#include <math.h>
#include <string.h>

namespace holo {
namespace {
using motion::Basis;
using motion::Vec;
constexpr int subpixel = 8;

struct ScreenVertex {
    int16_t x, y;
    uint16_t depth;
};
// Bindings depend only on the rest sculpt.
static motion::Skin skin[rocky::vertexCount];
static uint8_t faceBone[rocky::faceCount];

static ScreenVertex projected[rocky::vertexCount];
static uint16_t depthBuffer[side * side];
struct Rgb { uint8_t r, g, b; };
static Rgb litStone[motion::boneCount][4][256];
static Vec objectNormals[256];
static bool bound = false;
constexpr float cameraPitch = 0.23f;

void bindModel() {
    for (unsigned i=0; i<rocky::vertexCount; ++i) {
        const auto& v=rocky::vertices[i];
        skin[i]=motion::bind(v.group,{float(v.x),float(v.y),float(v.z)});
    }
    for (unsigned i=0; i<rocky::faceCount; ++i) {
        const auto& f=rocky::faces[i];
        float weight[motion::boneCount]={};
        const uint16_t corners[]={f.a,f.b,f.c};
        for (unsigned v : corners) {
            unsigned g=rocky::vertices[v].group;
            weight[0]+=1-skin[v].attachment;
            if (g) {
                weight[2*g-1]+=skin[v].attachment*(1-skin[v].lower);
                weight[2*g]+=skin[v].attachment*skin[v].lower;
            }
        }
        unsigned best=0;
        for (unsigned b=1; b<motion::boneCount; ++b)
            if (weight[b]>weight[best]) best=b;
        faceBone[i]=best;
    }
    for (unsigned i=0; i<256; ++i) {
        const float x=float(i&15)*(2.0f/15.0f)-1.0f;
        const float y=float(i>>4)*(2.0f/15.0f)-1.0f;
        Vec n={x,y,1.0f-fabsf(x)-fabsf(y)};
        if (n.z<0) {
            n.x=copysignf(1.0f-fabsf(y),x);
            n.y=copysignf(1.0f-fabsf(x),y);
        }
        objectNormals[i]=n*(1.0f/sqrtf(motion::dot(n,n)));
    }
    bound=true;
}

void lightSurface(const motion::Pose& pose) {
    static const float base[4][3]={{156,143,125},{160,145,124},{165,153,135},{145,133,118}};
    // Lights stay in the room. Each bone receives a separately rotated light
    // direction so the baked grooves follow the bending limbs.
    Vec keyBody=pose.body.basis.transpose({-.58f,.78f,.24f});
    Vec fillBody=pose.body.basis.transpose({.75f,.30f,.39f});
    for (unsigned b=0; b<motion::boneCount; ++b) {
        const Basis& bone=pose.bones[b].basis;
        Vec key=bone.transpose(keyBody), fill=bone.transpose(fillBody);
        key=key*(1.0f/sqrtf(motion::dot(key,key)));
        fill=fill*(1.0f/sqrtf(motion::dot(fill,fill)));
        for (unsigned i=0; i<256; ++i) {
            const float k=fmaxf(0,motion::dot(key,objectNormals[i]));
            const float f=fmaxf(0,motion::dot(fill,objectNormals[i]));
            const float intensity=.37f+1.02f*k+.14f*f;
            for (unsigned m=0; m<4; ++m)
                litStone[b][m][i]={uint8_t(fminf(255,base[m][0]*intensity+13*k)),
                                   uint8_t(fminf(255,base[m][1]*intensity+8*f)),
                                   uint8_t(fminf(255,base[m][2]*intensity+17*f))};
        }
    }
}

void projectModel(uint32_t nowMs) {
    if (!bound) bindModel();
    motion::Pose pose;
    motion::evaluate(nowMs,pose);
    lightSurface(pose);
    const float cp=cosf(cameraPitch), sp=sinf(cameraPitch);
    for (unsigned i=0; i<rocky::vertexCount; ++i) {
        const auto& v=rocky::vertices[i];
        const Vec rest={float(v.x),float(v.y),float(v.z)};
        Vec p=pose.body.apply(motion::deform(pose,v.group,skin[i],rest));
        p=p-Vec{205,650,45};
        float viewY=cp*p.y-sp*p.z, viewZ=sp*p.y+cp*p.z;
        float inverseDistance=1.0f/(5050.0f-viewZ);
        float scale=292.0f*inverseDistance;
        projected[i]={int16_t((64.0f+p.x*scale)*subpixel),
                      int16_t((66.0f-viewY*scale)*subpixel),
                      uint16_t(128000000.0f*inverseDistance)};
    }
}

inline int edge(const ScreenVertex& a, const ScreenVertex& b, int x, int y) {
    return (b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x);
}
inline int minimum(int a, int b, int c) { return a < b ? (a < c ? a : c) : (b < c ? b : c); }
inline int maximum(int a, int b, int c) { return a > b ? (a > c ? a : c) : (b > c ? b : c); }

// Interpolate the three nearest lit samples on the triangular barycentric grid.
// Five fractional bits keep interpolation stable at the display's color depth.
uint16_t sampleStone(const uint8_t* samples, const Rgb* palette, unsigned u, unsigned v) {
    constexpr int n = rocky::detailIntervals;
    const int i = int(u >> 5), j = int(v >> 5);
    const int fu = int(u & 31), fv = int(v & 31);
    const int base = i * (2*n + 3 - i) / 2 + j;
    const int next = base + n + 1 - i;
    const Rgb& a = palette[samples[next]];
    const Rgb& b = palette[samples[base + 1]];
    const bool upper = fu + fv > 32;
    const Rgb& c = palette[samples[upper ? next+1 : base]];
    const int wa = upper ? 32-fv : fu, wb = upper ? 32-fu : fv, wc = 32-wa-wb;
    const int r = (wa*a.r + wb*b.r + wc*c.r) >> 8;
    const int g = (wa*a.g + wb*b.g + wc*c.g) >> 7;
    const int bl = (wa*a.b + wb*b.b + wc*c.b) >> 8;
    return uint16_t((r << 11) | (g << 5) | bl);
}

void drawFace(uint16_t* out, unsigned faceIndex) {
    const auto& face = rocky::faces[faceIndex];
    const ScreenVertex &a = projected[face.a], &b = projected[face.b], &c = projected[face.c];
    int area = edge(a, b, c.x, c.y);
    if (!area) return;
    const int x0 = maximum(0, 0, (minimum(a.x, b.x, c.x) - 4 + 7) / subpixel);
    const int y0 = maximum(0, 0, (minimum(a.y, b.y, c.y) - 4 + 7) / subpixel);
    const int x1 = minimum(side-1, side-1, (maximum(a.x, b.x, c.x) - 4) / subpixel);
    const int y1 = minimum(side-1, side-1, (maximum(a.y, b.y, c.y) - 4) / subpixel);
    if (x1 < x0 || y1 < y0) return;
    const int sign = area > 0 ? 1 : -1;
    const int sampleX = x0 * subpixel + subpixel / 2;
    const int sampleY = y0 * subpixel + subpixel / 2;
    int uRow = sign * edge(b, c, sampleX, sampleY);
    int vRow = sign * edge(c, a, sampleX, sampleY);
    const int ux = sign * (b.y - c.y) * subpixel, uy = sign * (c.x - b.x) * subpixel;
    const int vx = sign * (c.y - a.y) * subpixel, vy = sign * (a.x - c.x) * subpixel;
    area *= sign;
    const float dzA = float(int(a.depth) - c.depth) / area;
    const float dzB = float(int(b.depth) - c.depth) / area;
    const float firstDepth = c.depth + uRow * dzA + vRow * dzB;
    const float stepX = ux * dzA + vx * dzB, stepY = uy * dzA + vy * dzB;
    const float texelScale = (rocky::detailIntervals*32.0f - 0.01f) / area;
    const uint8_t* samples = rocky::detailNormals[faceIndex];
    const Rgb* palette = litStone[faceBone[faceIndex]][face.material];
    for (int y = y0; y <= y1; ++y) {
        int u = uRow, v = vRow;
        float depth = firstDepth + (y - y0) * stepY;
        int index = side * y + x0;
        for (int x = x0; x <= x1; ++x, ++index) {
            if (u >= 0 && v >= 0 && u + v <= area && depth > depthBuffer[index]) {
                depthBuffer[index] = uint16_t(depth);
                out[index] = sampleStone(samples, palette,
                                         unsigned(u * texelScale), unsigned(v * texelScale));
            }
            u += ux; v += vx; depth += stepX;
        }
        uRow += uy; vRow += vy;
    }
}
}

void render(uint16_t* out, uint32_t nowMs, bool mirror) {
    memset(out, 0, sizeof(uint16_t) * side * side);
    memset(depthBuffer, 0, sizeof(depthBuffer));
    projectModel(nowMs);
    for (unsigned i = 0; i < rocky::faceCount; ++i) drawFace(out, i);
    if (mirror) {
        for (int y = 0; y < side; ++y) {
            uint16_t* row = &out[y * side];
            for (int x = 0; x < side / 2; ++x) {
                const uint16_t opposite = row[side-1-x];
                row[side-1-x] = row[x];
                row[x] = opposite;
            }
        }
    }
}
}  // namespace holo
