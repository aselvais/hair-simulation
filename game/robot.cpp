#include "robot.h"

#include "../src/head.h"

namespace {
using V = Vec3;
float mx(float a, float b) { return a > b ? a : b; }
float mn(float a, float b) { return a < b ? a : b; }
float smin(float a, float b, float k) {
    float h = mx(k - std::fabs(a - b), 0) / k;
    return mn(a, b) - h * h * k * 0.25f;
}
float smax(float a, float b, float k) { return -smin(-a, -b, k); }
float sph(V p, V c, float r) { return length(p - c) - r; }
float ell(V p, V c, V r) {
    V q = p - c;
    float k0 = length({q.x / r.x, q.y / r.y, q.z / r.z});
    float k1 = length({q.x / (r.x * r.x), q.y / (r.y * r.y), q.z / (r.z * r.z)});
    return k1 < 1e-6f ? -mn(r.x, mn(r.y, r.z)) : k0 * (k0 - 1) / k1;
}
// Capsule whose radius goes from ra to rb.
float cone(V p, V a, V b, float ra, float rb) {
    V ab = b - a;
    float t = clampf(dot(p - a, ab) / dot(ab, ab), 0, 1);
    return length(p - a - ab * t) - lerpf(ra, rb, t);
}
float box(V p, V c, V h, float r) {
    V q{std::fabs(p.x - c.x) - h.x + r, std::fabs(p.y - c.y) - h.y + r, std::fabs(p.z - c.z) - h.z + r};
    return length({mx(q.x, 0), mx(q.y, 0), mx(q.z, 0)}) + mn(mx(q.x, mx(q.y, q.z)), 0) - r;
}
// Flat-ended cylinder along axis (unit) centred at c.
float disc(V p, V c, V ax, float r, float h, float rnd = 0.003f) {
    V q = p - c;
    float y = dot(q, ax), x = length(q - ax * y);
    float dx = x - r + rnd, dy = std::fabs(y) - h + rnd;
    return mn(mx(dx, dy), 0) + length({mx(dx, 0), mx(dy, 0), 0}) - rnd;
}
float ring(V p, V c, V ax, float R, float r) {
    V q = p - c;
    float y = dot(q, ax), x = length(q - ax * y) - R;
    return std::sqrt(x * x + y * y) - r;
}
// Presses a soft panel line of half-width w and depth dep where |s| is small.
float groove(float d, float s, float w, float dep) {
    float u = s / (w * 1.3f);
    return d + dep * 0.85f * std::exp(-u * u);
}
V absx(V p) { return {std::fabs(p.x), p.y, p.z}; }
const V Y{0, 1, 0};
}  // namespace

const RobotDesign& robotDesign(int which) {
    static RobotDesign d[2];
    static bool ready = false;
    if (!ready) {
        ready = true;
        RobotDesign& a = d[0];
        a.name = "KAGURA";
        a.shell = {{0.80f, 0.77f, 0.72f}, 0.05f, 0.24f, 0};
        a.trim = {{0.62f, 0.022f, 0.030f}, 0.35f, 0.26f, 0};
        a.frame = {{0.050f, 0.050f, 0.058f}, 0.85f, 0.42f, 0};
        a.face = {{0.86f, 0.74f, 0.67f}, 0.0f, 0.34f, 0};
        a.light = {{1.0f, 0.42f, 0.10f}, 0, 0.4f, 5.0f};
        a.energy = {1.0f, 0.40f, 0.10f};
        a.hairColor = {0.20f, 0.012f, 0.016f};
        a.hairShine = 0.7f;
        a.angular = false;
        a.hair.type = Wavy; a.hair.lengthCm = 50; a.hair.lengthVar = 0.35f; a.hair.sweep = 2.0f; a.hair.substeps = 3;
        a.hair.curlRadiusMm = 11; a.hair.curlPitchMm = 150; a.hair.frizz = 0.05f; a.hair.comb = 0.95f;
        a.hair.strands = 4000; a.hair.points = 16;
        a.hair.stiffness = 0.5f; a.hair.hold = 0.42f; a.hair.airDrag = 1.6f; a.hair.volume = 0.35f; a.hair.cohesion = 0.3f;

        RobotDesign& b = d[1];
        b.name = "VOLTA";
        b.shell = {{0.028f, 0.050f, 0.135f}, 0.55f, 0.24f, 0};
        b.trim = {{0.70f, 0.72f, 0.76f}, 0.9f, 0.22f, 0};
        b.frame = {{0.045f, 0.047f, 0.055f}, 0.85f, 0.42f, 0};
        b.face = {{0.60f, 0.66f, 0.76f}, 0.12f, 0.32f, 0};
        b.light = {{0.10f, 0.78f, 1.0f}, 0, 0.4f, 5.0f};
        b.energy = {0.12f, 0.70f, 1.0f};
        b.hairColor = {0.36f, 0.50f, 0.66f};
        b.hairShine = 0.55f;
        b.angular = true;
        b.hair = a.hair;
        b.hair.ponytail = true;
        b.hair.lengthCm = 62; b.hair.lengthVar = 0.35f; b.hair.curlRadiusMm = 5; b.hair.curlPitchMm = 160; b.hair.frizz = 0.15f;
        b.hair.points = 20; b.hair.hold = 0.34f; b.hair.stiffness = 0.62f; b.hair.airDrag = 2.2f; b.hair.volume = 0.25f; b.hair.strands = 2800;
    }
    return d[which & 1];
}

RobotMeshes buildRobot(const RobotDesign& D) {
    RobotMeshes R;
    const bool A = D.angular;
    const float c = 0.004f;
    auto add = [&](Bone b, const Material& m, V lo, V hi, std::function<float(V)> f, float cell = 0.0032f) {
        R.bone[b].addSdf(f, lo, hi, cell, m);
    };

    // --- Pelvis -------------------------------------------------------------
    auto pelvis = [](V p) {
        V q = absx(p);
        float d = ell(p, {0, 0.01f, 0}, {0.135f, 0.095f, 0.095f});
        d = smin(d, ell(q, {0.066f, -0.035f, -0.030f}, {0.076f, 0.082f, 0.080f}), 0.05f);
        d = smin(d, cone(p, {0, 0.05f, 0}, {0, 0.10f, 0}, 0.088f, 0.078f), 0.05f);
        return d;
    };
    add(Pelvis, D.frame, {-0.17f, -0.14f, -0.14f}, {0.17f, 0.17f, 0.13f}, pelvis);
    add(Pelvis, D.shell, {-0.18f, -0.14f, -0.15f}, {0.18f, 0.12f, 0.14f}, [=](V p) {
        V q = absx(p);
        float d = pelvis(p) - 0.010f;
        d = smax(d, p.y - 0.045f, 0.006f);                                  // under the belt
        d = smax(d, -(p.y + 0.105f - q.x * 1.05f), 0.006f);                 // high-cut leg line
        return groove(d, q.x - 0.045f - p.y * 0.2f, 0.0026f, 0.004f);
    });
    add(Pelvis, D.trim, {-0.19f, 0.0f, -0.16f}, {0.19f, 0.12f, 0.16f}, [=](V p) {
        float d = smax(pelvis(p) - 0.017f, std::fabs(p.y - 0.056f) - 0.014f, 0.006f);
        V q = absx(p);
        return smin(d, box(q, {0.128f, 0.045f, 0.0f}, {0.022f, 0.030f, 0.045f}, 0.008f), 0.008f);
    });
    add(Pelvis, D.light, {-0.05f, 0.02f, 0.05f}, {0.05f, 0.10f, 0.14f},
        [=](V p) { return disc(p, {0, 0.056f, 0.098f}, {0, 0, 1}, A ? 0.013f : 0.017f, 0.012f); }, 0.002f);

    // --- Abdomen: ribbed flexible waist ----------------------------------------
    add(Abdomen, D.frame, {-0.13f, -0.06f, -0.12f}, {0.13f, 0.19f, 0.12f}, [](V p) {
        float d = ell(V(p.x, 0, p.z), {}, {0.093f, 1, 0.074f}) + 0.0035f * std::sin(p.y * 330) - 0.02f * p.y;
        return smax(d, std::fabs(p.y - 0.06f) - 0.11f, 0.02f) * 0.8f;
    }, 0.0035f);
    add(Abdomen, D.shell, {-0.07f, -0.02f, 0.03f}, {0.07f, 0.15f, 0.12f}, [=](V p) {
        V q = absx(p);
        float d = ell(V(p.x, 0, p.z), {}, {0.099f, 1, 0.081f});
        d = smax(d, -(ell(V(p.x, 0, p.z), {}, {0.090f, 1, 0.072f})), 0.002f);
        d = smax(d, q.x - 0.050f + 0.10f * std::fabs(p.y - 0.06f), 0.005f);
        d = smax(d, std::fabs(p.y - 0.062f) - 0.058f, 0.005f);
        d = smax(d, -p.z + 0.03f, 0.004f);
        d = groove(d, q.x, 0.0026f, 0.004f);
        return groove(d, std::fabs(p.y - 0.062f) - 0.019f, 0.0026f, 0.004f);
    }, 0.0025f);

    // --- Chest --------------------------------------------------------------
    auto chest = [](V p) {
        V q = absx(p);
        float d = ell(p, {0, 0.075f, -0.004f}, {0.118f, 0.125f, 0.086f});
        d = smin(d, ell(p, {0, 0.155f, -0.012f}, {0.138f, 0.068f, 0.076f}), 0.05f);
        d = smin(d, ell(q, {0.056f, 0.092f, 0.050f}, {0.060f, 0.056f, 0.050f}), 0.028f);
        d = smin(d, cone(p, {0, 0.18f, -0.012f}, {0, 0.235f, -0.012f}, 0.068f, 0.045f), 0.05f);
        return d;
    };
    add(Chest, D.frame, {-0.17f, -0.07f, -0.12f}, {0.17f, 0.27f, 0.13f}, chest);
    add(Chest, D.shell, {-0.18f, -0.06f, -0.13f}, {0.18f, 0.26f, 0.14f}, [=](V p) {
        V q = absx(p);
        float d = chest(p) - 0.009f;
        d = smax(d, -(p.y - 0.020f + (p.z > 0 ? 0.10f * q.x : 0)), 0.006f);
        d = smax(d, p.y - 0.225f + 0.25f * q.x, 0.006f);                    // collar line
        d = smax(d, -(length(q - V(0.165f, 0.175f, -0.008f)) - 0.060f), 0.006f);   // arm hole
        d = groove(d, q.x - 0.014f - 0.35f * mx(p.y - 0.13f, 0), 0.0026f, 0.004f);
        if (A) d = groove(d, p.y - 0.150f - 0.5f * q.x, 0.0026f, 0.004f);
        else d = groove(d, p.y - 0.040f, 0.0026f, 0.004f);
        return d;
    }, 0.0035f);
    add(Chest, D.trim, {-0.17f, 0.0f, -0.17f}, {0.17f, 0.26f, 0.15f}, [=](V p) {
        V q = absx(p);
        // Collar, and either a rounded or an angular frame around the core.
        float d = smax(chest(p) - 0.015f, std::fabs(p.y - 0.225f + 0.25f * q.x) - 0.007f, 0.004f);
        d = mn(d, ring(p, {0, 0.146f, 0.090f}, normalize(V(0, 0.35f, 1)), A ? 0.022f : 0.026f, 0.0065f));
        // Back unit.
        float bk = box(q, {0.055f, 0.135f, -0.098f}, {0.026f, 0.062f, 0.028f}, A ? 0.006f : 0.018f);
        bk = groove(bk, p.y - 0.135f, 0.003f, 0.006f);
        return mn(d, bk);
    }, 0.0035f);
    add(Chest, D.light, {-0.09f, 0.03f, -0.15f}, {0.09f, 0.20f, 0.13f}, [=](V p) {
        V q = absx(p);
        float d = ell(p, {0, 0.146f, 0.088f}, {0.021f, 0.021f, 0.015f});
        return mn(d, disc(q, {0.055f, 0.066f, -0.103f}, Y, 0.014f, 0.012f));
    }, 0.0025f);

    // --- Neck ---------------------------------------------------------------
    add(Neck, D.frame, {-0.06f, -0.04f, -0.06f}, {0.06f, 0.12f, 0.06f}, [](V p) {
        float r = std::sqrt(p.x * p.x + p.z * p.z) - 0.036f + 0.0022f * std::sin(p.y * 420);
        return smax(r, std::fabs(p.y - 0.035f) - 0.06f, 0.004f) * 0.75f;
    }, 0.003f);

    // --- Head ---------------------------------------------------------------
    // The skull matches the ellipsoid the hair grows from and collides with (src/head.h).
    auto skull = [](V p) { return ell(p, head::cranC, head::cranR * 0.992f); };
    auto faceBase = [=](V p) {
        V q = absx(p);
        float d = skull(p);
        d = smin(d, ell(p, {0, -0.045f, 0.030f}, {0.066f, 0.075f, 0.068f}), 0.030f);
        d = smin(d, ell(p, {0, -0.106f, 0.060f}, {0.025f, 0.020f, 0.024f}), 0.045f);             // chin
        d = smin(d, ell(q, {0.043f, -0.036f, 0.066f}, {0.020f, 0.017f, 0.018f}), 0.030f);        // cheeks
        d = smax(d, -ell(q, {0.035f, -0.008f, 0.112f}, {0.030f, 0.019f, 0.019f}), 0.014f);       // eye sockets
        d = smin(d, cone(q, {0.016f, 0.014f, 0.0955f}, {0.052f, 0.020f, 0.076f}, 0.0025f, 0.0015f), 0.014f);   // brows
        d = smin(d, cone(p, {0, -0.004f, 0.0965f}, {0, -0.031f, 0.1075f}, 0.0035f, 0.0058f), 0.014f);            // nose
        d = smin(d, ell(q, {0.0055f, -0.0375f, 0.103f}, {0.007f, 0.0045f, 0.007f}), 0.006f);
        return d;
    };
    add(Head, D.face, {-0.11f, -0.14f, -0.12f}, {0.11f, 0.13f, 0.14f}, [=](V p) {
        V q = absx(p);
        float d = faceBase(p);
        // Seams that show she is a machine: temple to jaw, and across the forehead.
        d = groove(d, q.x - 0.062f - 0.10f * p.y + 0.0f * p.z, 0.0010f, 0.003f);
        return d;
    }, 0.0022f);
    Material lip = A ? Material{{0.10f, 0.16f, 0.36f}, 0.2f, 0.22f, 0} : Material{{0.45f, 0.03f, 0.04f}, 0, 0.25f, 0};
    add(Head, lip, {-0.05f, -0.085f, 0.05f}, {0.05f, -0.045f, 0.13f}, [](V p) {   // lips
        V q = absx(p);
        float up = ell(q, {0.0065f, -0.0608f, 0.0945f}, {0.0130f, 0.0050f, 0.0095f});
        float lo = ell(p, {0, -0.0678f, 0.0935f}, {0.0155f, 0.0062f, 0.0100f});
        return mn(up, lo);
    }, 0.0014f);
    Material eyeDark{{0.01f, 0.01f, 0.015f}, 0.2f, 0.12f, 0};
    add(Head, eyeDark, {-0.07f, -0.04f, 0.05f}, {0.07f, 0.025f, 0.12f},
        [](V p) { return ell(absx(p), {0.0345f, -0.007f, 0.0800f}, {0.0245f, 0.0155f, 0.0165f}); }, 0.0018f);
    Material iris = D.light;
    iris.glow = 2.6f;
    add(Head, iris, {-0.06f, -0.03f, 0.06f}, {0.06f, 0.02f, 0.12f},
        [](V p) { return ell(absx(p), {0.0335f, -0.0065f, 0.0895f}, {0.0105f, 0.0122f, 0.0085f}); }, 0.0014f);
    // Scalp cap in the hair's colour, so no skull shows between strands.
    Material cap{D.hairColor * 0.35f, 0, 0.7f, 0};
    add(Head, cap, {-0.11f, -0.10f, -0.12f}, {0.11f, 0.13f, 0.12f}, [=](V p) {
        V d = normalize(V(p.x / head::cranR.x, p.y / head::cranR.y, p.z / head::cranR.z));
        float line = d.y - 0.235f - (d.z > 0 ? 0.62f : 0.75f) * d.z;
        return smax(ell(p, head::cranC, head::cranR * 1.006f), -line * 0.06f, 0.002f);
    }, 0.003f);
    // Ear units.
    const V X{1, 0, 0};
    add(Head, D.trim, {-0.13f, -0.08f, -0.09f}, {0.13f, 0.13f, 0.07f}, [=](V p) {
        V q = absx(p);
        float d = disc(q, {0.090f, -0.018f, 0.0f}, X, 0.027f, 0.012f, 0.005f);
        if (A) {
            // Fins sweeping up and back.
            V a{0.100f, -0.010f, -0.005f}, b{0.112f, 0.095f, -0.070f};
            float t = clampf(dot(q - a, b - a) / dot(b - a, b - a), 0, 1);
            V e = q - a - (b - a) * t;
            float w = lerpf(0.017f, 0.003f, t);
            d = mn(d, (length({e.x * w / 0.0045f, e.y, e.z}) - w) * 0.35f);
        }
        return d;
    }, 0.0025f);
    add(Head, D.light, {-0.13f, -0.05f, -0.04f}, {0.13f, 0.02f, 0.04f},
        [=](V p) { return ring(absx(p), {0.103f, -0.018f, 0.0f}, X, 0.0155f, 0.0028f); }, 0.0018f);
    if (A) {
        // The clasp that holds the ponytail.
        V t = D.hair.tie, ax = normalize(V(0, 0.68f, -0.73f));
        add(Head, D.trim, {-0.04f, 0.03f, -0.18f}, {0.04f, 0.14f, -0.07f}, [=](V p) { return ring(p, t, ax, 0.021f, 0.009f); }, 0.0025f);
    } else {
        // Hair ornament on her left: two crossed pins with glowing ends.
        add(Head, D.trim, {0.03f, 0.0f, -0.08f}, {0.16f, 0.16f, 0.06f}, [](V p) {
            return mn(cone(p, {0.078f, 0.050f, -0.020f}, {0.130f, 0.120f, -0.035f}, 0.0040f, 0.0050f),
                      cone(p, {0.080f, 0.050f, 0.004f}, {0.142f, 0.098f, 0.020f}, 0.0040f, 0.0050f));
        }, 0.0025f);
        add(Head, D.light, {0.09f, 0.07f, -0.06f}, {0.17f, 0.15f, 0.05f}, [](V p) {
            return mn(sph(p, {0.132f, 0.123f, -0.036f}, 0.010f), sph(p, {0.145f, 0.100f, 0.021f}, 0.010f));
        }, 0.0025f);
    }

    // --- Arm (left) -----------------------------------------------------------
    using namespace body;
    add(UpperArmL, D.frame, {-0.07f, -0.33f, -0.07f}, {0.07f, 0.07f, 0.07f}, [](V p) {
        float d = sph(p, {}, 0.048f);
        d = smin(d, cone(p, {0, -0.03f, 0}, {0, -kUpperArm, 0}, 0.034f, 0.028f), 0.02f);
        return smin(d, disc(p, {0, -kUpperArm, 0}, {1, 0, 0}, 0.034f, 0.033f, 0.006f), 0.008f);
    });
    add(UpperArmL, D.shell, {-0.08f, -0.25f, -0.10f}, {0.13f, 0.12f, 0.10f}, [=](V p) {
        // Pauldron and an upper-arm plate.
        float o = ell(p, {0.012f, 0.004f, 0}, {0.080f, 0.082f, 0.078f}), i = ell(p, {0.010f, -0.004f, 0}, {0.070f, 0.072f, 0.068f});
        if (A) o = smax(o, dot(p, normalize(V(1, 1.1f, 0))) - 0.062f, 0.004f);
        float d = smax(o, -i, 0.003f);
        d = smax(d, -(p.y + 0.022f + p.x * 0.35f), 0.006f);
        d = groove(d, p.y - 0.018f + p.x * 0.35f, 0.002f, 0.006f);
        float a = cone(p, {0.004f, -0.09f, 0}, {0.004f, -0.215f, 0}, 0.043f, 0.036f);
        a = smax(a, std::fabs(p.y + 0.150f) - 0.062f, 0.006f);
        a = groove(a, p.y + 0.195f, 0.002f, 0.004f);
        return mn(d, a);
    });
    add(UpperArmL, D.trim, {-0.06f, -0.05f, -0.10f}, {0.15f, 0.13f, 0.10f}, [=](V p) {
        if (A) return box(p, {0.076f, 0.040f, 0}, {0.010f, 0.050f, 0.036f}, 0.004f);
        return smax(ell(p, {0.012f, 0.004f, 0}, {0.086f, 0.088f, 0.084f}), std::fabs(p.y + 0.014f + p.x * 0.35f) - 0.008f, 0.004f);
    });
    add(ForearmL, D.frame, {-0.05f, -0.28f, -0.05f}, {0.05f, 0.05f, 0.05f},
        [](V p) { return cone(p, {}, {0, -kForearm, 0}, 0.030f, 0.024f); });
    add(ForearmL, D.shell, {-0.09f, -0.27f, -0.10f}, {0.09f, 0.03f, 0.09f}, [=](V p) {
        float d = cone(p, {0, -0.06f, -0.004f}, {0, -0.215f, 0}, 0.047f, 0.037f);
        d = smin(d, ell(p, {0, -0.080f, -0.010f}, {0.050f, 0.055f, 0.050f}), 0.02f);
        d = smax(d, std::fabs(p.y + 0.133f) - 0.100f, 0.008f);
        d = groove(d, p.y + 0.175f, 0.0026f, 0.004f);
        return groove(d, std::fabs(p.x) - 0.020f, 0.0026f, 0.004f);
    }, 0.0035f);
    add(ForearmL, D.trim, {-0.08f, -0.27f, -0.12f}, {0.08f, 0.04f, 0.08f}, [=](V p) {
        float cuff = disc(p, {0, -0.226f, 0}, Y, 0.043f, 0.012f, 0.005f);
        // Elbow guard.
        float e = A ? box(p, {0, -0.030f, -0.052f}, {0.018f, 0.050f, 0.012f}, 0.005f)
                    : ell(p, {0, -0.020f, -0.040f}, {0.028f, 0.040f, 0.018f});
        return mn(cuff, e);
    });
    add(ForearmL, D.light, {-0.02f, -0.18f, 0.02f}, {0.02f, -0.06f, 0.07f},
        [](V p) { return box(p, {0, -0.115f, 0.040f}, {0.0045f, 0.042f, 0.010f}, 0.003f); }, 0.0022f);

    // Hands. Local -y runs on from the forearm; the palm faces +z.
    auto palm = [](V p) { return box(p, {0, -0.042f, 0.002f}, {0.036f, 0.036f, 0.019f}, 0.013f); };
    add(HandL, D.frame, {-0.07f, -0.13f, -0.05f}, {0.07f, 0.03f, 0.08f}, [=](V p) {
        float d = palm(p);
        for (int i = 0; i < 4; ++i) {
            float x = -0.027f + 0.018f * i;
            d = mn(d, cone(p, {x, -0.072f, -0.004f}, {x, -0.090f, 0.020f}, 0.0105f, 0.0105f));
            d = mn(d, cone(p, {x, -0.090f, 0.022f}, {x, -0.062f, 0.036f}, 0.0100f, 0.0090f));
        }
        return mn(d, cone(p, {-0.036f, -0.045f, 0.020f}, {0.006f, -0.076f, 0.046f}, 0.0115f, 0.0095f));
    }, 0.0028f);
    Material knuckle = D.shell;
    add(HandL, knuckle, {-0.06f, -0.11f, -0.05f}, {0.06f, 0.0f, 0.03f}, [](V p) {
        return groove(box(p, {0, -0.052f, -0.017f}, {0.040f, 0.036f, 0.009f}, 0.006f), p.y + 0.062f, 0.002f, 0.004f);
    }, 0.0028f);
    R.openHand.addSdf([=](V p) {
        float d = palm(p);
        for (int i = 0; i < 4; ++i) {
            float x = -0.027f + 0.018f * i, sx = -0.040f + 0.027f * i;
            d = mn(d, cone(p, {x, -0.070f, 0}, {sx, -0.112f, 0.004f}, 0.0095f, 0.0088f));
            d = mn(d, cone(p, {sx, -0.112f, 0.004f}, {sx * 1.15f, -0.142f, 0.016f}, 0.0088f, 0.0070f));
        }
        return mn(d, cone(p, {-0.034f, -0.035f, 0.006f}, {-0.066f, -0.080f, 0.022f}, 0.0115f, 0.0085f));
    }, {-0.10f, -0.17f, -0.05f}, {0.08f, 0.03f, 0.06f}, 0.0028f, D.frame);
    R.openHand.addSdf([](V p) { return box(p, {0, -0.045f, -0.017f}, {0.037f, 0.030f, 0.009f}, 0.006f); },
                      {-0.06f, -0.10f, -0.05f}, {0.06f, 0.0f, 0.03f}, 0.003f, knuckle);

    // --- Leg (left) -----------------------------------------------------------
    auto thigh = [](V p) {
        float d = cone(p, {0, -0.02f, 0}, {-0.010f, -0.36f, 0.004f}, 0.079f, 0.050f);
        return smin(d, cone(p, {0, -0.30f, 0}, {0, -kThigh, 0}, 0.050f, 0.042f), 0.03f);
    };
    add(ThighL, D.frame, {-0.12f, -0.49f, -0.11f}, {0.12f, 0.09f, 0.11f}, [=](V p) {
        return smin(thigh(p), disc(p, {0, -kThigh, 0}, {1, 0, 0}, 0.044f, 0.044f, 0.008f), 0.010f);
    }, 0.0045f);
    add(ThighL, D.shell, {-0.13f, -0.40f, -0.12f}, {0.13f, 0.07f, 0.12f}, [=](V p) {
        float d = thigh(p) - 0.010f;
        d = smax(d, p.y + 0.085f - p.x * 0.9f, 0.008f);                 // slanted top edge, higher outside
        d = smax(d, -(p.y + 0.345f + 0.25f * std::fabs(p.x)), 0.006f);
        d = groove(d, p.x + 0.012f, 0.0026f, 0.004f);
        return groove(d, p.y + 0.270f - 0.3f * p.x, 0.0026f, 0.004f);
    });
    add(ThighL, D.trim, {0.02f, -0.27f, -0.09f}, {0.16f, 0.07f, 0.09f}, [=](V p) {
        // Hip plate, hanging on the outside.
        V q = p;
        q.x -= 0.018f * smoothstep(-0.02f, -0.20f, p.y);
        if (A) {
            float d = box(q, {0.094f, -0.075f, 0}, {0.010f, 0.105f, 0.062f}, 0.004f);
            d = smax(d, std::fabs(p.z) - 0.066f - 0.32f * (p.y + 0.10f), 0.004f);
            return groove(d, p.y + 0.055f + 0.4f * std::fabs(p.z), 0.0026f, 0.004f);
        }
        float o = ell(q, {0.052f, -0.070f, 0}, {0.054f, 0.125f, 0.084f}), i = ell(q, {0.043f, -0.075f, 0}, {0.053f, 0.125f, 0.082f});
        return groove(smax(smax(o, -i, 0.003f), -(q.x - 0.062f), 0.005f), p.y + 0.085f, 0.0026f, 0.004f);
    });
    add(ThighL, D.light, {0.0f, -0.31f, -0.10f}, {0.13f, -0.20f, 0.10f}, [=](V p) {
        return smax(thigh(p) - 0.012f, mx(std::fabs(p.y + 0.245f) - 0.024f, std::fabs(p.z) - 0.0045f), 0.002f);
    }, 0.0025f);

    auto calf = [](V p) {
        float d = cone(p, {0, -0.02f, 0}, {0, -kShin, 0}, 0.040f, 0.032f);
        return smin(d, ell(p, {0, -0.125f, -0.018f}, {0.047f, 0.110f, 0.046f}), 0.03f);
    };
    add(ShinL, D.frame, {-0.08f, -0.47f, -0.10f}, {0.08f, 0.05f, 0.08f}, calf, 0.0045f);
    add(ShinL, D.shell, {-0.11f, -0.44f, -0.12f}, {0.11f, 0.06f, 0.11f}, [=](V p) {
        // Tall boot, flared toward the ankle.
        float d = calf(p) - 0.012f - 0.018f * smoothstep(-0.22f, -0.40f, p.y);
        d = smax(d, p.y + 0.075f - 0.7f * mx(p.z, 0), 0.006f);
        d = smax(d, -(p.y + 0.405f), 0.006f);
        d = groove(d, p.y + 0.310f, 0.0026f, 0.004f);
        return groove(d, std::fabs(p.x) - 0.024f, 0.0026f, 0.004f);
    });
    add(ShinL, D.trim, {-0.07f, -0.12f, -0.02f}, {0.07f, 0.09f, 0.11f}, [=](V p) {
        // Knee guard.
        if (A) {
            float d = box(p, {0, 0.002f, 0.050f}, {0.034f, 0.062f, 0.018f}, 0.006f);
            d = smax(d, std::fabs(p.x) + 0.55f * p.y - 0.042f, 0.004f);
            return smax(d, std::fabs(p.x) * 0.6f + p.z - 0.068f, 0.004f);
        }
        return smax(ell(p, {0, 0.000f, 0.036f}, {0.041f, 0.058f, 0.032f}), -p.z + 0.02f, 0.006f);
    });
    add(ShinL, D.light, {-0.09f, -0.30f, 0.0f}, {0.09f, -0.12f, 0.09f}, [=](V p) {
        return smax(calf(p) - 0.0135f - 0.018f * smoothstep(-0.22f, -0.40f, p.y),
                    mx(std::fabs(p.y + 0.205f) - 0.070f, mx(std::fabs(p.x) - 0.0040f, -p.z)), 0.002f);
    }, 0.0024f);

    // Foot: ankle at the origin, sole at -kAnkle, toe toward +z.
    add(FootL, D.shell, {-0.07f, -0.11f, -0.11f}, {0.07f, 0.06f, 0.19f}, [=](V p) {
        float d = cone(p, {0, -0.045f, -0.020f}, {0, -0.066f, 0.110f}, 0.043f, 0.034f);
        d = smin(d, ell(p, {0, -0.055f, -0.040f}, {0.037f, 0.055f, 0.040f}), 0.02f);
        d = smin(d, cone(p, {0, 0.012f, -0.004f}, {0, -0.03f, 0.0f}, 0.040f, 0.042f), 0.02f);
        d = smax(d, -(p.y + 0.079f), 0.004f);
        d = groove(d, p.z - 0.080f + 0.4f * p.y, 0.0026f, 0.004f);
        return groove(d, p.y + 0.030f + 0.25f * p.z, 0.0026f, 0.004f);
    }, 0.0035f);
    add(FootL, D.trim, {-0.07f, -0.11f, -0.11f}, {0.07f, -0.03f, 0.19f}, [=](V p) {
        V q{p.x, 0, p.z};
        float o = cone(q, {0, 0, -0.035f}, {0, 0, 0.112f}, 0.043f, 0.040f);
        o = smax(o, std::fabs(p.y + 0.086f) - 0.009f, 0.004f);
        return smax(o, -mx(mx(std::fabs(p.z - 0.018f) - 0.022f, p.y + 0.084f), -0.02f), 0.004f);   // arch
    }, 0.0035f);
    (void)c;
    return R;
}
