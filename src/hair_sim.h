// Strand-based hair simulation.
//
// Every strand is a chain of particles. Each step:
//   1. Hair-hair interaction on a voxel grid: strands share velocity with their
//      neighbours (cohesion) and are pushed away from dense regions (volume).
//   2. Verlet integration with gravity and wind drag.
//   3. Position-based constraints: segment length (hair does not stretch),
//      bending/curl springs that remember the strand's rest shape, and an
//      optional pull toward the styled pose ("hold").
//   4. Collision with the head, neck and shoulders.
#pragma once
#include <vector>
#include "head.h"
#include "math3d.h"

enum HairType { Straight = 0, Wavy = 1, Curly = 2, Coily = 3 };

struct HairParams {
    // Shape
    int type = Wavy;
    float lengthCm = 30.0f;
    float lengthVar = 0.25f;     // 0..1, how much shorter the shortest strands are
    float curlRadiusMm = 9.0f;   // wave amplitude / curl radius
    float curlPitchMm = 75.0f;   // distance between waves / curl turns
    float frizz = 0.25f;         // per-strand irregularity
    float comb = 0.8f;           // 0 = roots stick straight out, 1 = combed flat down and back
    float sweep = 0.0f;          // extra pull toward the back of the head, keeps long hair off the front
    int strands = 6000;
    int points = 18;             // particles per strand
    bool ponytail = false;       // gather the hair at `tie`; lengthCm is then the tail length
    Vec3 tie{0.0f, 0.085f, -0.125f};  // head-local

    // Physics
    float gravity = 9.81f;       // m/s^2, downward
    float stiffness = 0.60f;     // 0..1 resistance to bending / curl spring strength
    float hold = 0.25f;          // 0..1 pull toward the styled rest pose (roots first)
    float airDrag = 1.5f;        // 1/s
    float cohesion = 0.25f;      // 0..1 hair-hair friction
    float volume = 0.35f;        // 0..1 hair-hair repulsion
    int substeps = 4;
    int iterations = 2;

    // Wind
    float windSpeed = 0.0f;      // m/s
    float windDirDeg = 90.0f;    // 0 = blowing toward the face side (+z), 90 = toward +x
    float turbulence = 0.5f;     // 0..1
};

// Where the head is: world = R * local + t.
struct HeadPose {
    Mat3 R;
    Vec3 t;
    HeadPose() = default;
    HeadPose(const Mat3& r, Vec3 t_) : R(r), t(t_) {}
    explicit HeadPose(const Mat3& r) : R(r), t(head::pivot - r * head::pivot) {}  // mannequin: turns on its neck
    Vec3 toWorld(Vec3 l) const { return R * l + t; }
    Vec3 toLocal(Vec3 w) const { return R.tmul(w - t); }
};

struct HairCapsule { Vec3 a, b; float r; };

// A moving character: a free head plus capsules (world space) the hair must stay out of.
// Replaces the mannequin's fixed neck and shoulders.
struct HairBody {
    HeadPose head;
    std::vector<HairCapsule> capsules;
};

struct Strand {
    Vec3 root;      // on the scalp, head-local
    Vec3 n;         // scalp normal
    int clump = 0;
    int pinned = 2; // how many particles are fixed to the head, counted from the root
    float rLen = 0, rLayer = 0, rPhase = 0, rShade = 0, rA = 0, rB = 0;  // per-strand randoms
};

class HairSim {
public:
    static constexpr int G = 48;  // voxel grid resolution

    int N = 0;  // strands
    int K = 0;  // particles per strand
    std::vector<Strand> strands;
    std::vector<Vec3> pos, prev;   // world space, N*K
    std::vector<Vec3> restLocal;   // styled rest pose, head-local

    // Voxel grid (rebuilt every step). sigma is hair length per volume, scaled by 1e-3.
    std::vector<float> sigma;
    Vec3 gridMin;
    float cell = 0.01f;

    // (Re)creates the strands. Needed when strand or particle counts change.
    void rebuild(const HairParams& p, float yaw, float pitch);
    // Recomputes rest shapes only; the live hair then grows / curls into them.
    void updateRestShape(const HairParams& p);
    // Advances by dt while the head rotates from (yaw0, pitch0) to (yaw1, pitch1).
    void step(const HairParams& p, float dt, float yaw0, float pitch0, float yaw1, float pitch1);

    // Same, for hair worn by a moving character. Both bodies must list the same capsules.
    void rebuild(const HairParams& p, const HeadPose& pose);
    void step(const HairParams& p, float dt, const HairBody& from, const HairBody& to);
    // Carries the hair along rigidly, for when a character jumps to a new place.
    void teleport(const HeadPose& from, const HeadPose& to);

    // The two halves of step(), exposed so the web build can spread strands over several
    // workers: one instance builds the grid, each worker simulates its own range of strands.
    void buildGrid(float h);  // h = dt / substeps
    void simulate(const HairParams& p, float dt, float yaw0, float pitch0, float yaw1, float pitch1,
                  int first, int last, bool useGrid);
    std::vector<float> rho;   // meters of hair per grid node
    std::vector<Vec3> mom;    // momentum per grid node
    float rhoRef = 1;         // typical density inside the hair volume

private:
    struct Clump { float phase, angle; };
    std::vector<Clump> clumps;
    std::vector<float> d1, d2, d3;  // rest distances to the 1st, 2nd, 3rd previous particle
    float lastH = 0;
    float time = 0;

    void syncSubstep(float h);
    void applyGrid(int strand, const HairParams& p, float h, float dt);
    // body == nullptr means the mannequin.
    void substep(int strand, const HairParams& p, const HeadPose& H, const HairBody* body, float h, float t);
    void run(const HairParams& p, float dt, const std::vector<HairBody>& poses, bool mannequin, int first, int last,
             bool useGrid);
};
