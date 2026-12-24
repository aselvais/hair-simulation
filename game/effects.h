// Particles, screen shake and the lights that go with hits and projectiles.
#pragma once
#include <vector>
#include "fight.h"
#include "gfx.h"

class Effects {
public:
    float shake = 0, white = 0;

    Effects();
    void hit(Vec3 at, Vec3 color, float power);
    void block(Vec3 at);
    void burst(Vec3 at, Vec3 color, float power);     // projectile release or clash
    void dust(Vec3 at, float power);
    void trail(Vec3 a, Vec3 b, Vec3 color, float w);  // streak left by a fast limb
    void ball(const Projectile& p, float x, Vec3 color, float ts);
    void charge(Vec3 at, Vec3 color, float k);
    void update(float ts);                            // ts: 1 = one tick at normal speed
    void addTo(Scene& s) const;

private:
    struct P { Vec3 pos, vel, color, axis; float w, h, grow, life, max, grav, drag, alpha, seed; int kind; };
    struct Flash { Vec3 pos, color; float life, max; };
    struct Petal { Vec3 pos, spin; float ph, size; };
    std::vector<P> ps;
    std::vector<Flash> flashes;
    std::vector<Petal> petals;
    std::vector<Sprite> once;   // drawn for one frame
    std::vector<Light> glow;    // lights for one frame
    float time = 0;
    unsigned rng = 77;
    float rnd() { rng = rng * 1664525u + 1013904223u; return (rng >> 8) / 16777216.0f; }
    float rnd(float a, float b) { return a + (b - a) * rnd(); }
    Vec3 ball3() { return normalize(Vec3(rnd(-1, 1), rnd(-1, 1), rnd(-1, 1))); }
};
