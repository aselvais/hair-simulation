// OpenGL 4.1 renderer: mannequin, hair ribbons with Kajiya-Kay style shading,
// and soft self-shadowing ray-marched through the simulation's density grid.
#pragma once
#include <vector>
#include "hair_sim.h"
#include "math3d.h"

struct RenderSettings {
    Vec3 hairColor{0.10f, 0.055f, 0.03f};  // linear RGB
    float thicknessMm = 0.6f;
    float shine = 0.6f;
};

struct Camera {
    float yaw = 0.55f, pitch = 0.12f, dist = 1.05f;
    Vec3 target{0.0f, -0.09f, 0.0f};
    Vec3 eye() const {
        return target + Vec3(std::cos(pitch) * std::sin(yaw), std::sin(pitch), std::cos(pitch) * std::cos(yaw)) * dist;
    }
};

class Renderer {
public:
    bool init();
    // viewShift moves the picture sideways (in NDC) to make room for the panel.
    void draw(const HairSim& sim, const RenderSettings& rs, const Camera& cam, const Mat3& headRot,
              int pxW, int pxH, float viewShift);

private:
    static constexpr int kSub = 3;  // spline subdivisions per simulated segment

    unsigned bgProg = 0, meshProg = 0, hairProg = 0;
    unsigned sphereVao = 0, cylVao = 0, hairVao = 0, emptyVao = 0;
    unsigned hairDynVbo = 0, hairInfoVbo = 0, densityTex = 0;
    int sphereIndexCount = 0, cylIndexCount = 0;
    int curN = 0, curK = 0;
    std::vector<float> hairVerts;

    void updateHairBuffers(const HairSim& sim);
    void drawMesh(unsigned vao, int indexCount, Vec3 x, Vec3 y, Vec3 z, Vec3 t, Vec3 invScale, Vec3 color,
                  float spec);
    void drawEllipsoid(const Mat3& R, bool withHead, Vec3 c, Vec3 rad, Vec3 color, float spec = 0.15f);
};
