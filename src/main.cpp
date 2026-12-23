// Hair simulation experiment: a mannequin head with simulated hair and a
// control panel for hair shape, physics, wind, head motion and appearance.
#include <SDL3/SDL.h>
#include <OpenGL/gl3.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "hair_sim.h"
#include "renderer.h"
#include "ui.h"

namespace {

const float kHairColors[7][3] = {
    {0.012f, 0.011f, 0.011f},  // black
    {0.10f, 0.055f, 0.03f},    // brown
    {0.58f, 0.40f, 0.19f},     // blonde
    {0.40f, 0.10f, 0.03f},     // red
    {0.55f, 0.56f, 0.58f},     // silver
    {0.75f, 0.16f, 0.38f},     // pink
    {0.07f, 0.22f, 0.70f},     // blue
};

// Typical shape and stiffness for each hair type; applied when the type is switched.
void applyTypePreset(HairParams& p) {
    switch (p.type) {
        case Straight: p.curlRadiusMm = 0;  p.curlPitchMm = 60; p.frizz = 0.10f; p.stiffness = 0.20f; p.hold = 0.25f; break;
        case Wavy:     p.curlRadiusMm = 9;  p.curlPitchMm = 75; p.frizz = 0.25f; p.stiffness = 0.60f; p.hold = 0.25f; break;
        case Curly:    p.curlRadiusMm = 11; p.curlPitchMm = 34; p.frizz = 0.35f; p.stiffness = 0.70f; p.hold = 0.30f; break;
        case Coily:    p.curlRadiusMm = 5;  p.curlPitchMm = 11; p.frizz = 0.70f; p.stiffness = 0.85f; p.hold = 0.50f; break;
    }
}

void saveBMP(const char* path, int w, int h) {
    int rowBytes = (w * 3 + 3) & ~3;
    std::vector<unsigned char> px((size_t)rowBytes * h);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glReadBuffer(GL_BACK);
    glReadPixels(0, 0, w, h, GL_BGR, GL_UNSIGNED_BYTE, px.data());
    unsigned char hdr[54] = {'B', 'M'};
    auto put = [&](int off, unsigned v) { std::memcpy(hdr + off, &v, 4); };
    put(2, 54 + (unsigned)px.size()); put(10, 54); put(14, 40); put(18, w); put(22, h);
    hdr[26] = 1; hdr[28] = 24;
    put(34, (unsigned)px.size());
    if (FILE* f = std::fopen(path, "wb")) {
        std::fwrite(hdr, 1, 54, f);
        std::fwrite(px.data(), 1, px.size(), f);
        std::fclose(f);
    }
}

}  // namespace

int main(int argc, char** argv) {
    HairParams params;
    RenderSettings look;
    Camera cam;
    int colorIdx = 1, motion = 0;
    float motionSpeed = 1.0f;

    // Optional command-line overrides (mainly for automated screenshots).
    const char* shotPath = nullptr;
    int shotFrames = 240;
    for (int i = 1; i + 1 < argc; i += 2) {
        std::string a = argv[i];
        const char* v = argv[i + 1];
        if (a == "--shot") shotPath = v;
        else if (a == "--frames") shotFrames = std::atoi(v);
        else if (a == "--type") { params.type = std::atoi(v); applyTypePreset(params); }
        else if (a == "--length") params.lengthCm = (float)std::atof(v);
        else if (a == "--strands") params.strands = std::atoi(v);
        else if (a == "--points") params.points = std::atoi(v);
        else if (a == "--gravity") params.gravity = (float)std::atof(v);
        else if (a == "--wind") params.windSpeed = (float)std::atof(v);
        else if (a == "--motion") motion = std::atoi(v);
        else if (a == "--stiffness") params.stiffness = (float)std::atof(v);
        else if (a == "--volume") params.volume = (float)std::atof(v);
        else if (a == "--cohesion") params.cohesion = (float)std::atof(v);
        else if (a == "--hold") params.hold = (float)std::atof(v);
        else if (a == "--color") colorIdx = std::atoi(v) % 7;
        else if (a == "--camyaw") cam.yaw = (float)std::atof(v);
        else std::fprintf(stderr, "Unknown option %s\n", a.c_str());
    }

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 1);
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 4);
    SDL_Window* window = SDL_CreateWindow("Hair Simulation", 1320, 860,
                                          SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!window) {
        std::fprintf(stderr, "Could not create window: %s\n", SDL_GetError());
        return 1;
    }
    SDL_GLContext gl = SDL_GL_CreateContext(window);
    if (!gl) {
        std::fprintf(stderr, "Could not create OpenGL 4.1 context: %s\n", SDL_GetError());
        return 1;
    }
    SDL_GL_SetSwapInterval(shotPath ? 0 : 1);

    int winW, winH, pxW, pxH;
    SDL_GetWindowSize(window, &winW, &winH);
    SDL_GetWindowSizeInPixels(window, &pxW, &pxH);

    Renderer renderer;
    UI ui;
    if (!renderer.init() || !ui.init((float)pxW / winW)) {
        std::fprintf(stderr, "Renderer setup failed\n");
        return 1;
    }

    HairSim sim;
    const float dt = 1.0f / 60.0f;
    float headYaw = 0, headPitch = 0;        // current head pose
    float manualYaw = 0, manualPitch = 0;    // set by dragging with the right mouse button
    float motionT = 0;

    // Builds the hair and lets it fall into place before it is shown.
    auto resetHair = [&] {
        sim.rebuild(params, headYaw, headPitch);
        HairParams calm = params;
        calm.windSpeed = 0;
        for (int i = 0; i < 90; ++i) sim.step(calm, dt, headYaw, headPitch, headYaw, headPitch);
    };
    resetHair();

    bool running = true, paused = false, showUI = true;
    Uint64 lastTicks = SDL_GetTicksNS();
    double accumulator = 0, simMs = 0, fps = 60;
    int frame = 0;

    while (running) {
        float wheel = 0;
        float mx, my;
        SDL_MouseButtonFlags buttons = SDL_GetMouseState(&mx, &my);
        bool overPanel = showUI && ui.mouseOverPanel();

        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            switch (e.type) {
                case SDL_EVENT_QUIT: running = false; break;
                case SDL_EVENT_KEY_DOWN:
                    if (e.key.key == SDLK_ESCAPE) running = false;
                    else if (e.key.key == SDLK_SPACE) paused = !paused;
                    else if (e.key.key == SDLK_H) showUI = !showUI;
                    else if (e.key.key == SDLK_R) { manualYaw = manualPitch = 0; resetHair(); }
                    break;
                case SDL_EVENT_MOUSE_WHEEL:
                    if (overPanel) wheel += e.wheel.y;
                    else cam.dist = clampf(cam.dist * std::exp(-e.wheel.y * 0.08f), 0.35f, 3.5f);
                    break;
                case SDL_EVENT_MOUSE_MOTION:
                    if (ui.dragging() || overPanel) break;
                    if ((e.motion.state & SDL_BUTTON_RMASK) ||
                        ((e.motion.state & SDL_BUTTON_LMASK) && (SDL_GetModState() & SDL_KMOD_SHIFT))) {
                        // Grab the head: drag to turn and tilt it.
                        manualYaw = clampf(manualYaw + e.motion.xrel * 0.008f, -1.4f, 1.4f);
                        manualPitch = clampf(manualPitch + e.motion.yrel * 0.006f, -0.6f, 0.7f);
                    } else if (e.motion.state & SDL_BUTTON_LMASK) {
                        cam.yaw -= e.motion.xrel * 0.008f;
                        cam.pitch = clampf(cam.pitch + e.motion.yrel * 0.006f, -1.2f, 1.4f);
                    }
                    break;
                default: break;
            }
        }
        SDL_GetWindowSize(window, &winW, &winH);
        SDL_GetWindowSizeInPixels(window, &pxW, &pxH);

        // --- Control panel -------------------------------------------------
        bool restChanged = false;
        if (showUI) {
            ui.begin((float)winW, (float)winH, mx, my, (buttons & SDL_BUTTON_LMASK) != 0, wheel);

            ui.header("HAIR TYPE");
            static const char* const types[] = {"Straight", "Wavy", "Curly", "Coily"};
            if (ui.segmented(types, 4, &params.type)) { applyTypePreset(params); restChanged = true; }

            ui.header("SHAPE");
            restChanged |= ui.slider("Length", &params.lengthCm, 3.0f, 90.0f, "%.0f cm");
            restChanged |= ui.slider("Length variation", &params.lengthVar, 0.0f, 0.8f, "%.2f");
            restChanged |= ui.slider("Curl size", &params.curlRadiusMm, 0.0f, 30.0f, "%.1f mm");
            restChanged |= ui.slider("Curl spacing", &params.curlPitchMm, 6.0f, 150.0f, "%.0f mm");
            restChanged |= ui.slider("Frizz", &params.frizz, 0.0f, 1.0f, "%.2f");
            restChanged |= ui.slider("Comb back", &params.comb, 0.0f, 1.0f, "%.2f");
            ui.sliderInt("Strands", &params.strands, 500, 20000);
            ui.sliderInt("Points / strand", &params.points, 8, 32);

            ui.header("PHYSICS");
            ui.slider("Gravity", &params.gravity, -5.0f, 30.0f, "%.1f m/s2");
            ui.slider("Stiffness", &params.stiffness, 0.0f, 1.0f, "%.2f");
            ui.slider("Style hold", &params.hold, 0.0f, 1.0f, "%.2f");
            ui.slider("Air drag", &params.airDrag, 0.0f, 10.0f, "%.1f");
            ui.slider("Cohesion", &params.cohesion, 0.0f, 1.0f, "%.2f");
            ui.slider("Volume", &params.volume, 0.0f, 1.0f, "%.2f");

            ui.header("WIND");
            ui.slider("Speed", &params.windSpeed, 0.0f, 20.0f, "%.1f m/s");
            ui.slider("Direction", &params.windDirDeg, 0.0f, 360.0f, "%.0f deg");
            ui.slider("Turbulence", &params.turbulence, 0.0f, 1.0f, "%.2f");

            ui.header("HEAD MOTION");
            static const char* const motions[] = {"Still", "Turn", "Nod", "Shake"};
            ui.segmented(motions, 4, &motion);
            ui.slider("Motion speed", &motionSpeed, 0.2f, 3.0f, "%.1fx");

            ui.header("LOOK");
            ui.swatches(kHairColors, 7, &colorIdx);
            ui.slider("Thickness", &look.thicknessMm, 0.2f, 2.0f, "%.2f mm");
            ui.slider("Shine", &look.shine, 0.0f, 1.5f, "%.2f");

            const char* const actions[] = {"Reset hair", paused ? "Resume" : "Pause", "Defaults"};
            int clicked = ui.buttonRow(actions, 3);
            if (clicked == 0) { manualYaw = manualPitch = 0; resetHair(); }
            if (clicked == 1) paused = !paused;
            if (clicked == 2) {
                params = HairParams{};
                look = RenderSettings{};
                colorIdx = 1; motion = 0; motionSpeed = 1.0f;
                manualYaw = manualPitch = 0;
                resetHair();
            }
            ui.endPanel();
        }
        look.hairColor = {kHairColors[colorIdx][0], kHairColors[colorIdx][1], kHairColors[colorIdx][2]};

        // Strand / point counts change the particle layout: rebuild once the slider is released.
        if (!ui.dragging() && (params.strands != sim.N || params.points != sim.K)) resetHair();
        else if (restChanged) sim.updateRestShape(params);

        // --- Simulation (fixed time step) ---------------------------------
        Uint64 now = SDL_GetTicksNS();
        double frameSec = (now - lastTicks) * 1e-9;
        lastTicks = now;
        fps += (1.0 / std::max(frameSec, 1e-4) - fps) * 0.05;
        accumulator = shotPath ? dt : std::min(accumulator + frameSec, 2.0 * dt);
        while (accumulator >= dt * 0.999) {
            accumulator -= dt;
            if (paused) continue;
            motionT += dt * motionSpeed;
            float yaw = manualYaw, pitch = manualPitch;
            if (motion == 1) yaw += 0.9f * std::sin(motionT * 1.3f);
            if (motion == 2) pitch += 0.38f * std::sin(motionT * 2.2f);
            if (motion == 3) yaw += 0.45f * std::sin(motionT * 5.5f);
            // Ease toward the target so grabbing the head never teleports it.
            float newYaw = headYaw + (yaw - headYaw) * 0.25f, newPitch = headPitch + (pitch - headPitch) * 0.25f;
            Uint64 t0 = SDL_GetTicksNS();
            sim.step(params, dt, headYaw, headPitch, newYaw, newPitch);
            simMs += ((SDL_GetTicksNS() - t0) * 1e-6 - simMs) * 0.05;
            headYaw = newYaw;
            headPitch = newPitch;
        }

        // --- Draw ----------------------------------------------------------
        float shift = showUI ? (UI::kPanelX + UI::kPanelW) / winW : 0.0f;
        renderer.draw(sim, look, cam, rotYawPitch(headYaw, headPitch), pxW, pxH, shift);
        if (showUI) {
            char stats[160];
            std::snprintf(stats, sizeof stats, "%.0f fps   sim %.1f ms   %d strands x %d points", fps, simMs, sim.N, sim.K);
            const Color dim{0.78f, 0.80f, 0.84f, 0.85f};
            ui.text(winW - ui.textWidth(stats) - 14, 12, stats, dim);
            const char* help = "Drag: orbit    Scroll: zoom    Right-drag: move the head    Space: pause    R: reset    H: hide panel";
            ui.text(winW - ui.textWidth(help) - 14, winH - 26.0f, help, dim);
            ui.end();
        }

        if (shotPath && ++frame >= shotFrames) {
            saveBMP(shotPath, pxW, pxH);
            std::printf("saved %s (%dx%d), sim %.2f ms/step\n", shotPath, pxW, pxH, simMs);
            running = false;
        }
        SDL_GL_SwapWindow(window);
    }

    SDL_GL_DestroyContext(gl);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
