// CPU-side triangle meshes: simple primitives, and signed-distance shapes turned into triangles.
#pragma once
#include <functional>
#include <vector>
#include "../src/math3d.h"

struct Material {
    Vec3 color;             // linear
    float metal = 0, rough = 0.5f, glow = 0;   // glow < 0: skyscraper windows
};

struct Vertex { Vec3 p, n, color; float metal, rough, glow; };

struct Mesh {
    std::vector<Vertex> v;
    std::vector<unsigned> idx;

    // Meshes the zero surface of sdf inside [lo, hi] (surface nets, vertices snapped to the surface).
    void addSdf(const std::function<float(Vec3)>& sdf, Vec3 lo, Vec3 hi, float cell, const Material& m);
    void addBox(Vec3 c, Vec3 half, const Material& m, const Mat3& R = {});
    // Tapered cylinder with caps.
    void addTube(Vec3 a, Vec3 b, float ra, float rb, const Material& m, int sides = 20);
    void addSphere(Vec3 c, Vec3 r, const Material& m, int sides = 24);
};
