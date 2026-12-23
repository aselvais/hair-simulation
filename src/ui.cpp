#include "ui.h"

#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#include <OpenGL/gl3.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
const Color kText{0.90f, 0.91f, 0.93f, 1.0f};
const Color kDim{0.60f, 0.63f, 0.68f, 1.0f};
const Color kAccent{0.36f, 0.62f, 0.98f, 1.0f};
const Color kTrack{0.24f, 0.26f, 0.30f, 1.0f};
const Color kButton{0.19f, 0.21f, 0.25f, 1.0f};
const Color kButtonHot{0.26f, 0.29f, 0.34f, 1.0f};
const float kRow = 22.0f, kPad = 12.0f;

const char* kVS = R"(#version 410 core
layout(location=0) in vec2 aPos; layout(location=1) in vec2 aUV; layout(location=2) in vec4 aCol;
uniform vec2 uScreen; out vec2 vUV; out vec4 vCol;
void main(){ vUV=aUV; vCol=aCol; gl_Position=vec4(aPos.x/uScreen.x*2.0-1.0, 1.0-aPos.y/uScreen.y*2.0, 0.0, 1.0); })";
const char* kFS = R"(#version 410 core
in vec2 vUV; in vec4 vCol; uniform sampler2D uAtlas; out vec4 o;
void main(){ float a = vUV.x < 0.0 ? 1.0 : texture(uAtlas, vUV).r; o = vec4(vCol.rgb, vCol.a*a); })";

GLuint compile(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetShaderInfoLog(s, sizeof log, nullptr, log);
        std::fprintf(stderr, "UI shader error: %s\n", log);
    }
    return s;
}
}  // namespace

bool UI::init(float pixelScale) {
    scale = pixelScale;
    const int AW = 1024, AH = 256, pad = 2;
    std::vector<unsigned char> buf((size_t)AW * AH, 0);

    // Rasterise ASCII with the system UI font into a single-channel atlas.
    CTFontRef font = CTFontCreateUIFontForLanguage(kCTFontUIFontSystem, 12.5f * scale, nullptr);
    if (!font) font = CTFontCreateWithName(CFSTR("Helvetica"), 12.5f * scale, nullptr);
    if (!font) return false;
    float asc = (float)CTFontGetAscent(font), desc = (float)CTFontGetDescent(font);
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceGray();
    CGContextRef ctx = CGBitmapContextCreate(buf.data(), AW, AH, 8, AW, cs, kCGImageAlphaNone);
    CGContextSetGrayFillColor(ctx, 1.0, 1.0);
    int cellH = (int)std::ceil(asc + desc) + 2 * pad;
    int x = 1, y = 1;
    for (int c = 32; c < 127; ++c) {
        UniChar ch = (UniChar)c;
        CGGlyph g = 0;
        CTFontGetGlyphsForCharacters(font, &ch, &g, 1);
        CGSize adv;
        CTFontGetAdvancesForGlyphs(font, kCTFontOrientationDefault, &g, &adv, 1);
        int cw = (int)std::ceil(adv.width) + 2 * pad;
        if (x + cw + 1 > AW) { x = 1; y += cellH + 1; }
        // CoreGraphics has y up; the bitmap's first row in memory is the top row.
        CGPoint p = CGPointMake(x + pad, AH - (y + pad + asc));
        CTFontDrawGlyphs(font, &g, &p, 1, ctx);
        Glyph& G = glyphs[c - 32];
        G.u0 = x / (float)AW; G.v0 = y / (float)AH;
        G.u1 = (x + cw) / (float)AW; G.v1 = (y + cellH) / (float)AH;
        G.w = cw / scale; G.adv = (float)adv.width / scale;
        x += cw + 1;
    }
    lineH = cellH / scale;
    padL = pad / scale;
    CGContextRelease(ctx);
    CGColorSpaceRelease(cs);
    CFRelease(font);

    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, AW, AH, 0, GL_RED, GL_UNSIGNED_BYTE, buf.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    GLuint vs = compile(GL_VERTEX_SHADER, kVS), fs = compile(GL_FRAGMENT_SHADER, kFS);
    prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);
    uScreen = glGetUniformLocation(prog, "uScreen");

    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glGenBuffers(1, &vbo);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    const GLsizei stride = 8 * sizeof(float);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, stride, (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, stride, (void*)(2 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride, (void*)(4 * sizeof(float)));
    glBindVertexArray(0);
    return true;
}

void UI::rect(float x, float y, float w, float h, Color c) {
    const float q[6][2] = {{x, y}, {x + w, y}, {x + w, y + h}, {x, y}, {x + w, y + h}, {x, y + h}};
    for (auto& p : q) verts.insert(verts.end(), {p[0], p[1], -1.0f, -1.0f, c.r, c.g, c.b, c.a});
}

float UI::textWidth(const char* s) const {
    float w = 0;
    for (; *s; ++s)
        if (*s >= 32 && *s < 127) w += glyphs[*s - 32].adv;
    return w;
}

void UI::drawText(float x, float y, const char* s, Color c) {
    // Snap to whole pixels so glyphs stay crisp.
    x = std::round(x * scale) / scale;
    y = std::round(y * scale) / scale;
    for (; *s; ++s) {
        if (*s < 32 || *s >= 127) continue;
        const Glyph& g = glyphs[*s - 32];
        float x0 = x - padL, y0 = y - padL, x1 = x0 + g.w, y1 = y0 + lineH;
        const float q[6][4] = {{x0, y0, g.u0, g.v0}, {x1, y0, g.u1, g.v0}, {x1, y1, g.u1, g.v1},
                               {x0, y0, g.u0, g.v0}, {x1, y1, g.u1, g.v1}, {x0, y1, g.u0, g.v1}};
        for (auto& p : q) verts.insert(verts.end(), {p[0], p[1], p[2], p[3], c.r, c.g, c.b, c.a});
        x += g.adv;
    }
}

void UI::text(float x, float y, const char* s, Color c) { drawText(x, y, s, c); }

bool UI::hit(float x, float y, float w, float h) const {
    return overPanel && mx >= x && mx < x + w && my >= y && my < y + h;
}

void UI::flush(size_t first, size_t last, bool scissor) {
    if (last <= first) return;
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    if (scissor) {
        glEnable(GL_SCISSOR_TEST);
        glScissor((GLint)(kPanelX * scale), (GLint)(10 * scale), (GLsizei)(kPanelW * scale),
                  (GLsizei)((H - 20) * scale));
    }
    glUseProgram(prog);
    glUniform2f(uScreen, W, H);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, tex);
    glUniform1i(glGetUniformLocation(prog, "uAtlas"), 0);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, (last - first) * sizeof(float), verts.data() + first, GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)((last - first) / 8));
    glBindVertexArray(0);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
}

void UI::begin(float winW, float winH, float mx_, float my_, bool mouseDown, float wheel) {
    W = winW; H = winH; mx = mx_; my = my_;
    wasDown = down;
    down = mouseDown;
    pressed = down && !wasDown;
    if (!down) active = nullptr;
    overPanel = mx >= kPanelX && mx < kPanelX + kPanelW && my >= 10 && my < H - 10;
    if (overPanel) scroll -= wheel * 24.0f;
    scroll = std::max(0.0f, std::min(scroll, std::max(0.0f, contentH - (H - 20))));

    verts.clear();
    rect(kPanelX, 10, kPanelW, H - 20, {0.075f, 0.082f, 0.10f, 0.90f});
    bgEnd = panelEnd = verts.size();
    cy = 18 - scroll;
}

void UI::header(const char* label) {
    cy += 8;
    drawText(kPanelX + kPad, cy + (kRow - lineH) * 0.5f + padL, label, kDim);
    float tw = textWidth(label);
    rect(kPanelX + kPad + tw + 8, cy + kRow * 0.5f, kPanelW - 2 * kPad - tw - 8, 1, {1, 1, 1, 0.10f});
    cy += kRow;
}

bool UI::slider(const char* label, float* v, float lo, float hi, const char* fmt) {
    const float lx = kPanelX + kPad, tx = kPanelX + 118, tw = 128;
    bool changed = false;
    if (pressed && hit(tx - 6, cy, tw + 12, kRow)) active = v;
    if (active == v) {
        float t = std::max(0.0f, std::min(1.0f, (mx - tx) / tw));
        float nv = lo + t * (hi - lo);
        if (nv != *v) { *v = nv; changed = true; }
    }
    float t = std::max(0.0f, std::min(1.0f, (*v - lo) / (hi - lo)));
    float ty = cy + kRow * 0.5f;
    drawText(lx, cy + (kRow - lineH) * 0.5f + padL, label, kText);
    rect(tx, ty - 1.5f, tw, 3, kTrack);
    rect(tx, ty - 1.5f, tw * t, 3, kAccent);
    rect(tx + tw * t - 3.5f, ty - 6.5f, 7, 13, active == v ? Color{1, 1, 1, 1} : kText);
    char val[32];
    std::snprintf(val, sizeof val, fmt, *v);
    drawText(kPanelX + kPanelW - kPad - textWidth(val), cy + (kRow - lineH) * 0.5f + padL, val, kDim);
    cy += kRow;
    return changed;
}

bool UI::sliderInt(const char* label, int* v, int lo, int hi) {
    // Reuse the float slider; the int's address stays the widget identity.
    const float tx = kPanelX + 118, tw = 128;
    bool changed = false;
    if (pressed && hit(tx - 6, cy, tw + 12, kRow)) active = v;
    if (active == v) {
        float t = std::max(0.0f, std::min(1.0f, (mx - tx) / tw));
        int nv = (int)std::lround(lo + t * (hi - lo));
        if (nv != *v) { *v = nv; changed = true; }
    }
    float t = (float)(*v - lo) / (float)(hi - lo);
    float ty = cy + kRow * 0.5f;
    drawText(kPanelX + kPad, cy + (kRow - lineH) * 0.5f + padL, label, kText);
    rect(tx, ty - 1.5f, tw, 3, kTrack);
    rect(tx, ty - 1.5f, tw * t, 3, kAccent);
    rect(tx + tw * t - 3.5f, ty - 6.5f, 7, 13, active == v ? Color{1, 1, 1, 1} : kText);
    char val[32];
    std::snprintf(val, sizeof val, "%d", *v);
    drawText(kPanelX + kPanelW - kPad - textWidth(val), cy + (kRow - lineH) * 0.5f + padL, val, kDim);
    cy += kRow;
    return changed;
}

bool UI::segmented(const char* const* options, int n, int* v) {
    const float x0 = kPanelX + kPad, w = (kPanelW - 2 * kPad) / n, h = kRow + 2;
    bool changed = false;
    cy += 2;
    for (int i = 0; i < n; ++i) {
        float x = x0 + i * w;
        bool hot = hit(x, cy, w, h);
        if (hot && pressed && *v != i) { *v = i; changed = true; }
        rect(x + 1, cy, w - 2, h, *v == i ? kAccent : (hot ? kButtonHot : kButton));
        drawText(x + (w - textWidth(options[i])) * 0.5f, cy + (h - lineH) * 0.5f + padL, options[i],
                 *v == i ? Color{1, 1, 1, 1} : kText);
    }
    cy += h + 4;
    return changed;
}

bool UI::swatches(const float (*colors)[3], int n, int* v) {
    const float x0 = kPanelX + kPad, w = (kPanelW - 2 * kPad) / n, h = kRow;
    bool changed = false;
    cy += 2;
    for (int i = 0; i < n; ++i) {
        float x = x0 + i * w;
        if (hit(x, cy, w, h) && pressed && *v != i) { *v = i; changed = true; }
        if (*v == i) rect(x, cy - 2, w, h + 4, {1, 1, 1, 0.95f});
        // Stored colours are linear; show them roughly as they appear on screen.
        Color c{std::pow(colors[i][0], 0.45f), std::pow(colors[i][1], 0.45f), std::pow(colors[i][2], 0.45f), 1};
        rect(x + 2, cy, w - 4, h, c);
    }
    cy += h + 6;
    return changed;
}

int UI::buttonRow(const char* const* labels, int n) {
    const float x0 = kPanelX + kPad, w = (kPanelW - 2 * kPad) / n, h = kRow + 4;
    int clicked = -1;
    cy += 10;
    for (int i = 0; i < n; ++i) {
        float x = x0 + i * w;
        bool hot = hit(x, cy, w, h);
        if (hot && pressed) clicked = i;
        rect(x + 1, cy, w - 2, h, hot ? kButtonHot : kButton);
        drawText(x + (w - textWidth(labels[i])) * 0.5f, cy + (h - lineH) * 0.5f + padL, labels[i], kText);
    }
    cy += h + 6;
    return clicked;
}

void UI::endPanel() {
    contentH = cy + scroll + 4;
    panelEnd = verts.size();
}

// Draws what was built this frame: panel background, clipped panel content, free text.
void UI::end() {
    flush(0, bgEnd, false);
    flush(bgEnd, panelEnd, true);
    flush(panelEnd, verts.size(), false);
}
