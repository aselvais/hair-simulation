#include "mesh.h"

#include "../src/parallel.h"

void Mesh::addSdf(const std::function<float(Vec3)>& f, Vec3 lo, Vec3 hi, float cell, const Material& m) {
#ifdef __EMSCRIPTEN__
    cell *= 1.8f;   // a third of the triangles: browsers and phones draw them much more slowly
#endif
    const int nx = (int)((hi.x - lo.x) / cell) + 2, ny = (int)((hi.y - lo.y) / cell) + 2,
              nz = (int)((hi.z - lo.z) / cell) + 2;
    auto at = [&](int x, int y, int z) { return lo + Vec3((float)x, (float)y, (float)z) * cell; };
    auto id = [&](int x, int y, int z) { return ((size_t)z * ny + y) * nx + x; };
    std::vector<float> d((size_t)nx * ny * nz, 1.0f);
    // Sample in blocks, skipping those the surface cannot reach.
    const int B = 8, bx = (nx + B - 1) / B, by = (ny + B - 1) / B, bz = (nz + B - 1) / B;
    std::atomic<int> next{0};
    auto work = [&] {
        for (int b; (b = next++) < bx * by * bz;) {
            int X = b % bx * B, Y = b / bx % by * B, Z = b / bx / by * B;
            float c = f(at(X, Y, Z) + Vec3(1, 1, 1) * (cell * 3.5f));
            bool skip = std::fabs(c) > cell * 6.1f * 2.0f;
            for (int z = Z; z < std::min(Z + B, nz); ++z)
                for (int y = Y; y < std::min(Y + B, ny); ++y)
                    for (int x = X; x < std::min(X + B, nx); ++x) d[id(x, y, z)] = skip ? c : f(at(x, y, z));
        }
    };
    parallelRun(work);

    std::vector<int> cellVert((size_t)nx * ny * nz, -1);
    const size_t first = v.size();
    for (int z = 0; z < nz - 1; ++z)
        for (int y = 0; y < ny - 1; ++y)
            for (int x = 0; x < nx - 1; ++x) {
                float c[8];
                int mask = 0;
                for (int i = 0; i < 8; ++i) {
                    c[i] = d[id(x + (i & 1), y + (i >> 1 & 1), z + (i >> 2))];
                    if (c[i] < 0) mask |= 1 << i;
                }
                if (mask == 0 || mask == 255) continue;
                Vec3 sum;
                int n = 0;
                for (int i = 0; i < 8; ++i)
                    for (int ax = 1; ax < 8; ax <<= 1) {
                        int j = i | ax;
                        if (j == i || (c[i] < 0) == (c[j] < 0)) continue;
                        float t = c[i] / (c[i] - c[j]);
                        Vec3 a((float)(i & 1), (float)(i >> 1 & 1), (float)(i >> 2)), b((float)(j & 1), (float)(j >> 1 & 1), (float)(j >> 2));
                        sum += a + (b - a) * t;
                        ++n;
                    }
                cellVert[id(x, y, z)] = (int)v.size();
                v.push_back({at(x, y, z) + sum * (cell / n), {}, m.color, m.metal, m.rough, m.glow});
            }
    parallelFor((int)(v.size() - first), [&](int b, int e) {
        const float h = cell * 0.35f;
        for (int i = b; i < e; ++i) {
            Vertex& q = v[first + i];
            const Vec3 start = q.p;
            for (int it = 0; it < 3; ++it) {
                Vec3 g{f(q.p + Vec3(h, 0, 0)) - f(q.p - Vec3(h, 0, 0)), f(q.p + Vec3(0, h, 0)) - f(q.p - Vec3(0, h, 0)),
                       f(q.p + Vec3(0, 0, h)) - f(q.p - Vec3(0, 0, h))};
                float gl = length(g) / (2 * h);
                q.n = normalize(g);
                if (it == 2 || gl < 0.05f) break;
                Vec3 np = q.p - q.n * clampf(f(q.p) / gl, -cell * 0.5f, cell * 0.5f);
                if (length(np - start) < cell) q.p = np;
            }
            // Darken creases: just above one, the surface is closer than it would be over open ground.
            const float reach = 0.007f;
            float open = clampf(f(q.p + q.n * reach) / reach, 0.0f, 1.0f);
            if (m.glow <= 0) q.color = q.color * (0.25f + 0.75f * smoothstep(0.35f, 0.92f, open));
        }
    });
    auto quad = [&](int a, int b, int c, int e) {
        if (a < 0 || b < 0 || c < 0 || e < 0) return;
        for (int i : {a, b, c, a, c, e}) idx.push_back((unsigned)i);
    };
    for (int z = 1; z < nz - 1; ++z)
        for (int y = 1; y < ny - 1; ++y)
            for (int x = 1; x < nx - 1; ++x) {
                bool s = d[id(x, y, z)] < 0;
                if (s != (d[id(x + 1, y, z)] < 0))
                    quad(cellVert[id(x, y - 1, z - 1)], cellVert[id(x, y, z - 1)], cellVert[id(x, y, z)], cellVert[id(x, y - 1, z)]);
                if (s != (d[id(x, y + 1, z)] < 0))
                    quad(cellVert[id(x - 1, y, z - 1)], cellVert[id(x, y, z - 1)], cellVert[id(x, y, z)], cellVert[id(x - 1, y, z)]);
                if (s != (d[id(x, y, z + 1)] < 0))
                    quad(cellVert[id(x - 1, y - 1, z)], cellVert[id(x, y - 1, z)], cellVert[id(x, y, z)], cellVert[id(x - 1, y, z)]);
            }
}

void Mesh::addBox(Vec3 c, Vec3 h, const Material& m, const Mat3& R) {
    for (int ax = 0; ax < 3; ++ax)
        for (float s : {-1.0f, 1.0f}) {
            const Vec3 e[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
            const Vec3 n = e[ax] * s, a = e[(ax + 1) % 3], b = e[(ax + 2) % 3];
            unsigned o = (unsigned)v.size();
            for (int i = 0; i < 4; ++i) {
                Vec3 p = n + a * (i == 1 || i == 2 ? 1.0f : -1.0f) + b * (i >= 2 ? 1.0f : -1.0f);
                v.push_back({c + R * mulc(p, h), R * n, m.color, m.metal, m.rough, m.glow});
            }
            for (unsigned i : {0u, 1u, 2u, 0u, 2u, 3u}) idx.push_back(o + i);
        }
}

void Mesh::addTube(Vec3 a, Vec3 b, float ra, float rb, const Material& m, int sides) {
    Vec3 ax = normalize(b - a), u = normalize(cross(ax, std::fabs(ax.y) < 0.9f ? Vec3(0, 1, 0) : Vec3(1, 0, 0))), w = cross(ax, u);
    float slope = (ra - rb) / std::max(length(b - a), 1e-5f);
    auto put = [&](Vec3 p, Vec3 n) { v.push_back({p, normalize(n), m.color, m.metal, m.rough, m.glow}); };
    unsigned o = (unsigned)v.size();
    for (int i = 0; i <= sides; ++i) {
        float t = 6.2831853f * i / sides;
        Vec3 r = u * std::cos(t) + w * std::sin(t);
        put(a + r * ra, r + ax * slope);
        put(b + r * rb, r + ax * slope);
        put(a + r * ra, -ax);
        put(b + r * rb, ax);
    }
    unsigned ca = (unsigned)v.size();
    put(a, -ax);
    put(b, ax);
    for (int i = 0; i < sides; ++i) {
        unsigned q = o + i * 4;
        for (unsigned k : {q, q + 4, q + 1, q + 1, q + 4, q + 5, ca, q + 2, q + 6, ca + 1, q + 3, q + 7}) idx.push_back(k);
    }
}

void Mesh::addSphere(Vec3 c, Vec3 r, const Material& m, int sides) {
    unsigned o = (unsigned)v.size();
    const int st = sides / 2;
    for (int i = 0; i <= st; ++i)
        for (int j = 0; j <= sides; ++j) {
            float ph = 3.14159265f * i / st, th = 6.2831853f * j / sides;
            Vec3 d{std::sin(ph) * std::cos(th), std::cos(ph), std::sin(ph) * std::sin(th)};
            v.push_back({c + mulc(d, r), normalize(Vec3(d.x / r.x, d.y / r.y, d.z / r.z)), m.color, m.metal, m.rough, m.glow});
        }
    for (int i = 0; i < st; ++i)
        for (int j = 0; j < sides; ++j) {
            unsigned a = o + i * (sides + 1) + j, b = a + sides + 1;
            for (unsigned k : {a, a + 1, b, a + 1, b + 1, b}) idx.push_back(k);
        }
}
