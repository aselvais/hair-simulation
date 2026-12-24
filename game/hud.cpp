#include "hud.h"

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#else
#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#endif

#include <cstdio>

#include "gl.h"

namespace {
const char* kVS = R"(#version 410 core
layout(location=0) in vec2 aPos; layout(location=1) in vec2 aUV; layout(location=2) in vec4 aCol;
uniform float uW; out vec2 vUV; out vec4 vCol;
void main(){ vUV = aUV; vCol = aCol; gl_Position = vec4(aPos.x/uW*2.0-1.0, 1.0-aPos.y/720.0*2.0, 0.0, 1.0); })";
const char* kFS = R"(#version 410 core
in vec2 vUV; in vec4 vCol; uniform sampler2D uTex; out vec4 o;
void main(){ o = vec4(vCol.rgb, vCol.a*(vUV.x < 0.0 ? 1.0 : texture(uTex, vUV).r)); })";
constexpr float kSlant = 0.16f;
}  // namespace

#ifdef __EMSCRIPTEN__
// Draws the alphabet on a canvas. out receives 95 records of (x, y, cell width, advance); returns the cell height.
EM_JS(int, rasterFont, (unsigned char* pixels, int W, int H, int pad, float em, float* out), {
    const c = document.createElement('canvas');
    c.width = W; c.height = H;
    const g = c.getContext('2d', {willReadFrequently: true});
    g.font = em + 'px "Futura-CondensedExtraBold", Impact, "Haettenschweiler", "Anton", "Roboto Condensed", "Arial Narrow", sans-serif';
    // Fallback fonts are often lighter: thicken them with a stroke.
    const heavy = g.measureText('ROBOT').width > em * 1.6;
    g.fillStyle = g.strokeStyle = '#fff';
    g.lineWidth = em * 0.02;
    g.textBaseline = 'alphabetic';
    const asc = Math.ceil(em * 1.04), cell = asc + Math.ceil(em * 0.30) + 2 * pad;
    let x = 1, y = 1;
    for (let i = 0; i < 95; ++i) {
        const s = String.fromCharCode(32 + i), adv = g.measureText(s).width, w = Math.ceil(adv) + 2 * pad;
        if (x + w + 1 > W) { x = 1; y += cell + 1; }
        g.fillText(s, x + pad, y + pad + asc);
        if (!heavy) g.strokeText(s, x + pad, y + pad + asc);
        HEAPF32.set([x, y, w, adv], (out >> 2) + i * 4);
        x += w + 1;
    }
    const d = g.getImageData(0, 0, W, H).data;
    for (let i = 0; i < W * H; ++i) HEAPU8[pixels + i] = d[i * 4 + 3];
    return cell;
});
#endif

bool Hud::init() {
    const int AW = 2048, AH = 1024, P = 6;
    std::vector<unsigned char> buf((size_t)AW * AH, 0);
    em = 96;
#ifdef __EMSCRIPTEN__
    float rec[95 * 4];
    const int ch = rasterFont(buf.data(), AW, AH, P, em, rec);
    for (int i = 0; i < 95; ++i) {
        const float *r = rec + i * 4;
        g[i] = {r[0] / AW, r[1] / AH, (r[0] + r[2]) / AW, (r[1] + ch) / AH, r[2], r[3]};
    }
    cellH = (float)ch;
    pad = P;
#else
    CTFontRef font = CTFontCreateWithName(CFSTR("Futura-CondensedExtraBold"), em, nullptr);
    if (!font) return false;
    float asc = (float)CTFontGetAscent(font), desc = (float)CTFontGetDescent(font);
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceGray();
    CGContextRef ctx = CGBitmapContextCreate(buf.data(), AW, AH, 8, AW, cs, kCGImageAlphaNone);
    CGContextSetGrayFillColor(ctx, 1, 1);
    int ch = (int)std::ceil(asc + desc) + 2 * P, x = 1, y = 1;
    for (int c = 32; c < 127; ++c) {
        UniChar u = (UniChar)c;
        CGGlyph gl = 0;
        CTFontGetGlyphsForCharacters(font, &u, &gl, 1);
        CGSize adv;
        CTFontGetAdvancesForGlyphs(font, kCTFontOrientationDefault, &gl, &adv, 1);
        int cw = (int)std::ceil(adv.width) + 2 * P;
        if (x + cw + 1 > AW) { x = 1; y += ch + 1; }
        if (y + ch > AH) break;
        CGPoint p = CGPointMake(x + P, AH - (y + P + asc));
        CTFontDrawGlyphs(font, &gl, &p, 1, ctx);
        g[c - 32] = {x / (float)AW, y / (float)AH, (x + cw) / (float)AW, (y + ch) / (float)AH, (float)cw, (float)adv.width};
        x += cw + 1;
    }
    cellH = (float)ch;
    pad = P;
    CGContextRelease(ctx);
    CGColorSpaceRelease(cs);
    CFRelease(font);
#endif

    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, AW, AH, 0, GL_RED, GL_UNSIGNED_BYTE, buf.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    prog = glCreateProgram();
    for (auto [type, src] : {std::pair<GLenum, const char*>{GL_VERTEX_SHADER, kVS}, {GL_FRAGMENT_SHADER, kFS}}) {
        GLuint s = glCreateShader(type);
        const std::string text = glslSource(src);
        const char* ptr = text.c_str();
        glShaderSource(s, 1, &ptr, nullptr);
        glCompileShader(s);
        glAttachShader(prog, s);
    }
    glLinkProgram(prog);
    GLint ok = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) { std::fprintf(stderr, "HUD shader failed\n"); return false; }
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glGenBuffers(1, &vbo);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    const int n[3] = {2, 2, 4};
    for (int i = 0, off = 0; i < 3; off += n[i++]) {
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i, n[i], GL_FLOAT, GL_FALSE, 32, (void*)(off * sizeof(float)));
    }
    glBindVertexArray(0);
    return true;
}

void Hud::begin(int pxW, int pxH) {
    W = 720.0f * pxW / pxH;
    v.clear();
}

void Hud::quad(const float (*p)[2], const float (*uv)[2], Rgba a, Rgba b) {
    for (int i : {0, 1, 2, 0, 2, 3}) {
        const Rgba& c = i == 1 || i == 2 ? b : a;
        v.insert(v.end(), {p[i][0], p[i][1], uv ? uv[i][0] : -1, uv ? uv[i][1] : -1, c.r, c.g, c.b, c.a});
    }
}

void Hud::bar(float x, float y, float w, float h, float s, Rgba a, Rgba b) {
    const float p[4][2] = {{x + s, y}, {x + w + s, y}, {x + w, y + h}, {x, y + h}};
    quad(p, nullptr, a, b);
}

float Hud::textWidth(const char* s, float size) const {
    float w = 0;
    for (; *s; ++s) if (*s >= 32 && *s < 127) w += g[*s - 32].adv;
    return w * size / em;
}

void Hud::run(float x, float y, float size, const char* s, Rgba c) {
    const float k = size / em, h = cellH * k;
    for (; *s; ++s) {
        if (*s < 32 || *s >= 127) continue;
        const Glyph& q = g[*s - 32];
        float x0 = x - pad * k, w = q.w * k, sl = h * kSlant;
        const float p[4][2] = {{x0 + sl, y}, {x0 + w + sl, y}, {x0 + w, y + h}, {x0, y + h}};
        const float uv[4][2] = {{q.u0, q.v0}, {q.u1, q.v0}, {q.u1, q.v1}, {q.u0, q.v1}};
        quad(p, uv, c, c);
        x += q.adv * k;
    }
}

void Hud::text(float x, float y, float size, const char* s, Rgba c, float align, float outline, Rgba oc) {
    x -= textWidth(s, size) * align;
    oc.a *= c.a;
    if (outline > 0)
        for (int i = 0; i < 12; ++i)
            run(x + std::cos(i * 0.5236f) * outline, y + std::sin(i * 0.5236f) * outline + outline * 0.4f, size, s, oc);
    run(x, y, size, s, c);
}

void Hud::end() {
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(prog);
    glUniform1f(glGetUniformLocation(prog, "uW"), W);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, tex);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, v.size() * sizeof(float), v.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)(v.size() / 8));
    glBindVertexArray(0);
    glDisable(GL_BLEND);
}
