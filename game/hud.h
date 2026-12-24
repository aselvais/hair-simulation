// 2D overlay: health bars, big slanted text, menus. Coordinates are virtual: the screen
// is always 720 units high, x grows with the window's shape, y points down.
#pragma once
#include <vector>
#include "../src/math3d.h"

struct Rgba { float r, g, b, a = 1; };

class Hud {
public:
    bool init();
    void begin(int pxW, int pxH);
    float width() const { return W; }
    // Parallelogram: the top edge is shifted right by skew. c1 is the right-hand colour.
    void bar(float x, float y, float w, float h, float skew, Rgba c0, Rgba c1);
    void bar(float x, float y, float w, float h, float skew, Rgba c) { bar(x, y, w, h, skew, c, c); }
    // align: 0 left, 0.5 centre, 1 right. outline is in units (0 = none).
    void text(float x, float y, float size, const char* s, Rgba c, float align = 0, float outline = 0, Rgba oc = {0.03f, 0.02f, 0.05f, 1});
    float textWidth(const char* s, float size) const;
    void end();

private:
    struct Glyph { float u0, v0, u1, v1, w, adv; } g[95];
    unsigned tex = 0, prog = 0, vao = 0, vbo = 0;
    float W = 1280, cellH = 1, em = 1, pad = 0;
    std::vector<float> v;
    void quad(const float (*p)[2], const float (*uv)[2], Rgba a, Rgba b);
    void run(float x, float y, float size, const char* s, Rgba c);
};
