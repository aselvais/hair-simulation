// C entry points for the browser build: the page's JavaScript drives the same
// HairSim class the native app uses. Compiled to WebAssembly by `make web`.
#include <emscripten/emscripten.h>

#include "../src/hair_sim.h"

namespace {
HairSim sim;
HairParams P;
// Settings, written by the page before each call. Order must match PARAM_ORDER in the page.
float params[20];
// gridMin.xyz, cell size, typical density (read after hs_build_grid, written by workers).
float gridInfo[5];
std::vector<float> shade;  // per-strand random used for colour variation

void readParams() {
    int i = 0;
    P.type = (int)params[i++];
    P.lengthCm = params[i++]; P.lengthVar = params[i++];
    P.curlRadiusMm = params[i++]; P.curlPitchMm = params[i++];
    P.frizz = params[i++]; P.comb = params[i++];
    P.strands = (int)params[i++]; P.points = (int)params[i++];
    P.gravity = params[i++]; P.stiffness = params[i++]; P.hold = params[i++];
    P.airDrag = params[i++]; P.cohesion = params[i++]; P.volume = params[i++];
    P.windSpeed = params[i++]; P.windDirDeg = params[i++]; P.turbulence = params[i++];
    P.substeps = (int)params[i++];
}
}  // namespace

extern "C" {

EMSCRIPTEN_KEEPALIVE float* hs_params() { return params; }
EMSCRIPTEN_KEEPALIVE float* hs_grid_info() { return gridInfo; }
EMSCRIPTEN_KEEPALIVE int hs_grid_size() { return HairSim::G; }
EMSCRIPTEN_KEEPALIVE int hs_strands() { return sim.N; }
EMSCRIPTEN_KEEPALIVE int hs_points() { return sim.K; }
EMSCRIPTEN_KEEPALIVE float* hs_pos() { return &sim.pos[0].x; }
EMSCRIPTEN_KEEPALIVE float* hs_prev() { return &sim.prev[0].x; }
EMSCRIPTEN_KEEPALIVE float* hs_shade() { return shade.data(); }
EMSCRIPTEN_KEEPALIVE float* hs_sigma() { return sim.sigma.data(); }
EMSCRIPTEN_KEEPALIVE float* hs_rho() { return sim.rho.data(); }
EMSCRIPTEN_KEEPALIVE float* hs_mom() { return &sim.mom[0].x; }

EMSCRIPTEN_KEEPALIVE void hs_rebuild(float yaw, float pitch) {
    readParams();
    sim.rebuild(P, yaw, pitch);
    shade.resize(sim.N);
    for (int s = 0; s < sim.N; ++s) shade[s] = sim.strands[s].rShade;
    // Make sure the grid arrays exist even before the first hs_build_grid.
    size_t cells = (size_t)HairSim::G * HairSim::G * HairSim::G;
    sim.rho.assign(cells, 0.0f);
    sim.mom.assign(cells, Vec3{});
    sim.sigma.assign(cells, 0.0f);
}

EMSCRIPTEN_KEEPALIVE void hs_update_rest() {
    readParams();
    sim.updateRestShape(P);
}

EMSCRIPTEN_KEEPALIVE void hs_build_grid(float dt) {
    readParams();
    sim.buildGrid(dt / (P.substeps > 0 ? P.substeps : 1));
    gridInfo[0] = sim.gridMin.x; gridInfo[1] = sim.gridMin.y; gridInfo[2] = sim.gridMin.z;
    gridInfo[3] = sim.cell; gridInfo[4] = sim.rhoRef;
}

// Simulates strands [first, last). With useGrid, expects rho / mom / gridInfo to hold a grid
// (built here by hs_build_grid, or copied in from the instance that built it).
EMSCRIPTEN_KEEPALIVE void hs_simulate(float dt, float yaw0, float pitch0, float yaw1, float pitch1, int first,
                                      int last, int useGrid) {
    readParams();
    sim.gridMin = {gridInfo[0], gridInfo[1], gridInfo[2]};
    sim.cell = gridInfo[3];
    sim.rhoRef = gridInfo[4];
    sim.simulate(P, dt, yaw0, pitch0, yaw1, pitch1, first, last, useGrid != 0);
}

}  // extern "C"
