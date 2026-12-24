#include "fight.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>

namespace {
constexpr float dt = 1.0f / 60;
enum Limb { HL, HR, FL, FR, NoLimb };
enum Flags { Low = 1, Overhead = 2, Knock = 4, Special = 8, LaunchUp = 16 };
enum Ease { Smooth, Snap, Linear };

struct Key { int t; Pose p; Ease e; };
struct MoveDef {
    int startup, active, total;
    float dmg;
    int hitstun, blockstun;
    float push;      // speed given to the defender
    int flags;
    Limb limb;
    float radius;
    float lunge;     // forward speed during startup
    std::vector<Key> keys;
};

Pose stance() { return {}; }
Pose crouch() {
    Pose p;
    p.hip = {-0.04f, 0.50f, 0};
    p.hipLean = 14; p.chestLean = 24; p.chestYaw = 46; p.headLean = 6;
    p.hand[0] = {0.36f, 0.93f, -0.02f}; p.hand[1] = {0.20f, 0.88f, 0.14f};
    p.foot[0] = {0.24f, 0, -0.13f}; p.foot[1] = {-0.24f, 0, 0.15f};
    p.heel[0] = 6; p.heel[1] = 42;
    return p;
}
Pose airTuck() {
    Pose p;
    p.hip = {0, 0.92f, 0};
    p.chestLean = 14; p.hipLean = 6;
    p.hand[0] = {0.30f, 1.18f, -0.20f}; p.hand[1] = {0.02f, 1.12f, 0.36f};
    p.foot[0] = {0.16f, 0.36f, -0.10f}; p.foot[1] = {-0.20f, 0.20f, 0.10f};
    p.footFree[0] = p.footFree[1] = 1; p.elbow[0] = p.elbow[1] = 0.7f;
    return p;
}
Pose guardPose(bool low) {
    Pose p = low ? crouch() : stance();
    float y = low ? -0.40f : 0;
    p.hip.x -= 0.05f; p.chestLean = low ? 16 : -3; p.chestYaw = 28; p.headLean = 12;
    p.hand[0] = {0.27f, 1.50f + y, -0.03f}; p.hand[1] = {0.24f, 1.42f + y, 0.10f};
    p.elbow[0] = p.elbow[1] = 0;
    return p;
}

const std::vector<MoveDef>& moves() {
    static std::vector<MoveDef> M;
    if (!M.empty()) return M;
    M.resize(kMoves);
    const Pose S = stance(), C = crouch(), J = airTuck();
    auto mod = [](Pose p, auto fn) { fn(p); return p; };

    // Lead jab.
    M[mLP] = {5, 3, 16, 38, 15, 11, 1.6f, 0, HL, 0.13f, 0.5f, {
        {5, mod(S, [](Pose& p) { p.hip.x = 0.05f; p.chestYaw = 82; p.hipYaw = 52; p.hand[0] = {0.86f, 1.40f, 0.0f}; p.hand[1] = {0.16f, 1.34f, 0.12f}; p.elbow[0] = 0.4f; }), Snap},
        {8, mod(S, [](Pose& p) { p.hip.x = 0.05f; p.chestYaw = 80; p.hipYaw = 52; p.hand[0] = {0.84f, 1.40f, 0.0f}; p.hand[1] = {0.16f, 1.34f, 0.12f}; p.elbow[0] = 0.4f; }), Linear},
        {16, S, Smooth}}};
    // Rear straight, body behind it.
    M[mHP] = {10, 4, 31, 88, 22, 16, 3.0f, 0, HR, 0.15f, 1.3f, {
        {6, mod(S, [](Pose& p) { p.hip.x = -0.06f; p.chestYaw = 88; p.hipYaw = 60; p.chestLean = 0; p.hand[1] = {-0.10f, 1.28f, 0.24f}; p.hand[0] = {0.42f, 1.34f, 0}; p.elbow[1] = 0.6f; }), Smooth},
        {10, mod(S, [](Pose& p) { p.hip = {0.17f, 0.80f, 0}; p.chestYaw = -34; p.hipYaw = -4; p.chestLean = 16; p.hand[1] = {1.02f, 1.36f, 0.02f}; p.hand[0] = {0.12f, 1.22f, -0.24f}; p.elbow[1] = 0.5f; p.foot[0].x = 0.42f; p.heel[1] = 48; p.headYaw = 6; }), Snap},
        {17, mod(S, [](Pose& p) { p.hip = {0.16f, 0.80f, 0}; p.chestYaw = -30; p.hipYaw = 0; p.chestLean = 16; p.hand[1] = {0.98f, 1.35f, 0.02f}; p.hand[0] = {0.12f, 1.22f, -0.24f}; p.elbow[1] = 0.5f; p.foot[0].x = 0.42f; p.heel[1] = 46; p.headYaw = 8; }), Linear},
        {31, S, Smooth}}};
    // Lead front kick to the body.
    M[mLK] = {6, 3, 20, 44, 16, 11, 2.0f, 0, FL, 0.14f, 0.4f, {
        {3, mod(S, [](Pose& p) { p.hip = {-0.08f, 0.90f, 0}; p.foot[0] = {0.28f, 0.48f, -0.06f}; p.footFree[0] = 0.4f; p.heel[1] = 5; p.chestLean = -4; }), Smooth},
        {6, mod(S, [](Pose& p) { p.hip = {-0.05f, 0.92f, 0}; p.foot[0] = {0.86f, 0.80f, -0.04f}; p.footFree[0] = 0.35f; p.heel[1] = 12; p.chestLean = -16; p.hipLean = -8; p.hand[0] = {0.20f, 1.24f, -0.22f}; }), Snap},
        {9, mod(S, [](Pose& p) { p.hip = {-0.05f, 0.92f, 0}; p.foot[0] = {0.84f, 0.80f, -0.04f}; p.footFree[0] = 0.35f; p.heel[1] = 12; p.chestLean = -16; p.hipLean = -8; p.hand[0] = {0.20f, 1.24f, -0.22f}; }), Linear},
        {13, mod(S, [](Pose& p) { p.hip = {-0.06f, 0.90f, 0}; p.foot[0] = {0.34f, 0.44f, -0.08f}; p.footFree[0] = 0.4f; p.heel[1] = 5; }), Smooth},
        {20, S, Smooth}}};
    // Roundhouse from the rear leg.
    M[mHK] = {12, 5, 38, 102, 24, 17, 3.4f, 0, FR, 0.17f, 0.9f, {
        {7, mod(S, [](Pose& p) { p.hip = {0.06f, 0.90f, 0}; p.hipYaw = 10; p.chestYaw = 40; p.foot[1] = {0.12f, 0.70f, 0.34f}; p.footFree[1] = 0.8f; p.hand[1] = {0.10f, 1.25f, 0.30f}; p.foot[0].x = 0.10f; p.heel[0] = 14; p.chestLean = -8; }), Smooth},
        {12, mod(S, [](Pose& p) { p.hip = {0.12f, 0.95f, 0}; p.hipYaw = -62; p.hipLean = -16; p.chestYaw = 0; p.chestLean = -24; p.foot[1] = {0.98f, 1.32f, 0.02f}; p.footFree[1] = 1; p.foot[0] = {0.06f, 0, -0.04f}; p.heel[0] = 24; p.hand[0] = {0.02f, 1.36f, -0.26f}; p.hand[1] = {-0.42f, 1.06f, 0.24f}; p.elbow[1] = 0.8f; p.headLean = -8; }), Snap},
        {17, mod(S, [](Pose& p) { p.hip = {0.12f, 0.95f, 0}; p.hipYaw = -84; p.hipLean = -14; p.chestYaw = -20; p.chestLean = -22; p.foot[1] = {0.92f, 1.22f, -0.22f}; p.footFree[1] = 1; p.foot[0] = {0.06f, 0, -0.04f}; p.heel[0] = 24; p.hand[0] = {0.02f, 1.36f, -0.26f}; p.hand[1] = {-0.42f, 1.06f, 0.24f}; p.elbow[1] = 0.8f; p.headLean = -8; }), Linear},
        {26, mod(S, [](Pose& p) { p.hip = {0.04f, 0.90f, 0}; p.hipYaw = -20; p.chestYaw = 10; p.foot[1] = {0.24f, 0.52f, 0.12f}; p.footFree[1] = 0.7f; p.foot[0] = {0.10f, 0, -0.08f}; p.heel[0] = 10; }), Smooth},
        {38, S, Smooth}}};
    // Crouching jab.
    M[mCLP] = {5, 3, 16, 32, 14, 11, 1.4f, 0, HL, 0.13f, 0, {
        {5, mod(C, [](Pose& p) { p.chestYaw = 80; p.hand[0] = {0.80f, 0.96f, 0}; p.elbow[0] = 0.4f; }), Snap},
        {8, mod(C, [](Pose& p) { p.chestYaw = 78; p.hand[0] = {0.78f, 0.96f, 0}; p.elbow[0] = 0.4f; }), Linear},
        {16, C, Smooth}}};
    // Rising uppercut from a crouch: the ground anti-air.
    M[mCHP] = {8, 5, 34, 92, 24, 16, 1.6f, LaunchUp, HR, 0.18f, 0.3f, {
        {4, mod(C, [](Pose& p) { p.hip.y = 0.46f; p.chestYaw = 84; p.hand[1] = {0.02f, 0.56f, 0.24f}; }), Smooth},
        {8, mod(S, [](Pose& p) { p.hip = {0.12f, 0.88f, 0}; p.chestYaw = -20; p.hipYaw = 4; p.chestLean = -4; p.hand[1] = {0.64f, 1.52f, 0.03f}; p.hand[0] = {0.10f, 1.08f, -0.22f}; p.heel[1] = 50; p.headLean = -16; }), Snap},
        {14, mod(S, [](Pose& p) { p.hip = {0.12f, 0.92f, 0}; p.chestYaw = -36; p.hipYaw = -4; p.chestLean = -8; p.hand[1] = {0.40f, 1.88f, 0.0f}; p.hand[0] = {0.06f, 1.06f, -0.24f}; p.heel[1] = 55; p.headLean = -20; }), Linear},
        {34, C, Smooth}}};
    // Crouching toe kick.
    M[mCLK] = {6, 3, 18, 34, 15, 11, 1.6f, Low, FL, 0.13f, 0, {
        {6, mod(C, [](Pose& p) { p.hip = {-0.12f, 0.46f, 0}; p.foot[0] = {0.72f, 0.03f, -0.04f}; p.heel[0] = -25; p.chestLean = 10; }), Snap},
        {9, mod(C, [](Pose& p) { p.hip = {-0.12f, 0.46f, 0}; p.foot[0] = {0.70f, 0.03f, -0.04f}; p.heel[0] = -25; p.chestLean = 10; }), Linear},
        {18, C, Smooth}}};
    // Spinning sweep: knocks down.
    M[mCHK] = {11, 5, 40, 84, 0, 17, 1.8f, Low | Knock, FR, 0.17f, 0.3f, {
        {5, mod(C, [](Pose& p) { p.spin = 110; p.hip.y = 0.42f; p.foot[1] = {0.30f, 0.04f, 0.30f}; p.hand[0] = {0.30f, 0.50f, -0.16f}; }), Smooth},
        {11, mod(C, [](Pose& p) { p.spin = 325; p.hip = {-0.04f, 0.40f, 0}; p.foot[1] = {0.82f, 0.02f, 0.16f}; p.heel[1] = 0; p.footFree[1] = 0.3f; p.hand[0] = {0.10f, 0.72f, -0.36f}; p.hand[1] = {-0.24f, 0.90f, 0.30f}; p.hipYaw = 0; p.chestYaw = 10; p.chestLean = 4; }), Linear},
        {16, mod(C, [](Pose& p) { p.spin = 385; p.hip = {-0.04f, 0.40f, 0}; p.foot[1] = {0.82f, 0.02f, 0.10f}; p.heel[1] = 0; p.footFree[1] = 0.3f; p.hand[0] = {0.10f, 0.72f, -0.36f}; p.hand[1] = {-0.24f, 0.90f, 0.30f}; p.hipYaw = 0; p.chestYaw = 10; p.chestLean = 4; }), Linear},
        {28, mod(C, [](Pose& p) { p.spin = 370; p.foot[1] = {0.20f, 0.04f, 0.26f}; p.hipYaw = 20; }), Smooth},
        {40, mod(C, [](Pose& p) { p.spin = 360; }), Smooth}}};
    // Jumping attacks last until landing.
    M[mJP] = {6, 12, 60, 62, 19, 13, 2.0f, Overhead, HR, 0.17f, 0, {
        {4, mod(J, [](Pose& p) { p.chestYaw = 85; p.hand[1] = {0.0f, 1.50f, 0.28f}; }), Smooth},
        {8, mod(J, [](Pose& p) { p.chestYaw = -20; p.hipYaw = 10; p.chestLean = 34; p.hand[1] = {0.78f, 0.98f, 0.02f}; p.elbow[1] = 0.6f; p.foot[1] = {-0.36f, 0.34f, 0.12f}; }), Snap},
        {60, mod(J, [](Pose& p) { p.chestYaw = -10; p.hipYaw = 14; p.chestLean = 28; p.hand[1] = {0.70f, 0.98f, 0.02f}; p.elbow[1] = 0.6f; }), Smooth}}};
    M[mJK] = {7, 14, 60, 76, 20, 14, 2.4f, Overhead, FR, 0.18f, 0, {
        {4, mod(J, [](Pose& p) { p.foot[1] = {0.10f, 0.52f, 0.16f}; p.hipYaw = 20; }), Smooth},
        {8, mod(J, [](Pose& p) { p.hip.y = 0.94f; p.hipYaw = -40; p.hipLean = -20; p.chestLean = -12; p.chestYaw = 0; p.foot[1] = {0.80f, 0.40f, 0.02f}; p.foot[0] = {0.10f, 0.50f, -0.12f}; p.hand[0] = {0.20f, 1.30f, -0.30f}; p.hand[1] = {-0.34f, 1.24f, 0.28f}; }), Snap},
        {60, mod(J, [](Pose& p) { p.hip.y = 0.94f; p.hipYaw = -36; p.hipLean = -14; p.chestLean = -8; p.chestYaw = 4; p.foot[1] = {0.76f, 0.38f, 0.02f}; p.foot[0] = {0.10f, 0.48f, -0.12f}; p.hand[0] = {0.20f, 1.30f, -0.30f}; p.hand[1] = {-0.34f, 1.24f, 0.28f}; }), Linear}}};
    // Energy blast.
    M[mBlast] = {15, 1, 46, 70, 22, 16, 2.6f, Special, NoLimb, 0.2f, 0, {
        {10, mod(S, [](Pose& p) { p.hip = {-0.10f, 0.78f, 0}; p.chestYaw = 92; p.hipYaw = 62; p.chestLean = 2; p.hand[0] = {-0.06f, 1.02f, 0.30f}; p.hand[1] = {-0.16f, 0.94f, 0.24f}; p.elbow[0] = 0.5f; p.elbow[1] = 0.8f; p.headYaw = 12; }), Smooth},
        {15, mod(S, [](Pose& p) { p.hip = {0.14f, 0.72f, 0}; p.chestYaw = 12; p.hipYaw = 10; p.chestLean = 18; p.hand[0] = {0.74f, 1.22f, -0.05f}; p.hand[1] = {0.72f, 1.12f, 0.08f}; p.elbow[0] = p.elbow[1] = 0.5f; p.foot[0].x = 0.46f; p.foot[1].x = -0.34f; p.heel[1] = 40; }), Snap},
        {30, mod(S, [](Pose& p) { p.hip = {0.13f, 0.73f, 0}; p.chestYaw = 14; p.hipYaw = 12; p.chestLean = 16; p.hand[0] = {0.70f, 1.20f, -0.05f}; p.hand[1] = {0.68f, 1.11f, 0.08f}; p.elbow[0] = p.elbow[1] = 0.5f; p.foot[0].x = 0.46f; p.foot[1].x = -0.34f; p.heel[1] = 38; }), Linear},
        {46, S, Smooth}}};
    // Rising uppercut special.
    M[mRise] = {4, 13, 90, 132, 0, 20, 1.6f, Special | Knock, HR, 0.22f, 1.2f, {
        {3, mod(C, [](Pose& p) { p.hip.y = 0.46f; p.chestYaw = 80; p.hand[1] = {0.10f, 0.56f, 0.24f}; }), Smooth},
        {6, mod(S, [](Pose& p) { p.hip = {0.08f, 0.92f, 0}; p.chestYaw = -30; p.hipYaw = -6; p.chestLean = -4; p.hand[1] = {0.40f, 1.78f, 0.02f}; p.hand[0] = {0.02f, 1.02f, -0.22f}; p.foot[0] = {0.22f, 0.40f, -0.08f}; p.foot[1] = {-0.10f, 0.05f, 0.05f}; p.footFree[0] = p.footFree[1] = 1; p.headLean = -18; }), Snap},
        {30, mod(S, [](Pose& p) { p.spin = -360; p.hip = {0.05f, 0.95f, 0}; p.chestYaw = -30; p.hipYaw = -6; p.chestLean = -4; p.hand[1] = {0.16f, 2.0f, 0.02f}; p.hand[0] = {0.0f, 1.0f, -0.2f}; p.foot[0] = {0.20f, 0.42f, -0.08f}; p.foot[1] = {-0.06f, 0.06f, 0.05f}; p.footFree[0] = p.footFree[1] = 1; p.headLean = -14; }), Linear},
        {50, mod(J, [](Pose& p) { p.spin = -360; }), Smooth}}};
    // Travelling spin kick, up to three hits.
    M[mSpin] = {8, 34, 58, 48, 20, 14, 2.6f, Special, FR, 0.19f, 0, {
        {6, mod(S, [](Pose& p) { p.spin = -60; p.hip.y = 0.90f; p.foot[1] = {0.10f, 0.60f, 0.26f}; p.footFree[1] = 1; p.chestLean = 2; }), Smooth},
        {42, mod(S, [](Pose& p) { p.spin = 1080; p.hip = {0, 0.96f, 0}; p.hipYaw = -40; p.hipLean = -6; p.chestYaw = -10; p.chestLean = -6; p.foot[1] = {0.80f, 0.93f, 0.0f}; p.foot[0] = {0.02f, 0.40f, -0.10f}; p.footFree[0] = p.footFree[1] = 1; p.hand[0] = {0.20f, 1.30f, -0.42f}; p.hand[1] = {-0.24f, 1.30f, 0.42f}; p.elbow[0] = p.elbow[1] = 1; }), Linear},
        {58, mod(S, [](Pose& p) { p.spin = 1080; }), Smooth}}};
    return M;
}

Pose sample(const MoveDef& m, const Pose& entry, int t) {
    const Pose* a = &entry;
    int ta = 0;
    for (const Key& k : m.keys) {
        if (t <= k.t) {
            float u = (float)(t - ta) / std::max(1, k.t - ta);
            if (k.e == Smooth) u = u * u * (3 - 2 * u);
            if (k.e == Snap) u = 1 - (1 - u) * (1 - u);
            return lerp(*a, k.p, u);
        }
        a = &k.p;
        ta = k.t;
    }
    return *a;
}

float segDist(Vec3 p, Vec3 a, Vec3 b, Vec3& closest) {   // in the fighting plane; depth is ignored
    p.z = a.z = b.z = 0;
    Vec3 ab = b - a;
    float t = clampf(dot(p - a, ab) / std::max(dot(ab, ab), 1e-6f), 0, 1);
    closest = a + ab * t;
    return length(p - closest);
}
// Does a circle touch her body? Arms do not count.
bool touches(const Skeleton& s, Vec3 p, float r, Vec3& at) {
    struct { Vec3 a, b; float r; } caps[] = {
        {s.b[Head].t, s.b[Head].t, 0.13f},
        {s.b[Pelvis].t, s.b[Neck].t, 0.15f},
        {s.b[ThighL].t, s.b[ShinL].t, 0.09f}, {s.b[ThighR].t, s.b[ShinR].t, 0.09f},
        {s.b[ShinL].t, s.b[FootL].t, 0.08f}, {s.b[ShinR].t, s.b[FootR].t, 0.08f}};
    for (auto& c : caps) {
        Vec3 q;
        if (segDist(p, c.a, c.b, q) < r + c.r) {
            at = (p + q) * 0.5f;
            at.z = 0.12f;
            return true;
        }
    }
    return false;
}
}  // namespace

Skeleton Fighter::skeleton(float a) const {
    float tn = smoothstep(0, 1, lerpf(prevTurn, turn, a));
    Pose p = lerp(prevPose, pose, a);
    return solve(lerp(p, mirrored(p), tn), {lerpf(prevX, x, a), lerpf(prevY, y, a), 0}, tn * 180);
}

void Match::newMatch() {
    round = 1;
    f[0].wins = f[1].wins = 0;
    newRound();
}

void Match::newRound() {
    for (int i = 0; i < 2; ++i) {
        int w = f[i].wins;
        f[i] = Fighter{};
        f[i].wins = w;
        f[i].x = f[i].prevX = i ? 1.05f : -1.05f;
        f[i].facing = i ? -1 : 1;
        f[i].turn = f[i].prevTurn = (float)i;
        shot[i] = {};
        brain[i] = {};
        comboShown[i] = 0;
        comboT[i] = 99;
    }
    phase = Phase::Intro;
    phaseT = 0;
    timer = kRoundTicks;
    winner = -1;
    hitstop = 0;
}

float Match::timeScale() const {
    if (phase != Phase::KO) return 1;
    return phaseT < 28 ? 0.28f : lerpf(0.28f, 1.0f, smoothstep(28, 50, (float)phaseT));
}

void Match::enter(int i, St s, int mv) {
    Fighter& a = f[i];
    // Whole turns look the same; dropping them keeps blends from unwinding.
    float turns = std::round(a.pose.spin / 360) * 360;
    a.pose.spin -= turns;
    a.prevPose.spin -= turns;
    a.entry = a.pose;
    a.st = s;
    a.t = 0;
    a.move = mv;
    a.hitDone = false;
    a.charge = 0;
}

void Match::readInput(int i, unsigned in, bool allow) {
    Fighter& a = f[i];
    if (!allow) in = 0;
    if ((in & (kLeft | kRight)) == (kLeft | kRight)) in &= ~(unsigned)(kLeft | kRight);
    unsigned press = in & ~a.last;
    a.last = a.held = in;
    const unsigned btn[4] = {kLP, kHP, kLK, kHK};
    for (int k = 0; k < 4; ++k) a.buffer[k] = press & btn[k] ? 0 : std::min(a.buffer[k] + 1, 99);
    a.specialBuf = press & kSpecial ? 0 : std::min(a.specialBuf + 1, 99);
    unsigned fwd = a.facing > 0 ? kRight : kLeft, back = a.facing > 0 ? kLeft : kRight;
    a.dirPos = (a.dirPos + 1) & 31;
    a.dirs[a.dirPos] = (uint8_t)((in & fwd ? 1 : 0) | (in & back ? 2 : 0) | (in & kDown ? 4 : 0) | (in & kUp ? 8 : 0));

    // Double tap to dash.
    auto tap = [&](unsigned key, int& since, St s) {
        ++since;
        if (!(press & key)) return;
        if (since < 14 && a.grounded() && (a.st == St::Idle || a.st == St::Walk || a.st == St::Guard)) {
            enter(i, s);
            since = 99;
        } else since = 0;
    };
    tap(fwd, a.tapFwd, St::Dash);
    tap(back, a.tapBack, St::BackDash);
}

bool Match::startMove(int i, bool cancel) {
    Fighter& a = f[i];
    const int B = 6;   // buffered presses stay valid this long
    int punch = std::min(a.buffer[0], a.buffer[1]), kick = std::min(a.buffer[2], a.buffer[3]);
    if (std::min({punch, kick, a.specialBuf}) > B) return false;
    auto clear = [&] { for (int& b : a.buffer) b = 99; a.specialBuf = 99; };
    auto go = [&](int m) {
        clear();
        enter(i, St::Attack, m);
        events.push_back({m == mRise ? Ev::Rise : m == mSpin ? Ev::Spin : Ev::Whoosh, i, {a.x, 1.2f, 0}, moves()[m].dmg / 100});
        return true;
    };
    if (!a.grounded()) {
        if (a.airUsed || cancel) return false;
        a.airUsed = true;
        return go(punch <= kick ? mJP : mJK);
    }

    // Motions: walk back through recent directions looking for the steps in reverse.
    auto motion = [&](std::initializer_list<int> reversed, int window) {
        auto want = reversed.begin();
        for (int k = 0; k < window && want != reversed.end(); ++k) {
            int d = a.dirs[(a.dirPos - k) & 31], w = *want;
            bool ok = w == 4 ? (d & 4) != 0 : (d & w) && !(d & 4);
            if (w == 5) ok = (d & 1) != 0;   // forward, crouched or not
            if (ok) ++want;
        }
        return want == reversed.end();
    };
    const int dir = a.dirs[a.dirPos];
    if (a.specialBuf <= B) {
        if (dir & 1) return go(mRise);
        if (dir & 2) return go(mSpin);
        if (!shot[i].on) return go(mBlast);
        a.specialBuf = 99;
        return false;
    }
    if (punch <= B && motion({5, 4, 1}, 18)) return go(mRise);
    if (punch <= B && motion({1, 4}, 16) && !shot[i].on) return go(mBlast);
    if (kick <= B && motion({2, 4}, 16)) return go(mSpin);
    if (cancel) return false;

    int best = 0;
    for (int k = 1; k < 4; ++k) if (a.buffer[k] < a.buffer[best]) best = k;
    return go((a.held & kDown ? mCLP : mLP) + best);
}

void Match::act(int i) {
    Fighter &a = f[i], &b = f[1 - i];
    const unsigned fwd = a.facing > 0 ? kRight : kLeft, back = a.facing > 0 ? kLeft : kRight;
    auto turnTo = [&] { if (std::fabs(b.x - a.x) > 0.02f) a.facing = b.x > a.x ? 1 : -1; };
    auto free = [&] {
        turnTo();
        a.comboTaken = 0;
        if (startMove(i, false)) return;
        if (a.held & kUp) {
            a.jumpDir = a.held & kRight ? 1 : a.held & kLeft ? -1 : 0;
            enter(i, St::PreJump);
            return;
        }
        // Holding back next to an attack guards instead of walking away.
        bool threat = (b.st == St::Attack && std::fabs(b.x - a.x) < 1.9f && b.t < moves()[b.move].startup + moves()[b.move].active) ||
                      (shot[1 - i].on && std::fabs(shot[1 - i].x - a.x) < 1.3f);
        a.crouching = a.held & kDown;
        if ((a.held & back) && threat) { if (a.st != St::Guard) enter(i, St::Guard); }
        else if (a.held & kDown) { if (a.st != St::Crouch) enter(i, St::Crouch); }
        else if (a.held & (kLeft | kRight)) { if (a.st != St::Walk) enter(i, St::Walk); }
        else if (a.st != St::Idle) enter(i, St::Idle);
    };

    ++a.t;
    if (a.invuln > 0) --a.invuln;
    switch (a.st) {
        case St::Idle: case St::Walk: case St::Crouch: case St::Guard:
            free();
            a.vx = 0;
            if (a.st == St::Walk) a.vx = (a.held & fwd ? 2.15f : -1.75f) * a.facing;
            break;
        case St::PreJump:
            a.vx = 0;
            if (a.t >= 4) {
                enter(i, St::Jump);
                a.airUsed = false;
                a.vy = 6.5f; a.y = 0.001f; a.vx = 2.7f * a.jumpDir;
                events.push_back({Ev::Jump, i, {a.x, 0, 0}, 1});
            }
            break;
        case St::Jump: startMove(i, false); break;
        case St::Land:
            a.vx = 0;
            if (a.t >= (a.move == mRise ? 16 : 5)) free();
            break;
        case St::Dash:
            a.vx = a.facing * 5.2f * (1 - smoothstep(6, 17, (float)a.t));
            if (a.t > 5 && startMove(i, false)) break;
            if (a.t >= 17) free();
            break;
        case St::BackDash:
            a.vx = -a.facing * 5.0f * (1 - smoothstep(5, 18, (float)a.t));
            if (a.t >= 20) free();
            break;
        case St::Attack: {
            const MoveDef& m = moves()[a.move];
            if (a.move == mJP || a.move == mJK) break;   // ends on landing
            a.vx = 0;
            if (a.t <= m.startup) a.vx = m.lunge * a.facing;
            if (a.move == mRise) {
                if (a.t < 8) a.invuln = 1;
                if (a.t == 5) { a.vy = 6.4f; a.y = 0.001f; }
                if (a.t >= 5) a.vx = 0.7f * a.facing;
            } else if (a.move == mSpin) {
                float u = clampf((a.t - 4) / 40.0f, 0, 1);
                a.y = a.t < 46 ? 0.26f * std::min(1.0f, 4 * u * (1 - u) * 1.6f) : 0;
                a.vx = a.t > 5 && a.t < 44 ? 2.5f * a.facing : 0;
                if (a.t == 20 || a.t == 32) a.hitDone = false;   // one hit per turn
            } else if (a.move == mBlast) {
                a.charge = a.t < 15 ? a.t / 15.0f : 0;
                if (a.t == 15) {
                    Projectile& p = shot[i];
                    p.on = true; p.age = 0;
                    p.x = p.prevX = a.x + a.facing * 0.85f;
                    p.y = 1.17f;
                    p.vx = 4.1f * a.facing;
                    events.push_back({Ev::Blast, i, {p.x, p.y, 0}, 1});
                }
            } else if (a.hitDone && a.t < m.startup + m.active + 8) {
                if (startMove(i, true)) break;               // cancel a hit into a special
                if ((a.move == mLP || a.move == mCLP || a.move == mCLK) && a.t >= 9 && startMove(i, false)) break;   // chains
            }
            if (a.t >= m.total && a.grounded()) { a.y = 0; free(); if (a.st == St::Attack && a.t) enter(i, a.held & kDown ? St::Crouch : St::Idle); }
            break;
        }
        case St::BlockStun:
        case St::HitStun:
            a.vx *= 0.86f;
            if (a.t >= a.stun) free();
            break;
        case St::Launch: break;                               // ends on landing
        case St::Down:
            a.vx *= 0.85f;
            if (a.hp > 0 && a.t >= 26 && phase == Phase::Fight) enter(i, St::GetUp);
            break;
        case St::GetUp:
            a.vx = 0;
            a.invuln = 4;
            if (a.t >= 26) free();
            break;
        case St::Win: case St::Lose: a.vx = 0; break;
    }
}

void Match::physics(int i) {
    Fighter& a = f[i];
    a.x += a.vx * dt;
    if (a.st == St::Attack && a.move == mSpin) return;       // follows its own path
    if (a.y > 0 || a.vy > 0) {
        a.y += a.vy * dt;
        a.vy -= 19.5f * dt;
        if (a.y <= 0 && a.vy <= 0) {
            a.y = a.vy = 0;
            if (a.st == St::Launch) {
                events.push_back({Ev::Fall, i, {a.x, 0.05f, 0}, 1});
                enter(i, St::Down);
                a.vx *= 0.5f;
            } else {
                int mv = a.st == St::Attack ? a.move : -1;
                events.push_back({Ev::Land, i, {a.x, 0, 0}, 1});
                enter(i, St::Land, mv);
            }
        }
    }
}

void Match::pushApart() {
    Fighter &a = f[0], &b = f[1];
    auto solid = [](const Fighter& q) { return q.st != St::Down && q.st != St::Launch && q.hp > 0; };
    const float gap = 0.56f;
    float d = b.x - a.x;
    if (solid(a) && solid(b) && std::fabs(a.y - b.y) < 0.95f && std::fabs(d) < gap) {
        float s = d != 0 ? (d > 0 ? 1.0f : -1.0f) : (float)a.facing;
        float push = std::min((gap - std::fabs(d)) * 0.5f, 0.05f);
        a.x -= s * push;
        b.x += s * push;
    }
    for (Fighter& q : f) q.x = clampf(q.x, -kStage, kStage);
    // Neither may leave the camera's widest view.
    if (std::fabs(b.x - a.x) > 5.0f) { a.x = a.prevX; b.x = b.prevX; }
}

void Match::strike(int ai, int di, int mv, Vec3 at, bool projectile) {
    Fighter &a = f[ai], &d = f[di];
    const MoveDef& m = moves()[mv];
    const float away = projectile ? (shot[ai].vx > 0 ? 1.0f : -1.0f) : (d.x >= a.x ? 1.0f : -1.0f);
    const unsigned back = away > 0 ? kRight : kLeft;
    bool canBlock = d.grounded() && (d.st == St::Idle || d.st == St::Walk || d.st == St::Crouch || d.st == St::Guard || d.st == St::BlockStun);
    bool low = d.held & kDown;
    bool blocked = canBlock && (d.held & back) && !((m.flags & Low) && !low) && !((m.flags & Overhead) && low);
    a.hitDone = a.hitDone || !projectile;

    if (blocked) {
        if (m.flags & Special) d.hp = std::max(1.0f, d.hp - m.dmg * 0.15f);   // chip damage never kills
        enter(di, St::BlockStun);
        d.stun = m.blockstun;
        d.crouching = low;
        d.vx = away * m.push * 1.25f;
        hitstop = 6;
        events.push_back({Ev::Block, di, at, m.dmg / 100});
    } else {
        ++d.comboTaken;
        float scale = std::max(0.4f, 1.0f - 0.12f * (d.comboTaken - 1));
        bool counter = d.st == St::Attack && d.t < moves()[d.move].startup;
        d.hp = std::max(0.0f, d.hp - m.dmg * scale * (counter ? 1.2f : 1.0f));
        d.flash = 1;
        if (d.comboTaken > 1) { comboShown[ai] = d.comboTaken; comboT[ai] = 0; }
        const bool ko = d.hp <= 0;
        if (ko || (m.flags & (Knock | LaunchUp)) || !d.grounded() || (mv == mSpin && a.t >= 32)) {
            enter(di, St::Launch);
            d.vy = mv == mRise ? 5.6f : mv == mCHK ? 2.4f : ko ? 4.6f : 3.8f;
            d.vx = away * (mv == mRise ? 1.4f : mv == mCHK ? 0.9f : 2.3f);
            d.y = std::max(d.y, 0.002f);
        } else {
            d.crouching = low && d.grounded();
            enter(di, St::HitStun);
            d.lowHit = at.y < 1.15f;
            d.stun = m.hitstun;
            d.vx = away * m.push * 1.3f;
        }
        hitstop = ko ? 14 : m.dmg > 80 ? 11 : m.dmg > 60 ? 9 : 6;
        events.push_back({Ev::Hit, di, at, m.dmg / 100});
        if (ko) events.push_back({Ev::KO, di, at, 1});
    }
    // Against the wall the attacker slides back instead.
    if (!projectile && std::fabs(d.x) > kStage - 0.05f && a.grounded()) a.x -= away * m.push * 0.09f;
}

void Match::attacks(int i) {
    Fighter &a = f[i], &b = f[1 - i];
    if (a.st != St::Attack || a.hitDone) return;
    const MoveDef& m = moves()[a.move];
    if (m.limb == NoLimb || a.t < m.startup || a.t >= m.startup + m.active) return;
    if (b.invuln > 0 || b.st == St::Down || b.st == St::GetUp || b.hp <= 0) return;
    if (b.st == St::Launch && b.comboTaken >= 4) return;   // no endless juggles
    // Check the striking fist or foot and a point a little way up the limb.
    Skeleton s = a.skeleton();
    const int tip[4] = {HandL, HandR, FootL, FootR}, mid[4] = {ForearmL, ForearmR, ShinL, ShinR};
    int L = a.facing > 0 ? m.limb : m.limb ^ 1;   // facing left she fights in the mirrored stance
    Vec3 p = s.b[tip[L]].t, q = s.b[mid[L]].t;
    if (m.limb >= FL) p = s.b[tip[L]].toWorld({0, -0.03f, 0.07f});
    Skeleton o = b.skeleton();
    Vec3 at;
    for (float u : {0.0f, 0.35f, 0.7f})
        if (touches(o, p + (q - p) * u, m.radius * (1 - 0.3f * u), at)) { strike(i, 1 - i, a.move, at, false); return; }
}

void Match::shots() {
    if (shot[0].on && shot[1].on && std::fabs(shot[0].x - shot[1].x) < 0.35f) {
        shot[0].on = shot[1].on = false;
        events.push_back({Ev::Clash, 0, {(shot[0].x + shot[1].x) / 2, shot[0].y, 0}, 1.4f});
    }
    for (int i = 0; i < 2; ++i) {
        Projectile& p = shot[i];
        p.prevX = p.x;
        if (!p.on) continue;
        ++p.age;
        p.x += p.vx * dt;
        if (std::fabs(p.x) > kStage + 1.6f) { p.on = false; continue; }
        Fighter& d = f[1 - i];
        if (d.invuln > 0 || d.st == St::Down || d.st == St::GetUp || d.hp <= 0) continue;
        Vec3 at;
        if (touches(d.skeleton(), {p.x, p.y, 0}, 0.13f, at)) {
            p.on = false;
            strike(i, 1 - i, mBlast, at, true);
        }
    }
}

void Match::animate(int i) {
    Fighter& a = f[i];
    const float T = (float)a.t;
    Pose p;
    float rate = 0.28f;
    auto breathe = [&](Pose& q, float amt) {
        float w = std::sin((phaseT + i * 23) * 0.085f);
        q.hip.y += 0.012f * amt * w;
        q.hip.x += 0.008f * amt * std::sin((phaseT + i * 23) * 0.0425f);
        for (Vec3& h : q.hand) h.y += 0.016f * amt * std::sin((phaseT + i * 23) * 0.085f - 0.7f);
        q.chestLean += 1.2f * amt * w;
    };
    switch (a.st) {
        case St::Idle: breathe(p, 1); break;
        case St::Walk: {
            // Feet stay planted while the body moves over them, then swing to catch up.
            bool fw = a.vx * a.facing > 0;
            a.walkPhase += std::fabs(a.vx) * dt / 0.62f * (fw ? 1 : -1);
            for (int k = 0; k < 2; ++k) {
                float ph = a.walkPhase + 0.5f * k;
                ph -= std::floor(ph);
                float off = ph < 0.5f ? 0.155f - ph * 0.62f : -0.155f + smoothstep(0.5f, 1, ph) * 0.31f;
                p.foot[k].x += off;
                if (ph >= 0.5f) { p.foot[k].y = 0.085f * std::sin((ph - 0.5f) * 6.2832f); p.heel[k] += 14; }
            }
            p.hip.y += 0.012f * std::cos(a.walkPhase * 12.566f);
            p.hipYaw += 7 * std::sin(a.walkPhase * 6.2832f);
            p.hipLean += fw ? 3 : -4;
            p.chestLean += fw ? 4 : -4;
            rate = 0.4f;
            break;
        }
        case St::Crouch: p = crouch(); breathe(p, 0.7f); rate = 0.34f; break;
        case St::PreJump: p = crouch(); p.hip.y = 0.62f; p.hand[0].y = 0.8f; p.hand[1].y = 0.75f; rate = 0.4f; break;
        case St::Jump: {
            p = airTuck();
            float up = clampf(a.vy / 7, -1, 1);
            if (up > 0) {   // stretched going up, legs reaching for the ground coming down
                p.foot[0].y -= 0.26f * up; p.foot[1].y -= 0.15f * up;
                p.hand[0].y += 0.3f * up; p.hand[1].y += 0.35f * up;
            } else {
                p.foot[0] = p.foot[0] + (Vec3(0.20f, 0.08f, -0.12f) - p.foot[0]) * -up;
                p.foot[1] = p.foot[1] + (Vec3(-0.20f, 0.04f, 0.13f) - p.foot[1]) * -up;
            }
            rate = 0.2f;
            break;
        }
        case St::Land: p = crouch(); p.hip.y = a.move == mRise ? 0.52f : 0.66f; rate = 0.42f; if (a.t > 9) { p = stance(); rate = 0.2f; } break;
        case St::Dash:
            p.hip = {0.10f, 0.76f, 0}; p.chestLean = 26; p.hipLean = 16;
            p.foot[0] = {0.44f, 0.05f, -0.12f}; p.foot[1] = {-0.46f, 0.03f, 0.13f}; p.heel[1] = 50;
            p.hand[0] = {0.30f, 1.12f, -0.1f}; p.hand[1] = {-0.05f, 1.05f, 0.3f};
            break;
        case St::BackDash:
            p.hip = {-0.10f, 0.80f, 0}; p.chestLean = -8; p.hipLean = -8;
            p.foot[0] = {0.34f, 0.10f, -0.12f}; p.foot[1] = {-0.36f, 0.05f, 0.13f};
            break;
        case St::Attack: a.pose = sample(moves()[a.move], a.entry, a.t); goto done;
        case St::Guard: p = guardPose(a.crouching); rate = 0.45f; break;
        case St::BlockStun: {
            p = guardPose(a.crouching);
            float k = 1 - clampf(T / a.stun, 0, 1);
            p.hip.x -= 0.10f * k; p.chestLean -= 10 * k;
            for (Vec3& h : p.hand) h.x -= 0.10f * k;
            rate = 0.6f;
            break;
        }
        case St::HitStun: {
            float k = 1 - smoothstep(0.35f, 1, T / a.stun);
            Pose h = a.crouching ? crouch() : stance();
            if (a.lowHit) {   // folds over
                h.hip = h.hip + Vec3(-0.16f, -0.05f, 0); h.chestLean = 44; h.hipLean = 18; h.headLean = 40;
                h.hand[0] = h.hip + Vec3(0.34f, 0.10f, -0.10f); h.hand[1] = h.hip + Vec3(0.28f, 0.06f, 0.16f);
            } else {          // snaps back
                h.hip = h.hip + Vec3(-0.12f, 0, 0); h.chestLean = -24; h.hipLean = -8; h.headLean = -40; h.headYaw = 48; h.chestYaw = 72;
                h.hand[0] = h.hip + Vec3(0.34f, 0.26f, -0.26f); h.hand[1] = h.hip + Vec3(-0.12f, 0.20f, 0.44f);
                h.elbow[0] = h.elbow[1] = 0.8f;
            }
            p = lerp(a.crouching ? crouch() : stance(), h, k);
            rate = a.t < 6 ? 0.5f : 0.25f;
            break;
        }
        case St::Launch: {
            float u = smoothstep(0, 26, T);
            p.flip = lerpf(-20, -78, u);
            p.hip.y = lerpf(0.80f, 0.40f, u);
            p.chestLean = -14; p.hipLean = 6; p.headLean = 14;
            p.foot[0] = p.hip + Vec3(0.34f, -0.66f, -0.14f); p.foot[1] = p.hip + Vec3(0.12f, -0.80f, 0.14f);
            p.hand[0] = p.hip + Vec3(0.42f, 0.50f, -0.30f); p.hand[1] = p.hip + Vec3(0.30f, 0.62f, 0.34f);
            p.footFree[0] = p.footFree[1] = 1; p.elbow[0] = p.elbow[1] = 0.8f;
            break;
        }
        case St::Down: {
            float bounce = 0.10f * std::exp(-T * 0.16f) * std::fabs(std::sin(T * 0.22f));
            p.flip = -90;
            p.hip = {0, 0.125f + bounce, 0};
            p.chestLean = p.hipLean = 0; p.headLean = 4; p.hipYaw = 6; p.chestYaw = 8; p.headYaw = 34;
            p.foot[0] = p.hip + Vec3(0.02f, -0.80f - body::kAnkle, -0.13f); p.foot[1] = p.hip + Vec3(0.20f, -0.62f - body::kAnkle, 0.12f);
            p.hand[0] = p.hip + Vec3(-0.04f, 0.42f, -0.46f); p.hand[1] = p.hip + Vec3(-0.04f, 0.10f, 0.40f);
            p.footFree[0] = p.footFree[1] = 0.8f; p.elbow[0] = p.elbow[1] = 1;
            rate = 0.36f;
            break;
        }
        case St::GetUp: {
            Pose mid = crouch();
            mid.flip = -30; mid.hip = {-0.06f, 0.34f, 0}; mid.chestLean = 40;
            mid.hand[1] = {-0.36f, 0.25f, 0.24f};
            float u = T / 26;
            p = u < 0.45f ? lerp(a.entry, mid, smoothstep(0, 0.45f, u)) : lerp(mid, u < 0.8f ? crouch() : stance(), smoothstep(0.45f, 0.85f, u));
            rate = 0.6f;
            break;
        }
        case St::Win: {
            if (i == 0) {   // fist to the sky
                p.hip = {0, 0.93f, 0}; p.hipYaw = 62; p.chestYaw = 66; p.headYaw = 72; p.chestLean = -5; p.headLean = -8; p.hipLean = 0;
                p.hand[1] = {-0.02f, 2.02f, 0.30f}; p.hand[0] = {0.22f, 0.98f, 0.12f}; p.elbow[0] = 1; p.elbow[1] = 0.3f;
                p.foot[0] = {0.20f, 0, -0.04f}; p.foot[1] = {-0.17f, 0, 0.05f}; p.heel[1] = 6;
            } else {        // hand on the hip, a flick of the ponytail
                float n = std::sin(T * 0.07f) * std::exp(-T * 0.012f);
                p.hip = {0.03f, 0.93f, 0}; p.hipYaw = 70; p.chestYaw = 74; p.headYaw = 74 + 46 * n; p.chestLean = -3; p.headLean = -4; p.hipLean = 2;
                p.hand[0] = {0.19f, 1.00f, 0.08f}; p.elbow[0] = 1;
                p.hand[1] = {-0.44f, 1.22f, 0.34f}; p.elbow[1] = 0.7f;
                p.foot[0] = {0.19f, 0, 0.04f}; p.foot[1] = {-0.15f, 0, 0.02f}; p.heel[1] = 0;
            }
            breathe(p, 0.6f);
            rate = 0.10f;
            break;
        }
        case St::Lose:
            p = crouch();
            p.hip = {-0.02f, 0.44f, 0}; p.chestLean = 38; p.headLean = 48;
            p.foot[1] = {-0.42f, 0, 0.12f}; p.heel[1] = 70;
            p.hand[0] = {0.30f, 0.42f, -0.06f}; p.hand[1] = {0.16f, 0.20f, 0.18f};
            rate = 0.08f;
            break;
    }
    a.pose = lerp(a.pose, p, rate);
done:
    float target = a.facing > 0 ? 0.0f : 1.0f;
    a.turn += clampf(target - a.turn, -1.0f / 9, 1.0f / 9);
}

// The computer player: picks an intention every few ticks and holds the matching keys.
unsigned Match::think(int i) {
    Fighter &a = f[i], &b = f[1 - i];
    Brain& m = brain[i];
    const float skill = cpuLevel == 0 ? 0.25f : cpuLevel == 1 ? 0.55f : 0.88f;
    const unsigned fwd = a.facing > 0 ? kRight : kLeft, back = a.facing > 0 ? kLeft : kRight;
    const float dist = std::fabs(b.x - a.x);

    // React to an attack a few ticks after it starts: decide once whether to block it.
    bool danger = (b.st == St::Attack && dist < 1.75f && b.t < moves()[b.move].startup + moves()[b.move].active + 2) ||
                  (shot[1 - i].on && (shot[1 - i].x - a.x) * shot[1 - i].vx < 0 && std::fabs(shot[1 - i].x - a.x) < 1.4f);
    int id = b.st == St::Attack ? b.move * 1000 + (int)(phaseT - b.t) % 1000 : shot[1 - i].on ? 99999 : -1;
    if (danger && id != m.seen) {
        m.seen = id;
        m.react = cpuLevel == 2 ? 3 : cpuLevel == 1 ? 6 : 10;
        m.guard = rnd() < 0.25f + 0.65f * skill;
        bool low = b.st == St::Attack && (moves()[b.move].flags & Low);
        m.guardLow = rnd() < skill ? low : rnd() < 0.5f;
    }
    if (m.react > 0) --m.react;
    if (danger && m.guard && m.react == 0) return back | (m.guardLow ? kDown : 0u);

    // Anti-air.
    if (b.st == St::Jump && b.vy < 1 && dist < 1.25f && a.grounded() && m.wait < 6 && rnd() < skill * 0.16f) {
        m.wait = 24;
        m.hold = 2;
        return m.keys = rnd() < 0.5f ? (kSpecial | fwd) : (kDown | kHP);
    }
    if (a.st == St::Attack && a.hitDone && a.grounded() && a.move < mBlast && rnd() < skill * 0.10f)
        return kSpecial | (rnd() < 0.4f ? fwd : rnd() < 0.5f ? back : 0u);

    if (m.hold > 0) { --m.hold; return m.keys; }
    if (m.wait > 0) { --m.wait; return m.keys & (kLeft | kRight | kDown) & ((a.st == St::Walk || a.st == St::Crouch) ? ~0u : 0u); }

    float r = rnd();
    auto choose = [&](unsigned k, int hold, int wait) { m.keys = k; m.hold = hold; m.wait = wait; return k; };
    const int lull = (int)((1 - skill) * 34 * rnd());
    if (b.st == St::Down || b.st == St::GetUp) return choose(dist > 1.2f ? fwd : r < 0.5f ? back : 0u, 8, 4);
    if (dist > 2.3f) {
        if (r < 0.24f) return choose(kSpecial, 1, 34 + lull);
        if (r < 0.34f) return choose(kUp | fwd, 3, 14);
        if (r < 0.80f) return choose(fwd, 14 + (int)(rnd() * 14), 0);
        return choose(0, 6, lull);
    }
    if (dist > 1.08f) {
        if (r < 0.10f) return choose(kSpecial, 1, 30 + lull);
        if (r < 0.20f) return choose(kSpecial | back, 1, 30 + lull);
        if (r < 0.32f) return choose(kUp | fwd, 3, 18);
        if (r < 0.40f) return choose(kDown | kHK, 2, 22 + lull);
        if (r < 0.50f) return choose(kHK, 2, 24 + lull);
        if (r < 0.62f) return choose(back, 10, 0);
        return choose(fwd, 8 + (int)(rnd() * 8), 0);
    }
    if (r < 0.20f) return choose(kLP, 2, 7 + lull / 2);
    if (r < 0.34f) return choose(kHP, 2, 14 + lull);
    if (r < 0.46f) return choose(kLK, 2, 9 + lull / 2);
    if (r < 0.55f) return choose(kHK, 2, 18 + lull);
    if (r < 0.65f) return choose(kDown | kLK, 2, 8 + lull / 2);
    if (r < 0.75f) return choose(kDown | kHK, 2, 20 + lull);
    if (r < 0.80f) return choose(kSpecial | fwd, 1, 30 + lull);
    if (r < 0.92f) return choose(back, 12, 0);
    return choose(kDown, 8, lull);
}

void Match::advance(unsigned in0, unsigned in1) {
    events.clear();
    ++phaseT;
    for (int i = 0; i < 2; ++i) {
        f[i].flash = std::max(0.0f, f[i].flash - 0.10f);
        if (f[i].st != St::HitStun && f[i].st != St::Launch) f[i].hpShown += clampf(f[i].hp - f[i].hpShown, -9, 9);
        ++comboT[i];
    }
    const bool live = phase == Phase::Fight;
    unsigned in[2] = {in0, in1};
    for (int i = 0; i < 2; ++i)
        if (cpu[i]) in[i] = live ? think(i) : 0;

    for (Fighter& a : f) { a.prevX = a.x; a.prevY = a.y; a.prevTurn = a.turn; a.prevPose = a.pose; }

    if (hitstop > 0) {
        --hitstop;
        // Buttons pressed during the freeze still count.
        for (int i = 0; i < 2; ++i) {
            const unsigned btn[4] = {kLP, kHP, kLK, kHK};
            for (int k = 0; k < 4; ++k) if (live && (in[i] & ~f[i].last & btn[k])) f[i].buffer[k] = 0;
            if (live && (in[i] & ~f[i].last & kSpecial)) f[i].specialBuf = 0;
            f[i].last = f[i].held = live ? in[i] : 0;
        }
        for (auto& p : shot) p.prevX = p.x;
        return;
    }

    for (int i = 0; i < 2; ++i) readInput(i, in[i], live);
    // Alternate who goes first, so neither side wins every simultaneous exchange.
    const int first = phaseT & 1;
    act(first);
    act(1 - first);
    for (int i = 0; i < 2; ++i) physics(i);
    pushApart();
    for (int i = 0; i < 2; ++i) animate(i);
    if (live) {
        attacks(first);
        attacks(1 - first);
        shots();
        if (timer > 0) --timer;
    } else for (auto& p : shot) { p.prevX = p.x; if (p.on) { p.x += p.vx * dt; if (std::fabs(p.x) > kStage + 1.6f) p.on = false; } }

    auto phaseTo = [&](Phase p) { phase = p; phaseT = 0; };
    switch (phase) {
        case Phase::Intro:
            if (phaseT == 20) events.push_back({Ev::Round, round, {}, 1});
            if (phaseT == 100) events.push_back({Ev::Fight, 0, {}, 1});
            if (phaseT >= 118) phaseTo(Phase::Fight);
            break;
        case Phase::Fight:
            if (f[0].hp <= 0 || f[1].hp <= 0) {
                winner = f[0].hp <= 0 && f[1].hp <= 0 ? 2 : f[0].hp <= 0 ? 1 : 0;
                phaseTo(Phase::KO);
            } else if (timer <= 0) {
                winner = std::fabs(f[0].hp - f[1].hp) < 0.5f ? 2 : f[0].hp > f[1].hp ? 0 : 1;
                events.push_back({Ev::TimeUp, 0, {}, 1});
                phaseTo(Phase::KO);
            }
            if (phase == Phase::KO && winner < 2) ++f[winner].wins;
            break;
        case Phase::KO: {
            bool settled = true;
            for (Fighter& a : f) settled = settled && a.grounded() && (a.st == St::Idle || a.st == St::Down || a.st == St::Crouch);
            if (phaseT > 100 && (settled || phaseT > 260)) {
                phaseTo(Phase::RoundEnd);
                for (int i = 0; i < 2; ++i) {
                    if (winner == i) enter(i, St::Win);
                    else if (f[i].hp > 0) enter(i, St::Lose);
                }
                events.push_back({Ev::Win, winner, {}, 1});
                if (winner < 2 && f[winner].hp >= 1000) events.push_back({Ev::Perfect, winner, {}, 1});
            }
            break;
        }
        case Phase::RoundEnd:
            if (phaseT >= 190) {
                bool over = f[0].wins >= 2 || f[1].wins >= 2 || round >= 5;
                if (over) {
                    winner = f[0].wins == f[1].wins ? 2 : f[0].wins > f[1].wins ? 0 : 1;
                    phaseTo(Phase::MatchEnd);
                } else {
                    ++round;
                    newRound();
                }
            }
            break;
        case Phase::MatchEnd: break;
    }
}
