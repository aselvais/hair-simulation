#include "skeleton.h"

namespace {
constexpr float D = 3.14159265f / 180;

// Columns from an up axis and an approximate front.
Mat3 frame(Vec3 up, Vec3 front) {
    Mat3 m;
    m.c1 = normalize(up);
    m.c0 = normalize(cross(m.c1, front));
    m.c2 = cross(m.c0, m.c1);
    return m;
}
Vec3 dirYaw(float deg) { return {std::cos(deg * D), 0, std::sin(deg * D)}; }

// Trunk segment: turned by yaw, then leaned forward (toward +x) and tilted sideways (toward +z).
Mat3 trunk(float yaw, float lean, float tilt) {
    Vec3 up = normalize(Vec3(std::sin(lean * D), std::cos(lean * D), std::sin(tilt * D)));
    Vec3 f = dirYaw(yaw);
    return frame(up, f - up * dot(f, up));
}
Vec3 rotY(Vec3 v, float deg) {
    float c = std::cos(deg * D), s = std::sin(deg * D);
    return {v.x * c - v.z * s, v.y, v.x * s + v.z * c};
}
Vec3 rotLean(Vec3 v, float deg) {   // + tips up toward +x
    float c = std::cos(deg * D), s = std::sin(deg * D);
    return {v.x * c + v.y * s, -v.x * s + v.y * c, v.z};
}

// Two-bone IK. Returns the middle joint and moves `end` within reach.
Vec3 bend(Vec3 a, Vec3& end, float l1, float l2, Vec3 pole) {
    Vec3 d = end - a;
    float len = clampf(length(d), 0.12f, (l1 + l2) * 0.997f);
    d = normalize(d);
    end = a + d * len;
    float x = (l1 * l1 - l2 * l2 + len * len) / (2 * len);
    float h = std::sqrt(std::max(0.0f, l1 * l1 - x * x));
    Vec3 p = pole - d * dot(pole, d);
    return a + d * x + normalize(p) * h;
}
}  // namespace

Pose lerp(const Pose& a, const Pose& b, float t) {
    Pose r;
    auto *x = reinterpret_cast<const float*>(&a), *y = reinterpret_cast<const float*>(&b);
    auto* o = reinterpret_cast<float*>(&r);
    for (int i = 0; i < kPoseFloats; ++i) o[i] = x[i] + (y[i] - x[i]) * t;
    return r;
}

Pose mirrored(const Pose& p) {
    Pose r = p;
    r.hip.z = -p.hip.z;
    r.hipYaw = -p.hipYaw; r.chestYaw = -p.chestYaw; r.headYaw = -p.headYaw;
    r.chestTilt = -p.chestTilt; r.spin = -p.spin;
    for (int i = 0; i < 2; ++i) {
        r.hand[i] = p.hand[1 - i]; r.hand[i].z *= -1;
        r.foot[i] = p.foot[1 - i]; r.foot[i].z *= -1;
        r.elbow[i] = p.elbow[1 - i]; r.footFree[i] = p.footFree[1 - i]; r.heel[i] = p.heel[1 - i];
    }
    return r;
}

Skeleton solve(const Pose& p, Vec3 root, float yawDeg) {
    using namespace body;
    Skeleton s;
    const Mat3 hipR = trunk(p.hipYaw, p.hipLean, 0), chestR = trunk(p.chestYaw, p.chestLean, p.chestTilt);
    s.b[Pelvis] = {hipR, p.hip};
    Vec3 waist = p.hip + hipR.c1 * 0.075f;
    Vec3 chest = waist + normalize(hipR.c1 + chestR.c1) * 0.125f;
    s.b[Abdomen] = {frame(chest - waist, hipR.c2 + chestR.c2), waist};
    s.b[Chest] = {chestR, chest};
    Vec3 neck = chest + chestR * Vec3(0, 0.235f, -0.012f);
    const Mat3 headR = trunk(p.headYaw, p.headLean, p.chestTilt * 0.3f);
    Vec3 neckTop = neck + normalize(chestR.c1 + headR.c1) * 0.055f;
    s.b[Neck] = {frame(neckTop - neck, chestR.c2 + headR.c2), neck};
    // The head turns about the top of the neck, as in the hair simulation's mannequin.
    s.b[Head] = {headR, neckTop - headR * head::pivot};

    for (int i = 0; i < 2; ++i) {
        const float side = i == 0 ? 1.0f : -1.0f;   // along c0
        Vec3 sh = chest + chestR * Vec3(0.158f * side, 0.178f, -0.008f), hand = p.hand[i];
        Vec3 out = chestR.c0 * side;
        Vec3 pole = Vec3(0, -1, 0) * (1 - p.elbow[i]) + out * (0.25f + p.elbow[i]) - chestR.c2 * 0.35f;
        Vec3 el = bend(sh, hand, kUpperArm, kForearm, pole);
        Vec3 u = sh - el, f = el - hand;
        Vec3 hinge = normalize(cross(pole, hand - sh));
        s.b[UpperArmL + i] = {frame(u, cross(hinge, u) * -1.0f), sh};
        s.b[ForearmL + i] = {frame(f, cross(hinge, f) * -1.0f), el};
        s.b[HandL + i] = {s.b[ForearmL + i].R, hand};

        Vec3 hj = p.hip + hipR * Vec3(0.088f * side, -0.035f, 0);
        Vec3 toe = dirYaw(p.hipYaw * 0.75f - 10 * side);
        float lift = p.heel[i] * D * (1 - p.footFree[i]);
        Vec3 ank = p.foot[i] + Vec3(0, kAnkle + std::sin(lift) * 0.13f, 0) + toe * (0.13f * (1 - std::cos(lift)));
        Vec3 kp = normalize(hipR.c2 + toe * 0.6f + Vec3(0, 0.45f, 0) + hipR.c0 * (side * 0.12f));
        Vec3 knee = bend(hj, ank, kThigh, kShin, kp);
        Vec3 t = hj - knee, sn = knee - ank;
        s.b[ThighL + i] = {frame(t, kp - normalize(t) * dot(kp, normalize(t))), hj};
        s.b[ShinL + i] = {frame(sn, kp - normalize(sn) * dot(kp, normalize(sn))), knee};
        const Mat3& sr = s.b[ShinL + i].R;
        Vec3 flatF = toe * std::cos(lift) - Vec3(0, 1, 0) * std::sin(lift);
        Vec3 flatU = toe * std::sin(lift) + Vec3(0, 1, 0) * std::cos(lift);
        Vec3 freeF = normalize(sr.c2 * 0.75f - sr.c1 * 0.66f), freeU = normalize(sr.c1 * 0.75f + sr.c2 * 0.66f);
        float ff = p.footFree[i];
        s.b[FootL + i] = {frame(flatU * (1 - ff) + freeU * ff, flatF * (1 - ff) + freeF * ff), ank};
    }

    for (HeadPose& b : s.b) {
        auto xf = [&](Vec3 v) { return rotY(rotY(rotLean(v, p.flip), p.spin), yawDeg); };
        Vec3 axis{p.hip.x, 0, p.hip.z};
        Vec3 t = p.hip + rotLean(b.t - p.hip, p.flip);
        b.t = root + rotY(axis + rotY(t - axis, p.spin), yawDeg);
        b.R.c0 = xf(b.R.c0); b.R.c1 = xf(b.R.c1); b.R.c2 = xf(b.R.c2);
    }
    return s;
}

HairBody hairBody(const Skeleton& s) {
    HairBody h;
    h.head = s.b[Head];
    const HeadPose &c = s.b[Chest], &p = s.b[Pelvis];
    h.capsules = {
        {s.b[Neck].t, s.b[Head].toWorld({0, -0.09f, -0.012f}), 0.048f},
        {c.toWorld({-0.125f, 0.175f, -0.01f}), c.toWorld({0.125f, 0.175f, -0.01f}), 0.072f},
        {c.toWorld({-0.055f, 0.10f, 0.02f}), c.toWorld({0.055f, 0.10f, 0.02f}), 0.112f},
        {p.toWorld({-0.05f, 0, -0.01f}), c.toWorld({-0.04f, 0.02f, 0}), 0.095f},
        {p.toWorld({0.05f, 0, -0.01f}), c.toWorld({0.04f, 0.02f, 0}), 0.095f},
        {s.b[UpperArmL].t, s.b[ForearmL].t, 0.058f},
        {s.b[UpperArmR].t, s.b[ForearmR].t, 0.058f},
    };
    return h;
}
