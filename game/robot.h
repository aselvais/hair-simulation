// The two robot fighters: sculpted from signed-distance shapes, one mesh per bone.
#pragma once
#include "../src/hair_sim.h"
#include "mesh.h"
#include "skeleton.h"

struct RobotDesign {
    const char* name;
    Material shell, trim, frame, face, light;
    Vec3 hairColor;      // linear
    Vec3 energy;         // colour of her glow, sparks and projectile
    float hairShine;
    HairParams hair;
    bool angular;        // sharp plates and head fins instead of rounded ones
};

const RobotDesign& robotDesign(int which);   // 0 = KAGURA, 1 = VOLTA
// Limb meshes are built for her left side; the renderer mirrors them (x -> -x) for the right.
// index: Bone (only the left member of each pair is filled). openHand is the alternative HandL.
struct RobotMeshes { Mesh bone[kBones]; Mesh openHand; };
RobotMeshes buildRobot(const RobotDesign& d);
