// ROBOT RUMBLE - a 3D one-on-one fighting game. Two robots, one arena, simulated hair.
#include <SDL3/SDL.h>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <emscripten/html5.h>
#endif

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "../src/parallel.h"
#include "audio.h"
#include "effects.h"
#include "fight.h"
#include "gfx.h"
#include "gl.h"
#include "hud.h"
#include "robot.h"
#include "stage.h"

namespace {

// How much hair this build can afford to simulate.
#if !defined(__EMSCRIPTEN__)
constexpr bool kWeb = false;
constexpr float kHairShare = 1;
#elif defined(__EMSCRIPTEN_PTHREADS__)
constexpr bool kWeb = true;
constexpr float kHairShare = 0.55f;
#else
constexpr bool kWeb = true;
constexpr float kHairShare = 0.3f;
#endif

HairParams wornHair(int i) {
    HairParams p = robotDesign(i).hair;
    p.strands = (int)(p.strands * kHairShare);
    if (kHairShare < 0.5f) { p.points = p.points * 3 / 4; p.substeps = 2; }
    return p;
}

// Runs both at once where that is possible. The web builds spread the work of each instead.
template <class A, class B>
void both(A&& a, B&& b) {
#ifdef __EMSCRIPTEN__
    a();
    b();
#else
    std::thread t(a);
    b();
    t.join();
#endif
}

void saveBMP(const char* path, int w, int h) {
#ifdef __EMSCRIPTEN__
    (void)path, (void)w, (void)h;
#else
    int row = (w * 3 + 3) & ~3;
    std::vector<unsigned char> px((size_t)row * h);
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
#endif
}

struct Binding { SDL_Scancode key; unsigned btn; };
// Physical key positions, so the layout is the same on QWERTY and AZERTY keyboards.
const Binding kKeysA[] = {{SDL_SCANCODE_W, kUp}, {SDL_SCANCODE_S, kDown}, {SDL_SCANCODE_A, kLeft}, {SDL_SCANCODE_D, kRight},
                          {SDL_SCANCODE_F, kLP}, {SDL_SCANCODE_G, kHP}, {SDL_SCANCODE_V, kLK}, {SDL_SCANCODE_B, kHK}, {SDL_SCANCODE_H, kSpecial}};
const Binding kKeysB[] = {{SDL_SCANCODE_UP, kUp}, {SDL_SCANCODE_DOWN, kDown}, {SDL_SCANCODE_LEFT, kLeft}, {SDL_SCANCODE_RIGHT, kRight},
                          {SDL_SCANCODE_K, kLP}, {SDL_SCANCODE_L, kHP}, {SDL_SCANCODE_COMMA, kLK}, {SDL_SCANCODE_PERIOD, kHK}, {SDL_SCANCODE_SEMICOLON, kSpecial}};
std::string keyName(SDL_Scancode s) { return SDL_GetKeyName(SDL_GetKeyFromScancode(s, SDL_KMOD_NONE, false)); }

unsigned padButtons(SDL_Gamepad* p) {
    if (!p) return 0;
    auto b = [&](SDL_GamepadButton x) { return SDL_GetGamepadButton(p, x); };
    float x = SDL_GetGamepadAxis(p, SDL_GAMEPAD_AXIS_LEFTX) / 32767.0f, y = SDL_GetGamepadAxis(p, SDL_GAMEPAD_AXIS_LEFTY) / 32767.0f;
    unsigned r = 0;
    if (b(SDL_GAMEPAD_BUTTON_DPAD_UP) || y < -0.55f) r |= kUp;
    if (b(SDL_GAMEPAD_BUTTON_DPAD_DOWN) || y > 0.55f) r |= kDown;
    if (b(SDL_GAMEPAD_BUTTON_DPAD_LEFT) || x < -0.45f) r |= kLeft;
    if (b(SDL_GAMEPAD_BUTTON_DPAD_RIGHT) || x > 0.45f) r |= kRight;
    if (b(SDL_GAMEPAD_BUTTON_WEST)) r |= kLP;
    if (b(SDL_GAMEPAD_BUTTON_NORTH)) r |= kHP;
    if (b(SDL_GAMEPAD_BUTTON_SOUTH)) r |= kLK;
    if (b(SDL_GAMEPAD_BUTTON_EAST)) r |= kHK;
    if (b(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) || b(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)) r |= kSpecial;
    return r;
}

const Rgba kWhite{1, 1, 1, 1}, kGold{1.0f, 0.80f, 0.30f, 1};
const char* kLevels[3] = {"EASY", "NORMAL", "HARD"};

class Game {
public:
    enum class Mode { Title, Playing, Paused } mode = Mode::Title;
    static constexpr int kItems = kWeb ? 3 : 4;   // a web page has nothing to quit to
    Match match;
    HairSim sim[2];
    HairBody worn[2];          // pose the hair was last simulated at
    Effects fx;
    Audio audio;
    Hud hud;
    float alpha = 1;           // position between the previous and the current rule tick
    float clock = 0;
    int titleT = 0, menu = 0, level = 1;
    bool quit = false, sound = true;
    View cam;
    bool camReady = false;
    Vec3 lastTip[2];
    double simMs = 0;
    float hairTime = 0;        // ticks the hair still has to catch up with

    void setup(bool withSound) {
        both([&] { settle(0); }, [&] { settle(1); });
        sound = withSound;
        if (sound && !audio.init()) std::fprintf(stderr, "No audio device: %s\n", SDL_GetError());
        toTitle();
    }

    void toTitle() {
        mode = Mode::Title;
        titleT = 0;
        match.cpu[0] = match.cpu[1] = true;
        match.cpuLevel = 2;
        match.newMatch();
        audio.setMusicGain(0.42f);
    }
    void startMatch(int players) {
        mode = Mode::Playing;
        match.cpu[0] = players == 0;
        match.cpu[1] = players < 2;
        match.cpuLevel = level;
        match.newMatch();
        camReady = false;
        audio.play(Sfx::Select);
        audio.setMusicGain(0.55f);
    }

    // One 1/60 s frame. in: buttons held by each player.
    void tick(unsigned in0, unsigned in1) {
        if (mode == Mode::Title) ++titleT;
        if (mode == Mode::Paused) return;
        clock += 1.0f / 60;
        float ts = match.timeScale();
        alpha += ts;
        if (alpha > 1.0001f) {
            alpha -= 1;
            match.advance(in0, in1);
            for (const Event& e : match.events) react(e);
            if (mode == Mode::Title && match.phase == Phase::MatchEnd) match.newMatch();
        }
        alpha = std::min(alpha, 1.0f);
        fx.update(ts);
        Skeleton sk[2] = {match.f[0].skeleton(alpha), match.f[1].skeleton(alpha)};
        limbEffects(sk, ts);
        hairTime += ts;
        moveCamera(sk);
    }

    // Once per picture, however many ticks it covers: a slow machine must not get extra work
    // for being late.
    void updateHair() {
        if (hairTime <= 0) return;
        Skeleton sk[2] = {match.f[0].skeleton(alpha), match.f[1].skeleton(alpha)};
        Uint64 t0 = SDL_GetTicksNS();
        both([&] { stepHair(0, sk[0], hairTime); }, [&] { stepHair(1, sk[1], hairTime); });
        simMs += ((SDL_GetTicksNS() - t0) * 1e-6 - simMs) * 0.05;
        hairTime = 0;
    }

    void build(Scene& s) {
        s = Scene{};
        s.time = clock;
        s.view = cam;
        for (int i = 0; i < 2; ++i) {
            const Fighter& f = match.f[i];
            s.robot[i].skel = f.skeleton(alpha);
            s.robot[i].hair = &sim[i];
            s.robot[i].flash = f.flash * 0.15f;
            s.robot[i].openHands = f.st == St::Attack && f.move == mBlast;
            s.robot[i].power = f.hp <= 0 ? 0.25f + 0.4f * (std::sin(clock * 31) > 0.3f) : 1.0f + f.charge * 0.8f;
        }
        fx.addTo(s);
        s.dim = mode == Mode::Paused ? 0.6f : mode == Mode::Title ? 0.30f : 0;
        if (match.phase == Phase::KO && match.phaseT < 4) s.white = std::max(s.white, 0.5f);
        float a = fx.shake * fx.shake * 0.014f;
        s.view.shiftX = a * std::sin(clock * 83);
        s.view.shiftY = a * std::sin(clock * 97 + 1);
    }

    void menuKey(SDL_Scancode k) {
        const bool up = k == SDL_SCANCODE_UP || k == SDL_SCANCODE_W, down = k == SDL_SCANCODE_DOWN || k == SDL_SCANCODE_S;
        const bool left = k == SDL_SCANCODE_LEFT || k == SDL_SCANCODE_A, right = k == SDL_SCANCODE_RIGHT || k == SDL_SCANCODE_D;
        const bool ok = k == SDL_SCANCODE_RETURN || k == SDL_SCANCODE_KP_ENTER || k == SDL_SCANCODE_SPACE;
        const bool esc = k == SDL_SCANCODE_ESCAPE;
        if (mode == Mode::Title) {
            if (up || down) { menu = (menu + (down ? 1 : kItems - 1)) % kItems; audio.play(Sfx::Blip); }
            if ((left || right) && menu == 0) { level = std::clamp(level + (right ? 1 : -1), 0, 2); audio.play(Sfx::Blip); }
            if (ok) { if (menu == 3) quit = true; else startMatch(menu == 0 ? 1 : menu == 1 ? 2 : 0); }
            if (esc && !kWeb) quit = true;
        } else if (mode == Mode::Paused) {
            if (esc || ok) { mode = Mode::Playing; audio.setMusicGain(0.55f); }
            if (k == SDL_SCANCODE_Q) toTitle();
        } else if (match.phase == Phase::MatchEnd && match.phaseT > 30) {
            if (ok) { audio.play(Sfx::Select); match.newMatch(); camReady = false; }
            if (esc) toTitle();
        } else if (esc) {
            mode = Mode::Paused;
            audio.setMusicGain(0.15f);
        }
    }

    void drawHud(int pxW, int pxH, int pads) {
        hud.begin(pxW, pxH);
        if (mode == Mode::Title) drawTitle(pads);
        else {
            drawBars();
            drawCalls();
            if (mode == Mode::Paused) drawPause();
        }
        hud.end();
    }

private:
    void settle(int i) {
        const HairParams p = wornHair(i);
        match.f[i].x = i ? 1.05f : -1.05f;
        match.f[i].facing = i ? -1 : 1;
        match.f[i].turn = match.f[i].prevTurn = (float)i;
        match.f[i].prevX = match.f[i].x;
        worn[i] = hairBody(match.f[i].skeleton());
        sim[i].rebuild(p, worn[i].head);
        for (int k = 0; k < 90; ++k) sim[i].step(p, 1.0f / 60, worn[i], worn[i]);
    }

    void stepHair(int i, const Skeleton& sk, float ts) {
        HairParams p = wornHair(i);
        p.windSpeed = 1.1f;
        p.windDirDeg = 80;
        p.turbulence = 0.9f;
        HairBody now = hairBody(sk);
        // A new round moves her in one jump; take the hair along instead of dragging it.
        if (length(now.head.t - worn[i].head.t) > 0.45f) {
            sim[i].teleport(worn[i].head, now.head);
            worn[i] = now;
        }
        sim[i].step(p, ts / 60, worn[i], now);
        worn[i] = now;
    }

    void react(const Event& e) {
        const float pan = e.pos.x / 6;
        const Vec3 own = robotDesign(e.who & 1).energy, foe = robotDesign((e.who & 1) ^ 1).energy;
        auto play = [&](Sfx s, float g = 1, float pitch = 1) { audio.play(s, g * (mode == Mode::Title ? 0.35f : 1), pan, pitch); };
        const float vary = 0.94f + 0.12f * std::fmod(clock * 7.7f, 1.0f);
        switch (e.type) {
            case Ev::Whoosh: play(Sfx::Whoosh, 0.35f + 0.3f * e.power, 1.35f - 0.4f * e.power); break;
            case Ev::Hit: play(e.power > 0.6f ? Sfx::HitHeavy : Sfx::HitLight, 0.9f, vary); fx.hit(e.pos, foe, clampf(e.power, 0.3f, 1.3f)); break;
            case Ev::Block: play(Sfx::Block, 0.6f, vary); fx.block(e.pos); break;
            case Ev::Blast: play(Sfx::Blast, 0.75f, e.who ? 1.12f : 0.94f); fx.burst(e.pos, own, 1); break;
            case Ev::Clash: play(Sfx::Clash); fx.burst(e.pos, {1, 0.8f, 0.9f}, 1.7f); break;
            case Ev::Jump: play(Sfx::Jump, 0.6f); fx.dust(e.pos, 0.6f); break;
            case Ev::Land: play(Sfx::Land, 0.6f); fx.dust(e.pos, 0.8f); break;
            case Ev::Fall: play(Sfx::Fall, 0.9f); fx.dust(e.pos, 2); fx.shake = std::max(fx.shake, 0.55f); break;
            case Ev::Rise: play(Sfx::Rise, 0.8f); break;
            case Ev::Spin: play(Sfx::Spin, 0.9f); break;
            case Ev::KO: play(Sfx::Gong, 1); fx.hit(e.pos, foe, 1.6f); break;
            case Ev::Round: play(Sfx::Bell, 0.8f); break;
            case Ev::Fight: play(Sfx::Fight, 0.9f); break;
            case Ev::TimeUp: play(Sfx::Gong, 0.8f); break;
            case Ev::Win: play(Sfx::Bell, 0.8f, 1.2f); break;
            case Ev::Perfect: break;
        }
    }

    void limbEffects(const Skeleton* sk, float ts) {
        for (int i = 0; i < 2; ++i) {
            const Fighter& f = match.f[i];
            const Vec3 c = robotDesign(i).energy;
            if (match.shot[i].on) fx.ball(match.shot[i], lerpf(match.shot[i].prevX, match.shot[i].x, alpha), c, ts);
            if (f.st != St::Attack) { lastTip[i] = {1e9f, 0, 0}; continue; }
            Vec3 l = sk[i].b[HandL].t, r = sk[i].b[HandR].t;
            if (f.move == mBlast) fx.charge((l + r) * 0.5f + Vec3(0, 0.02f, 0.05f), c, f.charge);
            static const int limb[kMoves] = {HandL, HandR, FootL, FootR, HandL, HandR, FootL, FootR, HandR, FootR, -1, HandR, FootR};
            int b = limb[f.move];
            if (b < 0) continue;
            if (f.facing < 0) b = b % 2 == HandL % 2 ? b + 1 : b - 1;
            Vec3 tip = sk[i].b[b].toWorld({0, -0.05f, 0.03f});
            if (length(tip - lastTip[i]) < 1.0f && match.hitstop == 0) fx.trail(lastTip[i], tip, c, b >= FootL ? 0.055f : 0.045f);
            lastTip[i] = tip;
        }
    }

    void moveCamera(const Skeleton* sk) {
        const Fighter &a = match.f[0], &b = match.f[1];
        Vec3 ha = sk[0].b[Pelvis].t, hb = sk[1].b[Pelvis].t;
        float mid = (ha.x + hb.x) * 0.5f, gap = std::fabs(ha.x - hb.x), high = std::max(ha.y, hb.y);
        float dist = clampf(3.15f + gap * 0.62f + std::max(0.0f, high - 1.0f) * 0.75f, 3.75f, 6.2f);
        View v;
        v.fov = 0.56f;
        v.target = {clampf(mid, -2.6f, 2.6f), 0.93f + std::max(0.0f, high - 1.0f) * 0.42f, 0};
        v.eye = v.target + Vec3(0, 0.28f, dist);
        float follow = 0.14f;
        const float t = (float)match.phaseT;
        if (mode == Mode::Title) {   // slow drift around the demo fight
            float w = 0.42f * std::sin(clock * 0.16f);
            v.eye = v.target + Vec3(std::sin(w) * dist, 0.10f + 0.25f * std::sin(clock * 0.11f), std::cos(w) * dist);
            follow = 0.06f;
        } else if (match.phase == Phase::Intro && match.round == 1) {
            // Sweep past both fighters, then settle into the side view.
            float u = smoothstep(0, 96, t), w = lerpf(0.95f, 0, u);
            float d = lerpf(2.7f, dist, u);
            v.target.y = lerpf(1.25f, v.target.y, u);
            v.target.x = lerpf(-0.75f, v.target.x, u);
            v.eye = v.target + Vec3(std::sin(w) * d, lerpf(-0.25f, 0.28f, u), std::cos(w) * d);
            if (!camReady) { cam = v; camReady = true; }
            follow = 0.5f;
        } else if (match.phase == Phase::KO && match.winner < 2) {
            const float k = smoothstep(0, 26, t);
            v.eye = v.target + Vec3(0.75f * k * (match.winner ? 1 : -1), 0.05f, dist * (1 - 0.20f * k));
            follow = 0.10f;
        } else if ((match.phase == Phase::RoundEnd || match.phase == Phase::MatchEnd) && match.winner < 2) {
            const Fighter& w = match.winner ? b : a;
            Vec3 h = sk[match.winner].b[Chest].t;
            float sway = 0.20f * std::sin(clock * 0.5f);
            v.target = {h.x + 0.06f, h.y + 0.06f, 0};
            v.eye = v.target + Vec3(w.facing * (0.75f + sway), -0.12f, 2.55f);
            follow = 0.055f;
        }
        if (!camReady) { cam = v; camReady = true; }
        cam.eye = cam.eye + (v.eye - cam.eye) * follow;
        cam.target = cam.target + (v.target - cam.target) * follow;
        if (mode != Mode::Title && match.phase == Phase::Fight) {   // keep up with jumps
            cam.eye.y += (v.eye.y - cam.eye.y) * 0.22f;
            cam.target.y += (v.target.y - cam.target.y) * 0.22f;
            cam.eye.z += (v.eye.z - cam.eye.z) * 0.10f;
        }
        cam.fov = v.fov;
    }

    void drawBars() {
        const float W = hud.width(), bw = W * 0.5f - 78, y = 34, h = 25;
        for (int i = 0; i < 2; ++i) {
            const Fighter& f = match.f[i];
            const Vec3 e = robotDesign(i).energy;
            const float s = i ? 10.0f : -10.0f, x = i ? W * 0.5f + 48 : 30;
            auto fill = [&](float frac, float inset, Rgba a, Rgba b) {   // drains toward the centre
                float w = (bw - inset * 2) * frac;
                hud.bar(i ? x + inset : x + inset + (bw - inset * 2) - w, y + inset, w, h - inset * 2, s, a, b);
            };
            hud.bar(x - 4, y - 4, bw + 8, h + 8, s, {0.95f, 0.90f, 0.85f, 0.95f});
            hud.bar(x - 1, y - 1, bw + 2, h + 2, s, {0.05f, 0.03f, 0.06f, 1});
            fill(f.hpShown / 1000, 1, {0.85f, 0.10f, 0.10f, 1}, {0.85f, 0.10f, 0.10f, 1});
            bool lowHp = f.hp < 250;
            Rgba in{1.0f, 0.86f, 0.28f, 1}, out{1.0f, 0.55f, 0.12f, 1};
            if (lowHp) { float k = 0.7f + 0.3f * std::sin(clock * 9); in = {1.0f * k, 0.38f * k, 0.14f, 1}; out = {0.9f * k, 0.16f * k, 0.10f, 1}; }
            fill(f.hp / 1000, 1, i ? in : out, i ? out : in);
            hud.bar(i ? x + 2 : x + 2, y + 2, bw - 4, 6, s * 0.24f, {1, 1, 1, 0.16f});
            hud.text(i ? W - 34 : 30, y + h + 5, 25, robotDesign(i).name, {0.5f + 0.5f * e.x, 0.5f + 0.5f * e.y, 0.5f + 0.5f * e.z, 1}, (float)i, 2);
            const char* tag = match.cpu[i] ? "CPU" : i ? "2P" : "1P";
            float nw = hud.textWidth(robotDesign(i).name, 25) + 14;
            hud.text(i ? W - 34 - nw : 30 + nw, y + h + 12, 16, tag, {1, 1, 1, 0.75f}, (float)i, 1.5f);
            for (int k = 0; k < 2; ++k) {   // rounds won
                float px = i ? x + 8 + k * 26 : x + bw - 24 - k * 26;
                hud.bar(px - 2, y + h + 9, 20, 14, s * 0.55f, {0.05f, 0.03f, 0.06f, 0.9f});
                if (k < f.wins) hud.bar(px, y + h + 11, 16, 10, s * 0.4f, kGold);
                else hud.bar(px, y + h + 11, 16, 10, s * 0.4f, {0.35f, 0.32f, 0.38f, 0.8f});
            }
            if (match.comboT[i] < 75 && match.comboShown[i] > 1) {
                char t[32];
                std::snprintf(t, sizeof t, "%d", match.comboShown[i]);
                float a = 1 - smoothstep(55, 75, (float)match.comboT[i]), pop = 1 + 0.5f * std::exp(-match.comboT[i] * 0.3f);
                float cx = i ? W - 150 : 60;
                hud.text(cx, 168 - 30 * pop, 74 * pop, t, {1.0f, 0.82f, 0.30f, a}, (float)i, 4);
                hud.text(i ? cx + 16 : cx + 52, 196, 32, "HITS", {1, 1, 1, a}, 0, 3);
            }
        }
        char t[8];
        std::snprintf(t, sizeof t, "%02d", (match.timer + 44) / 45);
        bool hurry = match.timer < 450 && match.phase == Phase::Fight;
        hud.text(W * 0.5f - 4, 14, 58, t, hurry && std::sin(clock * 10) > 0 ? Rgba{1, 0.3f, 0.2f, 1} : kWhite, 0.5f, 3.5f);
    }

    void banner(const char* s, float age, float life, Rgba c, float size = 130, float y = 250) {
        if (age < 0 || age > life) return;
        float in = 1 - std::exp(-age * 0.28f), a = std::min(1.0f, age / 4) * (1 - smoothstep(life - 10, life, age));
        float sz = size * (1 + 1.4f * (1 - in));
        c.a = a;
        hud.bar(-40, y + size * 0.24f, hud.width() + 80, size * 0.92f, 60, {0.04f, 0.02f, 0.07f, 0.55f * a}, {0.35f, 0.05f, 0.12f, 0.55f * a});
        hud.text(hud.width() * 0.5f - 8, y + size * 0.5f - sz * 0.5f, sz, s, c, 0.5f, size * 0.04f);
    }

    void drawCalls() {
        char t[64];
        const float a = (float)match.phaseT;
        if (match.phase == Phase::Intro) {
            if (match.round >= 3 && match.f[0].wins == 1 && match.f[1].wins == 1) std::snprintf(t, sizeof t, "FINAL ROUND");
            else std::snprintf(t, sizeof t, "ROUND %d", match.round);
            banner(t, a - 20, 72, kWhite);
            banner("FIGHT!", a - 96, 44, kGold, 170, 225);
        }
        if (match.phase == Phase::Fight) banner("FIGHT!", a + 22, 44, kGold, 170, 225);
        if (match.phase == Phase::KO) {
            if (match.timer <= 0) banner("TIME UP", a, 95, kWhite);
            else banner(match.winner == 2 ? "DOUBLE K.O." : "K.O.", a, 95, {1.0f, 0.25f, 0.16f, 1}, match.winner == 2 ? 140 : 210, 205);
        }
        const float W = hud.width();
        if (match.phase == Phase::RoundEnd) {
            if (match.winner == 2) banner("DRAW", a - 20, 170, kWhite, 110, 500);
            else {
                std::snprintf(t, sizeof t, "%s WINS", robotDesign(match.winner).name);
                banner(t, a - 30, 160, kGold, 100, 520);
                if (match.f[match.winner].hp >= 1000 && a > 60) hud.text(W * 0.5f, 478, 44, "PERFECT!", kWhite, 0.5f, 3);
            }
        }
        if (match.phase == Phase::MatchEnd) {
            if (match.winner == 2) std::snprintf(t, sizeof t, "DRAW GAME");
            else std::snprintf(t, sizeof t, "%s IS THE CHAMPION", robotDesign(match.winner).name);
            banner(t, a, 1e9f, kGold, 78, 520);
            if (a > 30) hud.text(W * 0.5f, 640, 28, "ENTER  REMATCH        ESC  TITLE", kWhite, 0.5f, 2.5f);
        }
    }

    void controls(float y, bool pads) {
        const float W = hud.width(), size = std::min(19.0f, 19 * W / 1000);
        auto line = [&](float x, const char* who, const Binding* k) {
            std::string s = std::string("MOVE ") + (k == kKeysA ? keyName(k[0].key) + keyName(k[2].key) + keyName(k[1].key) + keyName(k[3].key) : "ARROWS");
            s += "   PUNCH " + keyName(k[4].key) + " " + keyName(k[5].key) + "   KICK " + keyName(k[6].key) + " " + keyName(k[7].key) + "   SPECIAL " + keyName(k[8].key);
            hud.text(x, y, size, who, kGold, 0.5f, 1.5f);
            hud.text(x, y + 26, size, s.c_str(), {1, 1, 1, 0.92f}, 0.5f, 1.5f);
        };
        line(W * 0.27f, "PLAYER 1", kKeysA);
        line(W * 0.73f, "PLAYER 2   (ALSO WORKS FOR PLAYER 1 WHEN SOLO)", kKeysB);
        if (pads) hud.text(W * 0.5f, y + 54, 17, "GAMEPAD CONNECTED", {1, 1, 1, 0.7f}, 0.5f, 1.5f);
    }

    void drawTitle(int pads) {
        const float W = hud.width(), c = W * 0.5f;
        hud.bar(-60, 62, W + 120, 206, 90, {0.05f, 0.02f, 0.08f, 0.72f}, {0.42f, 0.04f, 0.10f, 0.72f});
        const float big = std::min(140.0f, 140 * W / 1130);   // fits narrow windows
        hud.text(c - 12, 34 + (140 - big) * 0.6f, big, "ROBOT RUMBLE", kWhite, 0.5f, 6);
        hud.text(c - 8, 218, 30, "KAGURA  VS  VOLTA", kGold, 0.5f, 2);
        char one[48];
        std::snprintf(one, sizeof one, "1 PLAYER   < %s >", kLevels[level]);
        const char* items[4] = {one, "2 PLAYERS", "WATCH CPU VS CPU", "QUIT"};
        for (int i = 0; i < kItems; ++i) {
            float y = 318 + i * 54.0f;
            bool on = i == menu;
            if (on) hud.bar(c - 230, y + 2, 450, 46, 14, {0.85f, 0.10f, 0.12f, 0.92f}, {1.0f, 0.48f, 0.12f, 0.92f});
            hud.text(c - 4, y + (on ? 0 : 5), on ? 38 : 31, items[i], on ? kWhite : Rgba{0.85f, 0.82f, 0.86f, 0.9f}, 0.5f, 2.5f);
        }
        hud.bar(-60, 594, W + 120, 92, 40, {0.04f, 0.02f, 0.07f, 0.66f});
        controls(604, pads > 0);
    }

    void drawPause() {
        const float W = hud.width(), c = W * 0.5f;
        hud.text(c, 120, 84, "PAUSED", kWhite, 0.5f, 4);
        const char* rows[][2] = {
            {"BLOCK", "HOLD AWAY FROM YOUR OPPONENT  (+ DOWN AGAINST LOW ATTACKS)"},
            {"DASH", "TAP FORWARD OR BACK TWICE"},
            {"ENERGY BLAST", "DOWN, FORWARD + PUNCH    OR    SPECIAL"},
            {"RISING UPPERCUT", "FORWARD, DOWN, FORWARD + PUNCH    OR    FORWARD + SPECIAL"},
            {"SPIN KICK", "DOWN, BACK + KICK    OR    BACK + SPECIAL"},
            {"COMBOS", "CANCEL A PUNCH OR KICK THAT CONNECTS INTO ANY SPECIAL"}};
        float y = 236;
        for (auto& r : rows) {
            hud.text(c - 190, y, 25, r[0], kGold, 1, 2);
            hud.text(c - 160, y + 2, 22, r[1], kWhite, 0, 2);
            y += 38;
        }
        controls(496, false);
        hud.text(c, 600, 26, "ESC  RESUME        Q  TITLE        M  SOUND        F11  FULL SCREEN", kWhite, 0.5f, 2);
    }
};

// Plays CPU matches without graphics and prints how they went.
int simulateMatches(int n, int level) {
    int wins[3] = {}, rounds = 0, timeUps = 0;
    long ticks = 0;
    Match m;   // one generator, so every match differs
    for (int g = 0; g < n; ++g) {
        m.cpu[0] = m.cpu[1] = true;
        m.cpuLevel = level;
        m.newMatch();
        for (int t = 0; m.phase != Phase::MatchEnd; ++t) {
            m.advance(0, 0);
            if (m.phase == Phase::Fight) ++ticks;
            for (auto& e : m.events) { if (e.type == Ev::TimeUp) ++timeUps; if (e.type == Ev::Win) ++rounds; }
            for (int i = 0; i < 2; ++i) {
                Skeleton s = m.f[i].skeleton();
                for (auto& b : s.b)
                    if (!(std::fabs(b.t.x) < 20 && std::fabs(b.t.y) < 20 && dot(b.R.c0, b.R.c0) > 0.9f)) {
                        std::printf("broken pose: match %d tick %d fighter %d state %d move %d\n", g, t, i, (int)m.f[i].st, m.f[i].move);
                        return 1;
                    }
            }
            if (t > 200000) { std::printf("match %d never ended (phase %d)\n", g, (int)m.phase); return 1; }
        }
        ++wins[m.winner];
    }
    std::printf("%d matches: KAGURA %d, VOLTA %d, draw %d; %d rounds, %d by time, %.1f s per round\n", n, wins[0], wins[1], wins[2],
                rounds, timeUps, ticks / 60.0 / rounds);
    return 0;
}
}  // namespace

int main(int argc, char** argv) {
    // Development options; see README.
    // The browser calls the loop after main() has returned, so its state is static.
    static const char* shot = nullptr;
    static int frames = 1, every = 0, mode = -1, winW = 1280, winH = 720, testMove = -1, testState = -1, gapCm = 0;
    static bool fixedCam = false, mirror = false, bench = false;
    static float cv[6] = {};
    static std::vector<std::pair<int, SDL_Scancode>> taps;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&] { return i + 1 < argc ? argv[++i] : "0"; };
        if (a == "--simtest") { int n = std::atoi(next()); return simulateMatches(n, i + 1 < argc ? std::atoi(argv[i + 1]) : 1); }
        else if (a == "--shot") shot = next();
        else if (a == "--frames") frames = std::atoi(next());
        else if (a == "--every") every = std::atoi(next());
        else if (a == "--players") mode = std::atoi(next());
        else if (a == "--move") testMove = std::atoi(next());
        else if (a == "--state") testState = std::atoi(next());
        else if (a == "--gap") gapCm = std::atoi(next());
        else if (a == "--mirror") mirror = true;
        else if (a == "--press") {   // e.g. 30:Return,200:D+F  - taps keys at given frames
            std::string s = next();
            for (size_t p = 0; p < s.size();) {
                size_t e = std::min(s.find(',', p), s.size()), c = s.find(':', p);
                if (c == std::string::npos || c > e) break;
                int at = std::atoi(s.c_str() + p);
                for (size_t k = c + 1; k < e;) {
                    size_t q = std::min(s.find('+', k), e);
                    taps.push_back({at, SDL_GetScancodeFromName(s.substr(k, q - k).c_str())});
                    k = q + 1;
                }
                p = e + 1;
            }
        }
        else if (a == "--bench") { bench = true; if (!shot) shot = ""; if (frames == 1) frames = 300; }   // report the real frame rate
        else if (a == "--size") { std::sscanf(next(), "%dx%d", &winW, &winH); }
        else if (a == "--cam") { fixedCam = std::sscanf(next(), "%f,%f,%f,%f,%f,%f", cv, cv + 1, cv + 2, cv + 3, cv + 4, cv + 5) == 6; }
        else { std::fprintf(stderr, "Unknown option %s\n", argv[i]); return 1; }
    }

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD)) {
        std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 0);
#ifdef __EMSCRIPTEN__
    const SDL_WindowFlags fill = SDL_WINDOW_FILL_DOCUMENT;
#else
    const SDL_WindowFlags fill = 0;
#endif
    static SDL_Window* window = SDL_CreateWindow("Robot Rumble", winW, winH, fill | SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    SDL_GLContext gl = window ? SDL_GL_CreateContext(window) : nullptr;
    if (!gl) {
        std::fprintf(stderr, "Could not create an OpenGL 4.1 window: %s\n", SDL_GetError());
        return 1;
    }
    SDL_GL_SetSwapInterval(shot ? 0 : 1);

    Uint64 t0 = SDL_GetTicksNS();
    static Gfx gfx;
    static Game game;
#ifdef __EMSCRIPTEN__
    // Rendering to floating-point images is an extension in WebGL 2.
    const EMSCRIPTEN_WEBGL_CONTEXT_HANDLE ctx = emscripten_webgl_get_current_context();
    if (!emscripten_webgl_enable_extension(ctx, "EXT_color_buffer_float") &&
        !emscripten_webgl_enable_extension(ctx, "EXT_color_buffer_half_float")) {
        std::fprintf(stderr, "This browser cannot render to floating-point images\n");
        return 1;
    }
    gfx.maxHeight = 1000;
#endif
    gfx.hairWidth /= std::sqrt(kHairShare);
    if (!gfx.init() || !game.hud.init()) {
        std::fprintf(stderr, "Renderer setup failed\n");
        return 1;
    }
    gfx.setStage(buildStage());
    for (int i = 0; i < 2; ++i) gfx.setRobot(i, robotDesign(i), buildRobot(robotDesign(i)));
    game.setup(!shot);
    if (testMove >= 0 || testState >= 0) mode = 2;
    if (mode >= 0) game.startMatch(mode);
    if (testMove >= 0 || testState >= 0) {   // skip the intro and hold both fighters still
        Match& m = game.match;
        m.cpu[0] = m.cpu[1] = false;
        m.phase = Phase::Fight;
        m.phaseT = 100;
        for (int i = 0; i < 2; ++i) if (gapCm) m.f[i].x = m.f[i].prevX = (i ? 0.005f : -0.005f) * gapCm;
        const int who = mirror ? 1 : 0;
        if (testMove == mJP || testMove == mJK) { m.f[who].y = m.f[who].prevY = 0.75f; m.f[who].vx = who ? -1.5f : 1.5f; }
        m.enter(who, testMove >= 0 ? St::Attack : (St)testState, testMove);
        if (testState == (int)St::HitStun || testState == (int)St::BlockStun) m.f[who].stun = 30;
        if (testState == (int)St::Launch) { m.f[who].vy = 4; m.f[who].vx = -2; m.f[who].y = 0.01f; }
        game.fx.shake = 0;
    }
    if (shot) std::printf("ready in %.0f ms\n", (SDL_GetTicksNS() - t0) * 1e-6);

    static SDL_Gamepad* pads[2] = {};
    static unsigned padLast = 0;
    static Scene scene;
    static double acc = 0, gpuMs = 0;
    static float late = 0;
    static Uint64 last;
    last = SDL_GetTicksNS();
    static int frame = 0;
    static Uint64 start;
    start = last;
    auto step = [] {
        for (SDL_Event e; SDL_PollEvent(&e);) {
            if (e.type == SDL_EVENT_QUIT) game.quit = true;
            if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && !shot) {
                if (e.key.scancode == SDL_SCANCODE_F11) SDL_SetWindowFullscreen(window, !(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN));
                else if (e.key.key == SDLK_M) game.audio.setMuted(!game.audio.isMuted());
                else game.menuKey(e.key.scancode);
            }
            if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST && !shot && game.mode == Game::Mode::Playing && game.match.phase == Phase::Fight)
                game.menuKey(SDL_SCANCODE_ESCAPE);
            if (e.type == SDL_EVENT_GAMEPAD_ADDED)
                for (auto& p : pads) if (!p) { p = SDL_OpenGamepad(e.gdevice.which); break; }
            if (e.type == SDL_EVENT_GAMEPAD_REMOVED)
                for (auto& p : pads) if (p && SDL_GetGamepadID(p) == e.gdevice.which) { SDL_CloseGamepad(p); p = nullptr; }
            if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && e.gbutton.button == SDL_GAMEPAD_BUTTON_START)
                game.menuKey(game.mode == Game::Mode::Playing && game.match.phase != Phase::MatchEnd ? SDL_SCANCODE_ESCAPE : SDL_SCANCODE_RETURN);
        }

        Uint64 now = SDL_GetTicksNS();
        acc = shot ? 1.0 / 60 : std::min(acc + (now - last) * 1e-9, 3.0 / 60);
        last = now;
        int ticked = 0;
        while (acc >= 1.0 / 60 - 1e-4) {
            acc -= 1.0 / 60;
            const bool* ks = SDL_GetKeyboardState(nullptr);
            bool fake[SDL_SCANCODE_COUNT] = {};
            if (shot) {   // scripted keys only
                for (auto& t : taps) {
                    if (frame == t.first) game.menuKey(t.second);
                    if (frame >= t.first && frame < t.first + 4) fake[t.second] = true;
                }
                ks = fake;
            }
            unsigned a = 0, b = 0;
            for (auto& k : kKeysA) if (ks[k.key]) a |= k.btn;
            for (auto& k : kKeysB) if (ks[k.key]) b |= k.btn;
            unsigned pa = padButtons(pads[0]), pb = padButtons(pads[1]);
            if (game.mode != Game::Mode::Playing || game.match.phase == Phase::MatchEnd) {   // gamepads drive the menus too
                unsigned press = (pa | pb) & ~padLast;
                const Binding nav[] = {{SDL_SCANCODE_UP, kUp}, {SDL_SCANCODE_DOWN, kDown}, {SDL_SCANCODE_LEFT, kLeft}, {SDL_SCANCODE_RIGHT, kRight}, {SDL_SCANCODE_RETURN, kLK}};
                for (auto& n : nav) if (press & n.btn) { game.menuKey(n.key); break; }
            }
            padLast = pa | pb;
            if (game.match.cpu[1]) { a |= b; b = 0; }   // solo: either set of keys works
            if (shot) pa = pb = 0;
            game.tick(a | pa, b | pb);
            ++ticked;
        }
        if (!ticked) { if (!kWeb) SDL_DelayNS(500000); return; }

        // Falling behind (often more than one tick per picture): lower the resolution a step.
        late += ((ticked > 1 ? 1.0f : 0.0f) - late) * 0.02f;
        if (!shot && late > 0.35f && gfx.maxHeight > 620) { gfx.maxHeight = gfx.maxHeight * 4 / 5; late = 0; }

        int pxW, pxH;
        SDL_GetWindowSizeInPixels(window, &pxW, &pxH);
        if (fixedCam) { game.cam.eye = {cv[0], cv[1], cv[2]}; game.cam.target = {cv[3], cv[4], cv[5]}; }
        game.updateHair();
        game.build(scene);
        Uint64 g0 = SDL_GetTicksNS();
        gfx.draw(scene, pxW, pxH);
        if (!fixedCam) game.drawHud(pxW, pxH, (pads[0] != nullptr) + (pads[1] != nullptr));
        if (shot) {
            if (!bench) glFinish();
            gpuMs += ((SDL_GetTicksNS() - g0) * 1e-6 - gpuMs) * 0.1;
            ++frame;
            if (every && frame % every == 0) {
                char name[1024];
                std::snprintf(name, sizeof name, "%s_%04d.bmp", shot, frame);
                saveBMP(name, pxW, pxH);
            }
            if (frame >= frames) {
                if (!every) saveBMP(shot, pxW, pxH);
                if (bench) { glFinish(); std::printf("%.1f fps, ", frames / ((SDL_GetTicksNS() - start) * 1e-9)); }
                std::printf("%dx%d, hair %.1f ms, draw %.1f ms per frame\n", pxW, pxH, game.simMs, gpuMs);
                game.quit = true;
            }
        }
        SDL_GL_SwapWindow(window);
#ifdef __EMSCRIPTEN__
        if (game.quit) emscripten_cancel_main_loop();
#endif
    };
#ifdef __EMSCRIPTEN__
    emscripten_set_main_loop(step, 0, false);
    return 0;
#else
    while (!game.quit) step();

    game.audio.quit();
    SDL_GL_DestroyContext(gl);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
#endif
}
