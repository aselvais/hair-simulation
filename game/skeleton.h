// Fighter skeleton: a pose (where hands, feet, hips and head should be) and the
// solver that turns it into bone transforms with two-bone IK.
//
// Pose space: the fighter stands at the origin facing +x, +y is up and +z is her
// right-hand side. Angles are in degrees; a positive yaw turns her to her right.
#pragma once
#include "../src/hair_sim.h"
#include "../src/math3d.h"

struct Pose {
    Vec3 hip{0, 0.86f, 0};
    float hipYaw = 40, hipLean = 4;                      // lean: + forward
    float chestYaw = 50, chestLean = 8, chestTilt = 0;   // tilt: + toward her right
    float headYaw = 18, headLean = 3;
    float flip = 0;   // whole body, around the hips: -90 = flat on her back
    float spin = 0;   // whole body, around the vertical
    Vec3 hand[2] = {{0.39f, 1.28f, -0.08f}, {0.20f, 1.22f, 0.17f}};   // [0] left, [1] right
    Vec3 foot[2] = {{0.27f, 0, -0.12f}, {-0.26f, 0, 0.14f}};          // sole height; ankle is kAnkle above
    float elbow[2] = {0.35f, 0.45f};   // 0 = elbow down, 1 = out to the side
    float footFree[2] = {0, 0};        // 0 = flat on the ground, 1 = extends the shin
    float heel[2] = {0, 22};           // heel lift when flat, degrees
};
constexpr int kPoseFloats = sizeof(Pose) / sizeof(float);

Pose lerp(const Pose& a, const Pose& b, float t);
Pose mirrored(const Pose& p);   // swaps left and right

enum Bone {
    Pelvis, Abdomen, Chest, Neck, Head,
    UpperArmL, UpperArmR, ForearmL, ForearmR, HandL, HandR,
    ThighL, ThighR, ShinL, ShinR, FootL, FootR, kBones
};

// Bone axes: c0 = her left, c1 = up (limbs run along -c1), c2 = front.
struct Skeleton { HeadPose b[kBones]; };

namespace body {
constexpr float kUpperArm = 0.275f, kForearm = 0.255f, kThigh = 0.43f, kShin = 0.42f, kAnkle = 0.095f;
}

// yawDeg turns the fighter around the vertical: 0 faces +x, 180 faces -x.
Skeleton solve(const Pose& p, Vec3 root, float yawDeg);
// Shapes the hair collides with (always the same number, in the same order).
HairBody hairBody(const Skeleton& s);
