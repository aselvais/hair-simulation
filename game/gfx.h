// OpenGL 4.1 renderer for the fight: HDR with bloom, one shadow map, a planar
// reflection for the wet floor, robots, simulated hair, and particles.
#pragma once
#include <vector>
#include "../src/hair_sim.h"
#include "robot.h"

struct View {
    Vec3 eye, target;
    float fov = 0.56f;    // vertical, radians
    float shiftX = 0, shiftY = 0;   // screen shake, NDC
};

struct RobotView {
    Skeleton skel;
    const HairSim* hair = nullptr;
    bool openHands = false;
    float flash = 0;      // hit flash
    float power = 1;      // brightness of her lights
};

struct Light { Vec3 pos, color; };

// kind: 0 soft glow, 1 spark / streak, 2 petal, 3 shock ring, 4 energy ball, 5 smoke (not additive)
struct Sprite { Vec3 pos, axis; float w, h; Vec3 color; float alpha; int kind; float seed; };

struct Scene {
    View view;
    RobotView robot[2];
    std::vector<Light> lights;    // the first four are used
    std::vector<Sprite> sprites;
    float time = 0;
    float dim = 0;                // darkens the picture behind menus
    float white = 0;              // full-screen flash
};

class Gfx {
public:
    bool init();
    void setRobot(int i, const RobotDesign& d, const RobotMeshes& m);
    void setStage(const Mesh& m);
    float hairWidth = 0.0013f;   // metres; wider when there are fewer strands
    int maxHeight = 1260;   // internal resolution limit, pixels
    // Renders into the window's framebuffer.
    void draw(const Scene& s, int pxW, int pxH);

private:
    struct Gpu { unsigned vao = 0; int count = 0; };
    struct Hair {
        unsigned vao = 0, dyn = 0, info = 0, density = 0;
        int N = 0, K = 0;
        std::vector<float> verts;
        Vec3 color; float shine = 0.6f;
    } hair[2];
    static constexpr int kSub = 2, kShadow = 2048, kBloom = 6;

    unsigned skyProg = 0, meshProg = 0, floorProg = 0, hairProg = 0, spriteProg = 0, depthProg = 0, hairDepthProg = 0;
    unsigned downProg = 0, upProg = 0, finalProg = 0;
    unsigned emptyVao = 0, spriteVao = 0, spriteVbo = 0;
    unsigned shadowTex = 0, shadowFbo = 0;
    unsigned msFbo = 0, msColor = 0, msDepth = 0, hdrFbo = 0, hdrTex = 0, reflFbo = 0, reflTex = 0, reflDepth = 0;
    unsigned bloomTex[kBloom] = {}, bloomFbo[kBloom] = {};
    int W = 0, H = 0, bw[kBloom] = {}, bh[kBloom] = {};
    Gpu parts[2][kBones], openHand[2], stage;

    static Gpu upload(const Mesh& m);
    void resize(int w, int h);
    void uploadHair(Hair& h, const HairSim& sim);
    void frameUniforms(unsigned prog, const Scene& s, const Mat4& vp, Vec3 eye, const Mat4& lightVP, float clip);
    void drawRobot(unsigned prog, int i, const RobotView& r);
    void drawHair(unsigned prog, int i, const RobotView& r, float pxScale, bool cheap);
    void drawSolids(const Scene& s, const Mat4& vp, Vec3 eye, const Mat4& lightVP, bool mirror, float pxScale);
};
