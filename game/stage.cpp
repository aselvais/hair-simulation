#include "stage.h"

#include <functional>
#include <random>

Mesh buildStage() {
    Mesh m;
    std::mt19937 rng(7);
    std::uniform_real_distribution<float> U(0, 1);
    auto R = [&](float a, float b) { return a + (b - a) * U(rng); };

    const Material red{{0.42f, 0.030f, 0.022f}, 0, 0.42f, 0}, black{{0.020f, 0.018f, 0.022f}, 0.1f, 0.35f, 0};
    const Material stone{{0.17f, 0.16f, 0.18f}, 0, 0.8f, 0}, darkStone{{0.075f, 0.07f, 0.085f}, 0, 0.75f, 0};
    const Material gold{{0.72f, 0.45f, 0.14f}, 0.9f, 0.3f, 0}, rope{{0.55f, 0.46f, 0.30f}, 0, 0.9f, 0};
    const Material paper{{1.0f, 0.36f, 0.12f}, 0, 0.8f, 1.7f}, flame{{1.0f, 0.55f, 0.20f}, 0, 0.8f, 3.2f};
    const Material white{{0.75f, 0.72f, 0.68f}, 0, 0.8f, 0}, bark{{0.050f, 0.034f, 0.032f}, 0, 0.9f, 0};

    // Torii gate, framing the sun behind the fighters.
    const float tz = -4.3f;
    for (float s : {-1.0f, 1.0f}) {
        m.addTube({2.35f * s, 0.30f, tz}, {2.18f * s, 4.35f, tz}, 0.20f, 0.17f, red, 28);
        m.addTube({2.36f * s, 0, tz}, {2.35f * s, 0.34f, tz}, 0.27f, 0.25f, black, 28);
        m.addBox({2.215f * s, 3.42f, tz}, {0.30f, 0.05f, 0.05f}, black);
    }
    m.addBox({0, 3.42f, tz}, {2.95f, 0.13f, 0.09f}, red);
    m.addBox({0, 3.92f, tz}, {0.24f, 0.36f, 0.07f}, black);
    m.addBox({0, 3.92f, tz + 0.05f}, {0.17f, 0.28f, 0.04f}, gold);
    for (int i = -12; i <= 12; ++i) {   // the top beams sweep up at the ends
        auto h = [](float x) { return 4.45f + 0.021f * x * x * std::fabs(x) * 0.42f + 0.012f * x * x; };
        float x = i * 0.27f, a = std::atan((h(x + 0.13f) - h(x - 0.13f)) / 0.26f);
        Mat3 r;
        r.c0 = {std::cos(a), std::sin(a), 0};
        r.c1 = {-std::sin(a), std::cos(a), 0};
        m.addBox({x, h(x), tz}, {0.140f, 0.10f, 0.15f}, red, r);
        m.addBox({x, h(x) + 0.17f, tz}, {0.141f, 0.075f, 0.23f}, black, r);
    }
    // Sacred rope with paper streamers.
    for (int i = 0; i < 24; ++i) {
        auto p = [&](int k) { float u = k / 24.0f * 2 - 1; return Vec3(2.1f * u, 3.02f + 0.24f * u * u, tz + 0.05f); };
        m.addTube(p(i), p(i + 1), 0.045f + 0.03f * (1 - std::fabs(i / 12.0f - 1)), 0.045f + 0.03f * (1 - std::fabs((i + 1) / 12.0f - 1)), rope, 10);
        if (i % 6 == 3)
            for (int k = 0; k < 3; ++k) m.addBox(p(i) + Vec3(0.028f * (k % 2 ? 1 : -1), -0.11f - 0.075f * k, 0.02f), {0.036f, 0.045f, 0.004f}, white);
    }

    // Parapet with a red railing.
    m.addBox({0, 0.02f, -5.0f}, {10, 0.16f, 0.22f}, darkStone);
    for (float s : {-1.0f, 1.0f}) {
        for (int i = 0; i < 8; ++i) {
            float x = s * (3.05f + i * 0.9f);
            m.addBox({x, 0.55f, -4.95f}, {0.055f, 0.50f, 0.055f}, red);
            m.addSphere({x, 1.13f, -4.95f}, {0.075f, 0.095f, 0.075f}, gold, 14);
        }
        for (float y : {0.42f, 0.70f, 0.95f}) m.addBox({s * 6.2f, y, -4.95f}, {3.2f, 0.035f, 0.035f}, red);
    }

    // Stone lanterns.
    for (float s : {-1.0f, 1.0f})
        for (float z : {-3.0f}) {
            Vec3 o{3.75f * s, 0, z};
            m.addBox(o + Vec3(0, 0.08f, 0), {0.30f, 0.08f, 0.30f}, stone);
            m.addTube(o + Vec3(0, 0.16f, 0), o + Vec3(0, 0.85f, 0), 0.13f, 0.10f, stone, 6);
            m.addBox(o + Vec3(0, 0.91f, 0), {0.25f, 0.06f, 0.25f}, stone);
            m.addBox(o + Vec3(0, 1.13f, 0), {0.13f, 0.16f, 0.13f}, flame);
            for (float x : {-1.0f, 1.0f}) for (float y : {-1.0f, 1.0f}) m.addBox(o + Vec3(0.15f * x, 1.13f, 0.15f * y), {0.035f, 0.17f, 0.035f}, stone);
            m.addTube(o + Vec3(0, 1.30f, 0), o + Vec3(0, 1.56f, 0), 0.40f, 0.09f, stone, 6);
            m.addSphere(o + Vec3(0, 1.62f, 0), {0.08f, 0.10f, 0.08f}, stone, 12);
        }

    // Strings of paper lanterns from the gate to poles at the sides.
    for (float s : {-1.0f, 1.0f}) {
        Vec3 a{2.35f * s, 3.42f, tz + 0.15f}, b{7.4f * s, 3.9f, tz + 0.5f};
        m.addTube({b.x, 0, b.z}, {b.x, 4.1f, b.z}, 0.07f, 0.055f, black, 12);
        Vec3 last = a;
        for (int i = 1; i <= 24; ++i) {
            float u = i / 24.0f;
            Vec3 p = a + (b - a) * u - Vec3(0, 0.75f * 4 * u * (1 - u), 0);
            m.addTube(last, p, 0.008f, 0.008f, black, 5);
            last = p;
            if (i % 4 == 2) {
                m.addSphere(p - Vec3(0, 0.24f, 0), {0.145f, 0.185f, 0.145f}, paper, 20);
                for (float e : {-1.0f, 1.0f}) m.addTube(p - Vec3(0, 0.24f - 0.175f * e, 0), p - Vec3(0, 0.24f - 0.205f * e, 0), 0.075f, 0.075f, black, 14);
            }
        }
    }

    // Big drums.
    for (float s : {-1.0f, 1.0f}) {
        Vec3 c{5.2f * s, 0.98f, -3.6f}, ax = normalize(Vec3(-0.45f * s, 0, 1));
        m.addTube(c - ax * 0.38f, c, 0.50f, 0.57f, red, 32);
        m.addTube(c, c + ax * 0.38f, 0.57f, 0.50f, red, 32);
        m.addTube(c + ax * 0.375f, c + ax * 0.395f, 0.485f, 0.48f, white, 32);
        for (int i = 0; i < 20; ++i) {
            float t = 6.2832f * i / 20;
            Vec3 u = normalize(cross(ax, {0, 1, 0}));
            m.addSphere(c + ax * 0.34f + (u * std::cos(t) + Vec3(0, 1, 0) * std::sin(t)) * 0.51f, {0.018f, 0.018f, 0.018f}, gold, 8);
        }
        m.addBox(c + Vec3(0, -0.72f, 0), {0.48f, 0.27f, 0.26f}, black);
    }

    // Cherry trees: branching trunks and clouds of petals.
    const Material blossomBase{{0.80f, 0.27f, 0.38f}, 0, 0.8f, 0};
    for (float s : {-1.0f, 1.0f}) {
        std::vector<Vec3> tips;
        std::function<void(Vec3, Vec3, float, float, int)> grow = [&](Vec3 p, Vec3 d, float len, float r, int depth) {
            Vec3 q = p + d * len;
            m.addTube(p, q, r, r * 0.72f, bark, 9);
            if (depth <= 1) tips.push_back(q);
            if (depth == 0) return;
            for (int k = 0; k < 3; ++k) {
                Vec3 e = normalize(d + Vec3(R(-0.9f, 0.9f) - 0.22f * s, R(-0.10f, 0.55f), R(-0.5f, 0.5f)));
                grow(q, e, len * R(0.62f, 0.85f), r * 0.66f, depth - 1);
            }
        };
        grow({6.6f * s, -0.1f, -4.3f}, normalize(Vec3(-0.16f * s, 1, 0.05f)), 1.45f, 0.20f, 3);
        for (Vec3 t : tips)
            for (int i = 0; i < 200; ++i) {
                Vec3 n = normalize(Vec3(R(-1, 1), R(-1, 1), R(-1, 1)));
                Vec3 p = t + mulc(n, Vec3(0.52f, 0.36f, 0.46f)) * std::sqrt(R(0.1f, 1));
                Material b = blossomBase;
                b.color = b.color * R(0.65f, 1.15f) + Vec3(0.08f, 0.10f, 0.10f) * U(rng);
                Vec3 u = normalize(cross(n, normalize(Vec3(R(-1, 1), R(-1, 1), R(-1, 1))))), w = normalize(cross(n, u) + n * R(-0.7f, 0.7f));
                const float z = R(0.026f, 0.048f);
                unsigned o = (unsigned)m.v.size();
                for (auto c : {Vec3(-1, -0.6f, 0), Vec3(1, -0.6f, 0), Vec3(0.7f, 1, 0), Vec3(-0.7f, 1, 0)})
                    m.v.push_back({p + (u * c.x + w * c.y) * z, normalize(n + Vec3(0, 0.3f, 0)), b.color, 0, 0.85f, 0});
                for (unsigned k : {0u, 1u, 2u, 0u, 2u, 3u}) m.idx.push_back(o + k);
            }
    }

    // City below and behind.
    for (int i = 0; i < 90; ++i) {
        float z = -R(20, 85), x = R(-1, 1) * (10 - z * 0.75f), h = R(-5, 3.5f) + R(0, 1) * R(0, 1) * 15 * (0.6f - z / 90);
        if (std::fabs(x - 0.2052f * -z) < 6 - z * 0.06f) h = std::min(h, R(-4, 1.5f) - z * 0.015f);   // keep the sun in view
        float w = R(1.4f, 3.6f), d = R(1.4f, 3.0f);
        Material b{Vec3(0.050f, 0.040f, 0.070f) * R(0.6f, 1.3f), 0, U(rng), -1};
        m.addBox({x, h - 25, z}, {w, 25, d}, b);
        if (U(rng) < 0.5f) m.addBox({x, h + 0.5f, z}, {w * 0.5f, 0.5f, d * 0.5f}, b);
        if (U(rng) < 0.3f) {
            m.addTube({x, h, z}, {x, h + R(2, 4), z}, 0.06f, 0.03f, black, 5);
        } else if (U(rng) < 0.32f) {   // neon signs
            Vec3 c = U(rng) < 0.5f ? Vec3(1.0f, 0.12f, 0.32f) : U(rng) < 0.5f ? Vec3(0.10f, 0.7f, 1.0f) : Vec3(1.0f, 0.5f, 0.08f);
            m.addBox({x + w * R(-0.6f, 0.6f), h - R(2, 4), z + d + 0.1f}, {0.28f, R(0.9f, 1.9f), 0.1f}, {c, 0, 0.8f, 1.6f});
        }
    }
    return m;
}
