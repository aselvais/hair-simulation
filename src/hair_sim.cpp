#include "hair_sim.h"

#include <algorithm>
#include <cstdint>
#include <random>

#include "head.h"
#include "parallel.h"

namespace {

inline uint32_t hashU(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352dU;
    x ^= x >> 15; x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}
// Deterministic random in [0,1) so rest shapes stay stable while sliders move.
inline float hashF(uint32_t a, uint32_t b) {
    return (hashU(a * 0x9E3779B9U + hashU(b + 0x51ed270bU)) >> 8) * (1.0f / 16777216.0f);
}

// Which directions (on the unit sphere) carry hair: above a hairline that sits
// high on the forehead and drops to the nape at the back.
inline bool onScalp(Vec3 d) {
    float thr = 0.2f + (d.z > 0 ? 0.62f : 0.75f) * d.z;
    return d.y > thr;
}

inline bool pushSphere(Vec3& q, Vec3 c, float r) {
    Vec3 d = q - c;
    float l2 = dot(d, d);
    if (l2 >= r * r || l2 < 1e-12f) return false;
    q = c + d * (r / std::sqrt(l2));
    return true;
}
inline bool pushEllipsoid(Vec3& q, Vec3 c, Vec3 rad) {
    Vec3 u{(q.x - c.x) / rad.x, (q.y - c.y) / rad.y, (q.z - c.z) / rad.z};
    float l2 = dot(u, u);
    if (l2 >= 1.0f || l2 < 1e-12f) return false;
    float inv = 1.0f / std::sqrt(l2);
    q = {c.x + u.x * inv * rad.x, c.y + u.y * inv * rad.y, c.z + u.z * inv * rad.z};
    return true;
}
inline bool pushCapsule(Vec3& q, Vec3 a, Vec3 b, float r) {
    Vec3 ab = b - a;
    float t = clampf(dot(q - a, ab) / dot(ab, ab), 0.0f, 1.0f);
    return pushSphere(q, a + ab * t, r);
}

// Pushes p out of the mannequin. m is a per-strand margin so strands stack in layers.
inline bool collide(Vec3& p, const HeadPose& H, const HairBody* body, float m) {
    bool hit = false;
    Vec3 q = H.toLocal(p);
    Vec3 mr{m, m, m};
    bool h = pushEllipsoid(q, head::cranC, head::cranR + mr);
    h |= pushSphere(q, head::jawC, head::jawR + m);
    if (h) {
        p = H.toWorld(q);
        hit = true;
    }
    if (body) {
        for (const HairCapsule& c : body->capsules) hit |= pushCapsule(p, c.a, c.b, c.r + m);
        return hit;
    }
    if (p.y < -0.05f) {
        hit |= pushCapsule(p, head::neckA, head::neckB, head::neckR + m);
        hit |= pushEllipsoid(p, head::shC, head::shR + mr);
    }
    return hit;
}

// Rest pose of a ponytail strand: over the scalp to the tie, then out and down in a tail.
// Everything up to the tie is pinned to the head.
void ponytailRest(const HairParams& P, Strand& st, float phase, int K, Vec3* rest) {
    Vec3 d0 = normalize(Vec3(st.root.x / head::cranR.x, st.root.y / head::cranR.y, st.root.z / head::cranR.z));
    Vec3 d1 = normalize(Vec3(P.tie.x / head::cranR.x, P.tie.y / head::cranR.y, P.tie.z / head::cranR.z));
    float om = std::acos(clampf(dot(d0, d1), -0.999f, 0.999f)), so = std::sin(om);
    float scalpLen = om * 0.108f + 0.015f;
    float tail = P.lengthCm * 0.01f * (1.0f - P.lengthVar * st.rLen);
    float Ls = scalpLen + tail;
    float ang = st.rA * 6.2832f, rad = std::sqrt(st.rB);
    float cx = std::cos(ang) * rad, cy = std::sin(ang) * rad;  // place in the tail's cross-section
    const float amp = P.curlRadiusMm * 0.001f, pitch = std::max(P.curlPitchMm * 0.001f, 1e-3f);
    st.pinned = 2;
    for (int i = 0; i < K; ++i) {
        float s = Ls * i / (K - 1);
        if (s <= scalpLen) {
            float u = s / scalpLen;
            Vec3 d = (d0 * std::sin((1 - u) * om) + d1 * std::sin(u * om)) / so;
            Vec3 onHead = head::cranC + mulc(d, head::cranR) * (1.0f + (0.02f + 0.05f * st.rLayer) * smoothstep(0, 0.3f, u));
            Vec3 atTie = P.tie + Vec3(cx, cy, 0) * 0.011f;
            rest[i] = onHead + (atTie - onHead) * smoothstep(0.72f, 1.0f, u);
        } else {
            float a = s - scalpLen;
            // Leaves the tie going up and back, then bends over and hangs.
            const float turn = 0.10f;
            float th = 0.75f - 2.2f * std::min(a / turn, 1.0f) * 0.5f;
            Vec3 mid = Vec3(0, std::sin(0.75f), -std::cos(0.75f)) * 0.5f + Vec3(0, std::sin(th), -std::cos(th)) * 0.5f;
            Vec3 end{0, std::sin(-0.35f), -std::cos(-0.35f)};
            Vec3 c = P.tie + mid * std::min(a, turn) + end * std::max(a - turn, 0.0f);
            float spread = lerpf(0.011f, 0.045f, smoothstep(0.0f, 0.16f, a)) * (1.0f - 0.5f * smoothstep(0.6f, 1.0f, a / tail));
            float w = amp * smoothstep(0.0f, 0.08f, a) * std::sin(6.2832f * a / pitch + phase);
            float j = P.frizz * 0.006f * std::sin(a * (30 + 40 * st.rA) + st.rPhase * 6.2832f);
            rest[i] = c + Vec3(cx * spread + w, cy * spread + 0.4f * w + j, j);
        }
        if (s <= scalpLen + 0.012f && i < K - 4) st.pinned = std::max(2, i + 1);
    }
}

}  // namespace

void HairSim::rebuild(const HairParams& P, float yaw, float pitch) {
    rebuild(P, HeadPose(rotYawPitch(yaw, pitch)));
}

void HairSim::rebuild(const HairParams& P, const HeadPose& pose) {
    N = std::max(1, P.strands);
    K = std::max(4, P.points);
    strands.assign(N, Strand{});

    std::mt19937 rng(1337);
    std::normal_distribution<float> nd(0.0f, 1.0f);
    std::uniform_real_distribution<float> ud(0.0f, 1.0f);
    for (int s = 0; s < N;) {
        Vec3 d = normalize(Vec3(nd(rng), nd(rng), nd(rng)));
        if (!onScalp(d)) continue;
        Strand& st = strands[s++];
        st.root = head::cranC + mulc(d, head::cranR);
        st.n = normalize(Vec3(d.x / head::cranR.x, d.y / head::cranR.y, d.z / head::cranR.z));
        st.rLen = ud(rng); st.rLayer = ud(rng); st.rPhase = ud(rng);
        st.rShade = ud(rng); st.rA = ud(rng); st.rB = ud(rng);
    }

    // Group strands into locks: strands of one lock share wave phase and curl direction.
    int C = std::max(1, std::min(N / 20, 1500));
    clumps.resize(C);
    for (auto& c : clumps) c = {ud(rng) * 6.2832f, ud(rng) * 6.2832f};
    parallelFor(N, [&](int b, int e) {
        for (int s = b; s < e; ++s) {
            int best = 0;
            float bd = 1e9f;
            for (int c = 0; c < C; ++c) {
                Vec3 d = strands[s].root - strands[c].root;
                float l2 = dot(d, d);
                if (l2 < bd) { bd = l2; best = c; }
            }
            strands[s].clump = best;
        }
    });

    size_t total = (size_t)N * K;
    pos.assign(total, Vec3{});
    prev.assign(total, Vec3{});
    restLocal.assign(total, Vec3{});
    d1.assign(total, 0); d2.assign(total, 0); d3.assign(total, 0);
    updateRestShape(P);

    for (size_t i = 0; i < total; ++i) pos[i] = prev[i] = pose.toWorld(restLocal[i]);
    lastH = 0;
}

void HairSim::teleport(const HeadPose& from, const HeadPose& to) {
    for (size_t i = 0; i < pos.size(); ++i) {
        pos[i] = to.toWorld(from.toLocal(pos[i]));
        prev[i] = to.toWorld(from.toLocal(prev[i]));
    }
}

void HairSim::updateRestShape(const HairParams& P) {
    const float L = P.lengthCm * 0.01f;
    const float r0 = P.curlRadiusMm * 0.001f;
    const float pitch = std::max(P.curlPitchMm * 0.001f, 1e-3f);
    const float frizz = P.frizz;
    const bool helix = P.type >= Curly;
    const Vec3 back = normalize(Vec3(0.0f, -0.35f, -1.0f));

    parallelFor(N, [&](int b, int e) {
        for (int s = b; s < e; ++s) {
            Strand& st = strands[s];
            const Clump& cl = clumps[st.clump];
            st.pinned = 2;

            // Root direction: straight out of the scalp when uncombed; combing lays it
            // along the scalp, flowing down and toward the back of the head.
            // A centre parting sends each half of the head toward its own side.
            Vec3 flow = Vec3(st.root.x >= 0 ? 0.8f : -0.8f, -0.6f, 0.0f) + back * (0.8f + P.sweep);
            flow -= st.n * dot(st.n, flow);
            flow = length(flow) > 1e-4f ? normalize(flow) : back;
            float comb = clampf(P.comb, 0.0f, 1.0f);
            Vec3 A = normalize(st.n * (1.0f - 0.8f * comb) + flow * comb);
            Vec3 ref = std::fabs(A.y) < 0.9f ? Vec3(0, 1, 0) : Vec3(1, 0, 0);
            Vec3 U0 = normalize(cross(ref, A)), V0 = cross(A, U0);
            float ca = std::cos(cl.angle), sa = std::sin(cl.angle);
            Vec3 U = U0 * ca + V0 * sa, V = V0 * ca - U0 * sa;

            float Ls = L * (1.0f - P.lengthVar * st.rLen);
            float r = r0 * (1.0f + frizz * (st.rA - 0.5f));
            float phase = cl.phase + frizz * (st.rPhase - 0.5f) * 6.2832f;
            float f1 = 25.0f + 50.0f * st.rA, f2 = 25.0f + 50.0f * st.rB;
            float p1 = st.rPhase * 6.2832f, p2 = st.rShade * 6.2832f;
            // A helix of radius r and pitch p advances p / sqrt((2 pi r)^2 + p^2) per unit of hair.
            float circ = 6.2832f * r;
            float axialRate = helix ? pitch / std::sqrt(circ * circ + pitch * pitch) : 0.96f;

            Vec3* rest = &restLocal[(size_t)s * K];
            if (P.ponytail) ponytailRest(P, st, phase, K, rest);
            for (int i = 0; i < K && !P.ponytail; ++i) {
                float arc = Ls * i / (K - 1);
                float ax = arc * axialRate;
                Vec3 off{};
                if (i > 1) {
                    float th = 6.2832f * ax / pitch + phase;
                    if (helix)
                        off = U * (r * std::cos(th)) + V * (r * std::sin(th));
                    else
                        off = U * (r * std::sin(th)) + V * (0.35f * r * std::sin(th * 0.61f + 1.7f));
                    off += (U * std::sin(arc * f1 + p1) + V * std::sin(arc * f2 + p2)) * (frizz * 0.006f);
                    Vec3 jit{hashF(s, i * 3) - 0.5f, hashF(s, i * 3 + 1) - 0.5f, hashF(s, i * 3 + 2) - 0.5f};
                    off += jit * (frizz * 0.005f);
                    off *= smoothstep(0.0f, 0.03f, arc);
                }
                rest[i] = st.root + A * ax + off;
            }
            float* a1 = &d1[(size_t)s * K];
            float* a2 = &d2[(size_t)s * K];
            float* a3 = &d3[(size_t)s * K];
            for (int i = 0; i < K; ++i) {
                a1[i] = i >= 1 ? length(rest[i] - rest[i - 1]) : 0.0f;
                a2[i] = i >= 2 ? length(rest[i] - rest[i - 2]) : 0.0f;
                a3[i] = i >= 3 ? length(rest[i] - rest[i - 3]) : 0.0f;
            }
        }
    });
}

void HairSim::buildGrid(float h) {
    syncSubstep(h);
    Vec3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
    for (const Vec3& p : pos) {
        lo.x = std::min(lo.x, p.x); lo.y = std::min(lo.y, p.y); lo.z = std::min(lo.z, p.z);
        hi.x = std::max(hi.x, p.x); hi.y = std::max(hi.y, p.y); hi.z = std::max(hi.z, p.z);
    }
    Vec3 ext = hi - lo;
    float maxExt = std::max(ext.x, std::max(ext.y, ext.z));
    cell = std::max(maxExt / (G - 6), 0.004f);
    Vec3 center = (lo + hi) * 0.5f;
    float half = cell * G * 0.5f;
    gridMin = center - Vec3(half, half, half);

    size_t cells = (size_t)G * G * G;
    rho.assign(cells, 0.0f);
    mom.assign(cells, Vec3{});
    const float invCell = 1.0f / cell, invH = 1.0f / h;
    for (int s = 0; s < N; ++s) {
        for (int i = 1; i < K; ++i) {
            size_t idx = (size_t)s * K + i;
            Vec3 g = (pos[idx] - gridMin) * invCell;
            int ix = (int)g.x, iy = (int)g.y, iz = (int)g.z;
            if (ix < 0 || iy < 0 || iz < 0 || ix >= G - 1 || iy >= G - 1 || iz >= G - 1) continue;
            float fx = g.x - ix, fy = g.y - iy, fz = g.z - iz;
            float w = d1[idx];
            Vec3 v = (pos[idx] - prev[idx]) * invH;
            for (int c = 0; c < 8; ++c) {
                int ox = c & 1, oy = (c >> 1) & 1, oz = c >> 2;
                float wt = w * (ox ? fx : 1 - fx) * (oy ? fy : 1 - fy) * (oz ? fz : 1 - fz);
                size_t n = ((size_t)(iz + oz) * G + (iy + oy)) * G + (ix + ox);
                rho[n] += wt;
                mom[n] += v * wt;
            }
        }
    }
    // Hair length per volume (1/m^2), scaled to stay well inside half-float range.
    sigma.resize(cells);
    float k = 1e-3f / (cell * cell * cell);
    double sum = 0, sum2 = 0;
    for (size_t i = 0; i < cells; ++i) {
        sigma[i] = std::min(rho[i] * k, 60000.0f);
        sum += rho[i];
        sum2 += (double)rho[i] * rho[i];
    }
    rhoRef = sum > 0 ? (float)(sum2 / sum) : 1.0f;
}

void HairSim::applyGrid(int s, const HairParams& P, float h, float dt) {
    const float fr = clampf(P.cohesion, 0.0f, 1.0f) * 0.5f;
    const float volK = P.volume * 0.2f;
    if (fr <= 0 && volK <= 0) return;
    const float invCell = 1.0f / cell, invH = 1.0f / h;
    Vec3* x = &pos[(size_t)s * K];
    Vec3* xp = &prev[(size_t)s * K];
    for (int i = strands[s].pinned; i < K; ++i) {
        Vec3 g = (x[i] - gridMin) * invCell;
        int ix = (int)g.x, iy = (int)g.y, iz = (int)g.z;
        if (ix < 1 || iy < 1 || iz < 1 || ix >= G - 2 || iy >= G - 2 || iz >= G - 2) continue;
        float fx = g.x - ix, fy = g.y - iy, fz = g.z - iz;
        Vec3 v = (x[i] - xp[i]) * invH;

        float rsum = 0;
        Vec3 msum{};
        for (int c = 0; c < 8; ++c) {
            int ox = c & 1, oy = (c >> 1) & 1, oz = c >> 2;
            float wt = (ox ? fx : 1 - fx) * (oy ? fy : 1 - fy) * (oz ? fz : 1 - fz);
            size_t n = ((size_t)(iz + oz) * G + (iy + oy)) * G + (ix + ox);
            rsum += rho[n] * wt;
            msum += mom[n] * wt;
        }
        if (rsum > 1e-9f) v += (msum / rsum - v) * fr;

        if (volK > 0) {
            int nx = ix + (fx > 0.5f), ny = iy + (fy > 0.5f), nz = iz + (fz > 0.5f);
            auto at = [&](int a, int b, int c) { return rho[((size_t)c * G + b) * G + a]; };
            Vec3 grad{at(nx + 1, ny, nz) - at(nx - 1, ny, nz), at(nx, ny + 1, nz) - at(nx, ny - 1, nz),
                      at(nx, ny, nz + 1) - at(nx, ny, nz - 1)};
            // Relative to the typical density, so the push does not depend on the strand
            // count and fades out for stray strands instead of blowing them away.
            grad = grad * (0.5f * invCell / (rhoRef + 1e-9f));
            float gl = length(grad);
            if (gl > 60.0f) grad *= 60.0f / gl;
            v -= grad * (volK * dt);
        }
        xp[i] = x[i] - v * h;
    }
}

void HairSim::substep(int s, const HairParams& P, const HeadPose& H, const HairBody* body, float h, float t) {
    Vec3* x = &pos[(size_t)s * K];
    Vec3* xp = &prev[(size_t)s * K];
    const Vec3* rest = &restLocal[(size_t)s * K];
    const float* a1 = &d1[(size_t)s * K];
    const float* a2 = &d2[(size_t)s * K];
    const float* a3 = &d3[(size_t)s * K];
    const Strand& st = strands[s];
    const float margin = 0.0015f + 0.004f * st.rLayer;

    // The first particles (two, unless the hair is tied) are pinned to the scalp; they set the root direction.
    const int F = st.pinned;
    for (int i = 0; i < F; ++i) x[i] = xp[i] = H.toWorld(rest[i]);

    const float invH = 1.0f / h;
    const Vec3 grav{0.0f, -P.gravity, 0.0f};
    const float wa = P.windDirDeg * 0.0174533f;
    const Vec3 wdir{std::sin(wa), 0.0f, std::cos(wa)};
    const Vec3 wside{wdir.z, 0.35f, -wdir.x};
    const bool windy = P.windSpeed > 1e-3f;
    const float drag = P.airDrag;

    for (int i = F; i < K; ++i) {
        Vec3 v = (x[i] - xp[i]) * invH;
        Vec3 air{};
        if (windy) {
            // Cheap travelling gusts: a few sines over space and time.
            float ph = dot(x[i], wdir) * 9.0f - t * 6.0f;
            float n1 = std::sin(ph + x[i].y * 5.0f) * std::sin(x[i].x * 7.0f + x[i].z * 4.0f + t * 2.3f);
            float n2 = std::sin(ph * 0.63f + x[i].y * 11.0f + t * 3.1f);
            air = wdir * (P.windSpeed * (1.0f + P.turbulence * (0.6f * n1 + 0.4f * std::sin(t * 1.3f)))) +
                  wside * (P.windSpeed * P.turbulence * 0.5f * n2);
        }
        Vec3 a = grav + (air - v) * drag;
        v += a * h;
        float sp2 = dot(v, v);
        if (sp2 > 400.0f) v *= 20.0f / std::sqrt(sp2);
        xp[i] = x[i];
        x[i] += v * h;
    }

    auto solve = [&](int a, int b, float restLen, float k) {
        Vec3 d = x[b] - x[a];
        float l = length(d);
        if (l < 1e-9f) return;
        float c = (l - restLen) / l * k;
        if (a < F) {
            x[b] -= d * c;
        } else {
            x[a] += d * (c * 0.5f);
            x[b] -= d * (c * 0.5f);
        }
    };

    // Squared so the low end of the slider gives genuinely limp hair.
    const float stiff = clampf(P.stiffness, 0.0f, 1.0f);
    const float kb2 = stiff * stiff * 0.7f;
    const float kb3 = stiff * stiff * 0.5f;
    const float hold = clampf(P.hold, 0.0f, 1.0f);
    const float holdK = hold * hold * 0.3f;
    const float invReach = 1.0f / (0.02f + 0.5f * hold * hold * hold);
    for (int it = 0; it < P.iterations; ++it) {
        for (int i = F; i < K; ++i) solve(i - 1, i, a1[i], 1.0f);
        if (kb2 > 0) {
            for (int i = F; i < K; ++i) solve(i - 2, i, a2[i], kb2);
            for (int i = std::max(F, 3); i < K; ++i) solve(i - 3, i, a3[i], kb3);
        }
        if (hold > 0) {
            for (int i = F; i < K; ++i) {
                // Low hold only styles the first centimetres; high hold freezes the whole strand.
                float w = holdK * std::exp(-length(rest[i] - rest[F - 2]) * invReach);
                x[i] += (H.toWorld(rest[i]) - x[i]) * w;
            }
        }
        for (int i = F; i < K; ++i) collide(x[i], H, body, margin);
    }

    // Final passes on segment length only, so hair barely stretches. (Snapping each
    // particle onto its parent instead would be exact, but it pumps energy into the strand.)
    for (int pass = 0; pass < 2; ++pass)
        for (int i = F; i < K; ++i) solve(i - 1, i, a1[i], 1.0f);
    for (int i = F; i < K; ++i)
        if (collide(x[i], H, body, margin)) xp[i] += (x[i] - xp[i]) * 0.25f;  // friction on the skin
}

// Velocity is implicit in (pos - prev); keep it consistent if the substep size changed.
void HairSim::syncSubstep(float h) {
    if (lastH > 0 && std::fabs(lastH - h) > 1e-9f) {
        float k = h / lastH;
        for (size_t i = 0; i < pos.size(); ++i) prev[i] = pos[i] - (pos[i] - prev[i]) * k;
    }
    lastH = h;
}

void HairSim::step(const HairParams& P, float dt, float yaw0, float pitch0, float yaw1, float pitch1) {
    buildGrid(dt / std::max(1, P.substeps));
    simulate(P, dt, yaw0, pitch0, yaw1, pitch1, 0, N, true);
}

void HairSim::simulate(const HairParams& P, float dt, float yaw0, float pitch0, float yaw1, float pitch1,
                       int first, int last, bool useGrid) {
    const int S = std::max(1, P.substeps);
    std::vector<HairBody> poses(S);
    for (int s = 0; s < S; ++s) {
        float a = (s + 1.0f) / S;
        poses[s].head = HeadPose(rotYawPitch(lerpf(yaw0, yaw1, a), lerpf(pitch0, pitch1, a)));
    }
    run(P, dt, poses, true, first, last, useGrid);
}

void HairSim::step(const HairParams& P, float dt, const HairBody& from, const HairBody& to) {
    const int S = std::max(1, P.substeps);
    buildGrid(dt / S);
    std::vector<HairBody> poses(S, to);
    for (int s = 0; s < S - 1; ++s) {
        float a = (s + 1.0f) / S;
        auto mix = [a](Vec3 u, Vec3 v) { return u + (v - u) * a; };
        HairBody& b = poses[s];
        // Blend the axes and square them up again; fine for the small turn within one step.
        b.head.R.c1 = normalize(mix(from.head.R.c1, to.head.R.c1));
        b.head.R.c0 = normalize(cross(b.head.R.c1, mix(from.head.R.c2, to.head.R.c2)));
        b.head.R.c2 = cross(b.head.R.c0, b.head.R.c1);
        b.head.t = mix(from.head.t, to.head.t);
        for (size_t i = 0; i < b.capsules.size(); ++i) {
            b.capsules[i].a = mix(from.capsules[i].a, to.capsules[i].a);
            b.capsules[i].b = mix(from.capsules[i].b, to.capsules[i].b);
        }
    }
    run(P, dt, poses, false, 0, N, true);
}

void HairSim::run(const HairParams& P, float dt, const std::vector<HairBody>& poses, bool mannequin, int first,
                  int last, bool useGrid) {
    const int S = (int)poses.size();
    const float h = dt / S;
    syncSubstep(h);
    const float t0 = time;
    parallelFor(last - first, [&](int b, int e) {
        for (int s = first + b; s < first + e; ++s) {
            if (useGrid) applyGrid(s, P, h, dt);
            for (int k = 0; k < S; ++k)
                substep(s, P, poses[k].head, mannequin ? nullptr : &poses[k], h, t0 + k * h);
        }
    });
    time += dt;
}
