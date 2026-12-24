#include "effects.h"

#include <algorithm>

Effects::Effects() {
    for (int i = 0; i < 130; ++i)
        petals.push_back({{rnd(-6, 6), rnd(0, 4.5f), rnd(-4, 2.6f)}, ball3(), rnd(0, 6.28f), rnd(0.014f, 0.026f)});
}

void Effects::hit(Vec3 at, Vec3 c, float pw) {
    const Vec3 hot{1.0f, 0.80f, 0.45f};
    ps.push_back({at, {}, {1, 0.93f, 0.8f}, {}, 0.18f + 0.16f * pw, 0.18f + 0.16f * pw, 0.02f, 6, 6, 0, 0, 1.6f, 0, 0});
    ps.push_back({at, {}, c * 0.6f + hot * 0.4f, {}, 0.10f, 0.10f, 0.024f + 0.018f * pw, 10, 10, 0, 0, 0.8f, 0, 3});
    for (int i = 0; i < 5; ++i) {   // long star rays
        float a = i * 1.2566f + rnd(-0.4f, 0.4f);
        Vec3 d{std::cos(a), std::sin(a), 0.2f};
        ps.push_back({at + d * 0.10f, d * 0.02f, {1, 0.9f, 0.7f}, d, 0.011f, 0.14f + 0.20f * pw, 0.003f, 7, 7, 0, 0.1f, 1.8f, 0, 1});
    }
    for (int i = 0; i < (int)(16 + 34 * pw); ++i) {
        Vec3 d = ball3();
        d.z = std::fabs(d.z) * 0.7f;
        float v = rnd(0.02f, 0.115f) * (0.7f + 0.5f * pw), l = rnd(12, 34);
        ps.push_back({at, d * v, rnd() < 0.5f ? hot : c, {}, 0.0065f, 0.045f, 0, l, l, 0.0022f, 0.045f, 3.0f, 0, 1});
    }
    flashes.push_back({at + Vec3(0, 0, 0.5f), (hot * 0.6f + c * 0.4f) * (1.6f * pw + 0.6f), 9, 9});
    shake = std::max(shake, 0.25f + 0.75f * pw);
}

void Effects::block(Vec3 at) {
    const Vec3 c{0.45f, 0.75f, 1.0f};
    ps.push_back({at, {}, c, {}, 0.15f, 0.15f, 0.035f, 10, 10, 0, 0, 1.6f, 0, 3});
    ps.push_back({at, {}, c, {}, 0.28f, 0.28f, 0, 6, 6, 0, 0, 1.2f, 0, 0});
    for (int i = 0; i < 14; ++i) {
        float l = rnd(8, 18);
        ps.push_back({at, ball3() * rnd(0.02f, 0.07f), c, {}, 0.005f, 0.03f, 0, l, l, 0.001f, 0.06f, 2.2f, 0, 1});
    }
    flashes.push_back({at + Vec3(0, 0, 0.4f), c * 1.6f, 7, 7});
    shake = std::max(shake, 0.18f);
}

void Effects::burst(Vec3 at, Vec3 c, float pw) {
    ps.push_back({at, {}, c, {}, 0.45f * pw, 0.45f * pw, 0.02f, 12, 12, 0, 0, 1.8f, 0, 0});
    ps.push_back({at, {}, c, {1, 0, 0.45f}, 0.15f, 0.15f, 0.05f * pw, 16, 16, 0, 0, 1.6f, 0, 3});
    for (int i = 0; i < (int)(26 * pw); ++i) {
        float l = rnd(10, 26);
        ps.push_back({at, ball3() * rnd(0.02f, 0.08f), c, {}, 0.006f, 0.035f, 0, l, l, 0, 0.06f, 2.6f, 0, 1});
    }
    flashes.push_back({at + Vec3(0, 0, 0.3f), c * 5, 12, 12});
    shake = std::max(shake, 0.3f * pw);
}

void Effects::dust(Vec3 at, float pw) {
    for (int i = 0; i < (int)(10 * pw); ++i) {
        float a = rnd(0, 6.28f), l = rnd(16, 34);
        ps.push_back({at + Vec3(0, 0.05f, 0), {std::cos(a) * rnd(0.01f, 0.03f), rnd(0.001f, 0.007f), std::sin(a) * 0.012f},
                      {0.24f, 0.17f, 0.18f}, {}, 0.08f, 0.06f, 0.008f, l, l, 0, 0.07f, 0.20f, rnd(0, 50), 5});
    }
}

void Effects::trail(Vec3 a, Vec3 b, Vec3 c, float w) {
    if (length(b - a) < 0.045f) return;
    Vec3 d = b - a;
    ps.push_back({(a + b) * 0.5f, {}, c, normalize(d), w, length(d) * 0.75f, 0, 8, 8, 0, 0, 0.75f, 0, 1});
}

void Effects::ball(const Projectile& p, float x, Vec3 c, float ts) {
    Vec3 at{x, p.y, 0};
    float s = std::min(1.0f, 0.4f + p.age / 10.0f);
    once.push_back({at, {}, 0.30f * s, 0.30f * s, c, 1.3f, 4, 0});
    once.push_back({at, {}, 0.85f * s, 0.85f * s, c, 0.55f, 0, 0});
    glow.push_back({at + Vec3(0, 0, 0.25f), c * 3.4f});
    if (rnd() < ts)
        for (int i = 0; i < 4; ++i) {
            float l = rnd(10, 24);
            Vec3 v{p.vx * rnd(0.000f, 0.008f), rnd(-0.012f, 0.012f), rnd(-0.012f, 0.012f)};
            Vec3 q = at + mulc(ball3(), {0.05f, 0.13f, 0.13f});
            ps.push_back({q, v, c, {p.vx, 0, 0}, 0.009f, 0.09f, 0, l, l, 0, 0.02f, 1.6f, 0, i ? 1 : 0});
        }
}

void Effects::charge(Vec3 at, Vec3 c, float k) {
    if (k <= 0.02f) return;
    once.push_back({at, {}, 0.05f + 0.20f * k, 0.05f + 0.20f * k, c, k, 4, 0});
    once.push_back({at, {}, 0.5f * k, 0.5f * k, c, 0.6f * k, 0, 0});
    glow.push_back({at + Vec3(0, 0, 0.2f), c * (2.5f * k)});
    Vec3 d = ball3();
    ps.push_back({at + d * 0.42f, d * -0.040f, c, {}, 0.005f, 0.035f, 0, 9, 9, 0, 0, 1.8f, 0, 1});
}

void Effects::update(float ts) {
    time += ts / 60;
    shake *= std::pow(0.86f, ts);
    white *= std::pow(0.80f, ts);
    for (P& p : ps) {
        p.life -= ts;
        p.vel = p.vel * std::max(0.0f, 1 - p.drag * ts);
        p.vel.y -= p.grav * ts;
        p.pos += p.vel * ts;
        p.w += p.grow * ts;
        p.h += p.grow * ts;
        if (p.kind == 1 && p.grav > 0 && p.pos.y < 0.01f) { p.pos.y = 0.01f; p.vel.y = std::fabs(p.vel.y) * 0.4f; }
    }
    ps.erase(std::remove_if(ps.begin(), ps.end(), [](const P& p) { return p.life <= 0; }), ps.end());
    for (Flash& f : flashes) f.life -= ts;
    flashes.erase(std::remove_if(flashes.begin(), flashes.end(), [](const Flash& f) { return f.life <= 0; }), flashes.end());
    for (Petal& p : petals) {
        p.ph += 0.05f * ts;
        if (p.pos.y > 0.012f) p.pos += Vec3(0.0065f + 0.006f * std::sin(p.ph), -0.0075f + 0.004f * std::sin(p.ph * 1.7f), 0.005f * std::cos(p.ph)) * ts;
        else if (rnd() < 0.004f * ts) p.pos = {rnd(-7, 5), rnd(3, 4.6f), rnd(-4, 2.6f)};
        if (p.pos.x > 6.5f) p.pos.x = -6.5f;
    }
    once.clear();
    glow.clear();
}

void Effects::addTo(Scene& s) const {
    for (const Petal& p : petals) {
        bool down = p.pos.y <= 0.012f;
        Vec3 n = down ? Vec3(0.05f, 1, 0.05f) : normalize(p.spin + Vec3(std::sin(p.ph * 1.3f), std::cos(p.ph), std::sin(p.ph * 0.8f)) * 1.2f);
        s.sprites.push_back({p.pos, n, p.size, p.size, {0.75f, 0.30f, 0.38f}, 1, 2, 0});
    }
    for (const P& p : ps) {
        float k = p.life / p.max;
        Vec3 ax = p.kind == 1 && length(p.axis) < 0.1f ? p.vel : p.axis;
        s.sprites.push_back({p.pos, ax, p.w, p.h, p.color, p.alpha * k, p.kind, p.seed});
    }
    s.sprites.insert(s.sprites.end(), once.begin(), once.end());
    s.lights = glow;
    for (const Flash& f : flashes) s.lights.push_back({f.pos, f.color * (f.life / f.max)});
    // Lanterns fill whatever slots are left.
    s.lights.push_back({{-3.6f, 1.2f, -2.4f}, Vec3(1.0f, 0.42f, 0.12f) * 1.8f});
    s.lights.push_back({{3.6f, 1.2f, -2.4f}, Vec3(1.0f, 0.42f, 0.12f) * 1.8f});
    s.white = white;
}
