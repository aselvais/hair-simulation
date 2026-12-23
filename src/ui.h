// A very small immediate-mode control panel (sliders, segmented buttons,
// colour swatches) drawn with OpenGL. Text uses the macOS system font.
#pragma once
#include <vector>

struct Color { float r, g, b, a; };

class UI {
public:
    static constexpr float kPanelX = 10, kPanelW = 318;

    bool init(float pixelScale);
    // Coordinates are in window points (not pixels), y down.
    void begin(float winW, float winH, float mx, float my, bool mouseDown, float wheel);
    void header(const char* label);
    bool slider(const char* label, float* v, float lo, float hi, const char* fmt);
    bool sliderInt(const char* label, int* v, int lo, int hi);
    bool segmented(const char* const* options, int n, int* v);
    bool swatches(const float (*colors)[3], int n, int* v);
    int buttonRow(const char* const* labels, int n);  // index clicked, or -1
    void endPanel();
    void text(float x, float y, const char* s, Color c);  // free text, after endPanel()
    float textWidth(const char* s) const;
    void end();

    bool mouseOverPanel() const { return overPanel; }
    bool dragging() const { return active != nullptr; }

private:
    struct Glyph { float u0, v0, u1, v1, w, adv; };
    Glyph glyphs[95];
    float scale = 1, lineH = 16, padL = 1;
    unsigned tex = 0, prog = 0, vao = 0, vbo = 0;
    int uScreen = -1;
    std::vector<float> verts;

    float W = 0, H = 0, mx = 0, my = 0;
    bool down = false, wasDown = false, pressed = false, overPanel = false;
    const void* active = nullptr;
    float cy = 0, scroll = 0, contentH = 0;

    void rect(float x, float y, float w, float h, Color c);
    void drawText(float x, float y, const char* s, Color c);
    bool hit(float x, float y, float w, float h) const;
    void flush(size_t first, size_t last, bool scissor);
    size_t bgEnd = 0, panelEnd = 0;
};
