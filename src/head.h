// The mannequin: a handful of simple shapes used both for drawing and for
// hair collisions, so what you see is exactly what the hair collides with.
// Units are meters. +y is up, +z is the direction the face looks.
#pragma once
#include "math3d.h"

namespace head {
// The head turns and nods around this point (top of the neck).
const Vec3 pivot{0.0f, -0.13f, -0.01f};

// Shapes that move with the head.
const Vec3 cranC{0.0f, 0.0f, 0.0f};
const Vec3 cranR{0.09f, 0.115f, 0.105f};
const Vec3 jawC{0.0f, -0.062f, 0.016f};
const float jawR = 0.071f;

// Shapes that stay still.
const Vec3 neckA{0.0f, -0.09f, -0.012f};
const Vec3 neckB{0.0f, -0.24f, -0.02f};
const float neckR = 0.046f;
const Vec3 shC{0.0f, -0.285f, -0.02f};
const Vec3 shR{0.21f, 0.07f, 0.11f};

inline Vec3 toWorld(const Mat3& R, Vec3 local) { return pivot + R * (local - pivot); }
inline Vec3 toLocal(const Mat3& R, Vec3 world) { return pivot + R.tmul(world - pivot); }
}  // namespace head
