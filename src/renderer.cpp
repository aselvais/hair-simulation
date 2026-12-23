#include "renderer.h"

#include <OpenGL/gl3.h>

#include <cstdio>

#include "head.h"
#include "parallel.h"

namespace {

// Shared by the hair and mesh shaders: light, and shadow lookups in the density grid.
const char* kCommon = R"(#version 410 core
uniform vec3 uCamPos;
uniform vec3 uLightDir;
uniform sampler3D uDensity;
uniform vec3 uGridMin;
uniform float uGridInvSize;   // 1 / (cell * G)
uniform float uHalfTexel;     // 0.5 / G
uniform float uShadowK;
float dens(vec3 p) { return texture(uDensity, (p - uGridMin) * uGridInvSize + uHalfTexel).r; }
)";

const char* kBgVS = R"(#version 410 core
out vec2 vUV;
void main(){ vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2); vUV = p; gl_Position = vec4(p*2.0-1.0, 0.999, 1.0); })";
const char* kBgFS = R"(#version 410 core
in vec2 vUV; out vec4 o;
void main(){
    vec3 top = vec3(0.23, 0.26, 0.31), bottom = vec3(0.10, 0.105, 0.12);
    float v = smoothstep(0.0, 1.0, vUV.y);
    float vig = 1.0 - 0.35 * length(vUV - vec2(0.55, 0.55));
    o = vec4(mix(bottom, top, v) * vig, 1.0);
})";

const char* kMeshVS = R"(
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNormal;
uniform mat4 uViewProj; uniform mat4 uModel; uniform mat3 uNormalMat;
out vec3 vPos; out vec3 vN;
void main(){
    vec4 w = uModel * vec4(aPos, 1.0);
    vPos = w.xyz; vN = uNormalMat * aNormal;
    gl_Position = uViewProj * w;
})";
const char* kMeshFS = R"(
in vec3 vPos; in vec3 vN;
uniform vec3 uColor; uniform float uSpec;
out vec4 o;
void main(){
    vec3 N = normalize(vN), V = normalize(uCamPos - vPos), L = uLightDir, H = normalize(L + V);
    // Shadow cast by the hair: march toward the light through the density grid.
    float tau = 0.0; const float stp = 0.012;
    vec3 p0 = vPos + N * 0.004;
    for (int i = 0; i < 12; ++i) tau += dens(p0 + L * ((float(i) + 0.5) * stp));
    float shadow = exp(-tau * stp * uShadowK);
    float ao = exp(-dens(vPos + N * 0.006) * 0.012 * uShadowK);
    float ndl = dot(N, L);
    float diff = clamp(ndl * 0.75 + 0.25, 0.0, 1.0);
    vec3 key = vec3(1.0, 0.96, 0.90) * 1.15;
    vec3 amb = mix(vec3(0.10, 0.09, 0.09), vec3(0.22, 0.25, 0.30), N.y * 0.5 + 0.5);
    vec3 L2 = normalize(vec3(-0.6, 0.3, -0.75));
    float rim = pow(clamp(dot(N, L2), 0.0, 1.0), 2.0) * 0.5;
    float spec = pow(clamp(dot(N, H), 0.0, 1.0), 40.0) * uSpec * step(0.0, ndl);
    vec3 col = uColor * (amb * ao + key * diff * shadow + vec3(0.5, 0.55, 0.7) * rim * ao) + key * spec * shadow;
    col = 1.0 - exp(-col * 1.1);
    o = vec4(pow(col, vec3(1.0 / 2.2)), 1.0);
})";

// One instance = one ribbon segment between two consecutive spline points.
const char* kHairVS = R"(
layout(location=0) in vec2 aCorner;   // x: side (-1/+1), y: which end (0/1)
layout(location=1) in vec3 aP0; layout(location=2) in vec3 aT0;
layout(location=3) in vec3 aP1; layout(location=4) in vec3 aT1;
layout(location=5) in vec2 aI0; layout(location=6) in vec2 aI1;   // (position along strand, random)
uniform mat4 uViewProj; uniform float uWidth; uniform float uPxScale; uniform vec3 uHeadC;
out vec3 vPos; out vec3 vTan; out float vT; out float vRnd; out float vShadow; out float vAO;
void main(){
    if (aI1.x < aI0.x) { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); return; }   // gap between two strands
    float e = aCorner.y;
    vec3 P = mix(aP0, aP1, e);
    vec3 T = normalize(mix(aT0, aT1, e) + vec3(0.0, 1e-6, 0.0));
    float t = mix(aI0.x, aI1.x, e);
    float rnd = aI0.y;
    vec3 toCam = uCamPos - P; float dist = length(toCam); toCam /= dist;
    vec3 side = cross(T, toCam); float sl = length(side);
    side = sl > 1e-4 ? side / sl : vec3(1.0, 0.0, 0.0);
    float w = uWidth * mix(1.0, 0.25, smoothstep(0.75, 1.0, t));
    w = max(w, uPxScale * dist * 0.8);   // never thinner than ~a pixel
    // Self-shadowing: optical depth toward the light, plus a short march outward for ambient light.
    float j = fract(rnd * 7.31);
    float tau = 0.0; const float stp = 0.010;
    for (int i = 0; i < 12; ++i) tau += dens(P + uLightDir * ((float(i) + 0.3 + 0.7 * j) * stp));
    vShadow = exp(-tau * stp * uShadowK);
    vec3 outward = normalize(P - uHeadC + vec3(0.0, 0.04, 0.0));
    float ta = 0.0;
    for (int i = 0; i < 4; ++i) ta += dens(P + outward * ((float(i) + 0.5) * 0.012));
    vAO = exp(-ta * 0.012 * uShadowK * 0.6);
    P += side * (aCorner.x * 0.5 * w);
    vPos = P; vTan = T; vT = t; vRnd = rnd;
    gl_Position = uViewProj * vec4(P, 1.0);
})";
const char* kHairFS = R"(
in vec3 vPos; in vec3 vTan; in float vT; in float vRnd; in float vShadow; in float vAO;
uniform vec3 uColor; uniform vec3 uHeadC; uniform float uShine;
out vec4 o;
float lobe(vec3 T, vec3 H, float e) { float d = dot(T, H); return pow(sqrt(max(0.0, 1.0 - d * d)), e); }
void main(){
    vec3 T = normalize(vTan), V = normalize(uCamPos - vPos), L = uLightDir, H = normalize(L + V);
    vec3 N = normalize(vPos - uHeadC);   // rough "outward" direction of the hair volume
    vec3 base = uColor * (0.7 + 0.6 * vRnd);
    base *= mix(0.55, 1.0, smoothstep(0.0, 0.3, vT));   // darker roots
    // Kajiya-Kay diffuse, softened by which side of the head faces the light.
    float TL = dot(T, L);
    float wrap = clamp(dot(N, L) * 0.5 + 0.5, 0.0, 1.0);
    float diff = mix(0.35, 1.0, sqrt(max(0.0, 1.0 - TL * TL))) * mix(0.4, 1.0, wrap);
    // Two highlights, shifted along the strand in opposite directions (as real hair does).
    float sh = (vRnd - 0.5) * 0.22;
    vec3 T1 = normalize(T + N * (-0.10 + sh)), T2 = normalize(T + N * (0.12 + sh));
    vec3 spec = vec3(0.30) * lobe(T1, H, 140.0) + (base * 2.2 + 0.03) * lobe(T2, H, 26.0);
    vec3 L2 = normalize(vec3(-0.6, 0.3, -0.75));
    float TL2 = dot(T, L2);
    float rim = sqrt(max(0.0, 1.0 - TL2 * TL2)) * clamp(dot(N, L2) * 0.5 + 0.5, 0.0, 1.0);
    vec3 key = vec3(1.0, 0.96, 0.90) * 1.25;
    vec3 amb = vec3(0.20, 0.23, 0.28);
    vec3 col = base * (amb * vAO + key * diff * vShadow + vec3(0.5, 0.55, 0.7) * rim * vAO * 0.7)
             + spec * key * (vShadow * uShine * wrap);
    col = 1.0 - exp(-col * 1.1);
    o = vec4(pow(col, vec3(1.0 / 2.2)), 1.0);
})";

GLuint compileShader(GLenum type, const char* a, const char* b) {
    GLuint s = glCreateShader(type);
    const char* srcs[2] = {a, b};
    glShaderSource(s, 2, srcs, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetShaderInfoLog(s, sizeof log, nullptr, log);
        std::fprintf(stderr, "Shader compile error:\n%s\n", log);
    }
    return s;
}

GLuint makeProgram(const char* vsA, const char* vsB, const char* fsA, const char* fsB) {
    GLuint p = glCreateProgram();
    GLuint vs = compileShader(GL_VERTEX_SHADER, vsA, vsB), fs = compileShader(GL_FRAGMENT_SHADER, fsA, fsB);
    glAttachShader(p, vs);
    glAttachShader(p, fs);
    glLinkProgram(p);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetProgramInfoLog(p, sizeof log, nullptr, log);
        std::fprintf(stderr, "Program link error:\n%s\n", log);
        return 0;
    }
    glDeleteShader(vs);
    glDeleteShader(fs);
    return p;
}

// Uploads interleaved (position, normal) vertices plus indices; returns the VAO.
GLuint makeMesh(const std::vector<float>& v, const std::vector<unsigned>& idx) {
    GLuint vao, vbo, ebo;
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glGenBuffers(1, &vbo);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, v.size() * sizeof(float), v.data(), GL_STATIC_DRAW);
    glGenBuffers(1, &ebo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, idx.size() * sizeof(unsigned), idx.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));
    glBindVertexArray(0);
    return vao;
}

void setU(GLuint p, const char* n, float v) { glUniform1f(glGetUniformLocation(p, n), v); }
void setU(GLuint p, const char* n, Vec3 v) { glUniform3f(glGetUniformLocation(p, n), v.x, v.y, v.z); }
void setU(GLuint p, const char* n, const Mat4& m) { glUniformMatrix4fv(glGetUniformLocation(p, n), 1, GL_FALSE, m.m); }

}  // namespace

bool Renderer::init() {
    bgProg = makeProgram(kBgVS, "", kBgFS, "");
    meshProg = makeProgram(kCommon, kMeshVS, kCommon, kMeshFS);
    hairProg = makeProgram(kCommon, kHairVS, kCommon, kHairFS);
    if (!bgProg || !meshProg || !hairProg) return false;

    // Unit sphere.
    {
        const int stacks = 40, slices = 64;
        std::vector<float> v;
        std::vector<unsigned> idx;
        for (int i = 0; i <= stacks; ++i) {
            float ph = 3.14159265f * i / stacks;
            for (int j = 0; j <= slices; ++j) {
                float th = 6.2831853f * j / slices;
                Vec3 p{std::sin(ph) * std::cos(th), std::cos(ph), std::sin(ph) * std::sin(th)};
                v.insert(v.end(), {p.x, p.y, p.z, p.x, p.y, p.z});
            }
        }
        for (int i = 0; i < stacks; ++i)
            for (int j = 0; j < slices; ++j) {
                unsigned a = i * (slices + 1) + j, b = a + slices + 1;
                idx.insert(idx.end(), {a, a + 1, b, a + 1, b + 1, b});
            }
        sphereVao = makeMesh(v, idx);
        sphereIndexCount = (int)idx.size();
    }
    // Unit cylinder along y in [0,1].
    {
        const int slices = 48;
        std::vector<float> v;
        std::vector<unsigned> idx;
        for (int j = 0; j <= slices; ++j) {
            float th = 6.2831853f * j / slices;
            float c = std::cos(th), s = std::sin(th);
            v.insert(v.end(), {c, 0.0f, s, c, 0.0f, s});
            v.insert(v.end(), {c, 1.0f, s, c, 0.0f, s});
        }
        for (int j = 0; j < slices; ++j) {
            unsigned a = j * 2;
            idx.insert(idx.end(), {a, a + 1, a + 2, a + 1, a + 3, a + 2});
        }
        cylVao = makeMesh(v, idx);
        cylIndexCount = (int)idx.size();
    }

    glGenVertexArrays(1, &emptyVao);

    // Hair: a 4-vertex quad instanced once per ribbon segment.
    glGenVertexArrays(1, &hairVao);
    glBindVertexArray(hairVao);
    GLuint quad;
    glGenBuffers(1, &quad);
    glBindBuffer(GL_ARRAY_BUFFER, quad);
    const float corners[8] = {-1, 0, 1, 0, -1, 1, 1, 1};
    glBufferData(GL_ARRAY_BUFFER, sizeof corners, corners, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, (void*)0);

    // Per spline point: position + tangent. Each instance reads point i and point i+1.
    glGenBuffers(1, &hairDynVbo);
    glBindBuffer(GL_ARRAY_BUFFER, hairDynVbo);
    const GLsizei ds = 6 * sizeof(float);
    for (int k = 0; k < 4; ++k) {
        glEnableVertexAttribArray(1 + k);
        glVertexAttribPointer(1 + k, 3, GL_FLOAT, GL_FALSE, ds, (void*)(size_t)(k * 3 * sizeof(float)));
        glVertexAttribDivisor(1 + k, 1);
    }
    glGenBuffers(1, &hairInfoVbo);
    glBindBuffer(GL_ARRAY_BUFFER, hairInfoVbo);
    const GLsizei is = 2 * sizeof(float);
    for (int k = 0; k < 2; ++k) {
        glEnableVertexAttribArray(5 + k);
        glVertexAttribPointer(5 + k, 2, GL_FLOAT, GL_FALSE, is, (void*)(size_t)(k * 2 * sizeof(float)));
        glVertexAttribDivisor(5 + k, 1);
    }
    glBindVertexArray(0);

    glGenTextures(1, &densityTex);
    glBindTexture(GL_TEXTURE_3D, densityTex);
    const int G = HairSim::G;
    glTexImage3D(GL_TEXTURE_3D, 0, GL_R16F, G, G, G, 0, GL_RED, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    return true;
}

void Renderer::updateHairBuffers(const HairSim& sim) {
    const int N = sim.N, K = sim.K, M = (K - 1) * kSub + 1;
    const size_t total = (size_t)N * M;
    if (N != curN || K != curK) {
        std::vector<float> info(total * 2);
        for (int s = 0; s < N; ++s)
            for (int m = 0; m < M; ++m) {
                info[((size_t)s * M + m) * 2] = (float)m / (M - 1);
                info[((size_t)s * M + m) * 2 + 1] = sim.strands[s].rShade;
            }
        glBindBuffer(GL_ARRAY_BUFFER, hairInfoVbo);
        glBufferData(GL_ARRAY_BUFFER, info.size() * sizeof(float), info.data(), GL_STATIC_DRAW);
        curN = N;
        curK = K;
    }

    // Smooth each strand with a Catmull-Rom spline through its particles.
    hairVerts.resize(total * 6);
    parallelFor(N, [&](int b, int e) {
        for (int s = b; s < e; ++s) {
            const Vec3* p = &sim.pos[(size_t)s * K];
            float* o = &hairVerts[(size_t)s * M * 6];
            for (int j = 0; j < K - 1; ++j) {
                Vec3 p0 = p[j > 0 ? j - 1 : 0], p1 = p[j], p2 = p[j + 1], p3 = p[j + 2 < K ? j + 2 : K - 1];
                Vec3 c1 = p2 - p0, c2 = p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3, c3 = (p1 - p2) * 3.0f + p3 - p0;
                for (int u = 0; u < kSub; ++u) {
                    float t = (float)u / kSub;
                    Vec3 q = (p1 * 2.0f + c1 * t + c2 * (t * t) + c3 * (t * t * t)) * 0.5f;
                    Vec3 d = c1 + c2 * (2.0f * t) + c3 * (3.0f * t * t);
                    *o++ = q.x; *o++ = q.y; *o++ = q.z;
                    *o++ = d.x; *o++ = d.y; *o++ = d.z;
                }
            }
            Vec3 q = p[K - 1], d = p[K - 1] - p[K - 2];
            *o++ = q.x; *o++ = q.y; *o++ = q.z;
            *o++ = d.x; *o++ = d.y; *o++ = d.z;
        }
    });
    glBindBuffer(GL_ARRAY_BUFFER, hairDynVbo);
    glBufferData(GL_ARRAY_BUFFER, hairVerts.size() * sizeof(float), nullptr, GL_STREAM_DRAW);
    glBufferSubData(GL_ARRAY_BUFFER, 0, hairVerts.size() * sizeof(float), hairVerts.data());

    if (!sim.sigma.empty()) {
        const int G = HairSim::G;
        glBindTexture(GL_TEXTURE_3D, densityTex);
        glTexSubImage3D(GL_TEXTURE_3D, 0, 0, 0, 0, G, G, G, GL_RED, GL_FLOAT, sim.sigma.data());
    }
}

void Renderer::drawMesh(unsigned vao, int indexCount, Vec3 x, Vec3 y, Vec3 z, Vec3 t, Vec3 invScale,
                        Vec3 color, float spec) {
    setU(meshProg, "uModel", fromBasis(x, y, z, t));
    // Normal matrix = rotation * inverse scale (x, y, z are the scaled rotation columns).
    Vec3 nx = x * (invScale.x * invScale.x), ny = y * (invScale.y * invScale.y), nz = z * (invScale.z * invScale.z);
    const float nm[9] = {nx.x, nx.y, nx.z, ny.x, ny.y, ny.z, nz.x, nz.y, nz.z};
    glUniformMatrix3fv(glGetUniformLocation(meshProg, "uNormalMat"), 1, GL_FALSE, nm);
    setU(meshProg, "uColor", color);
    setU(meshProg, "uSpec", spec);
    glBindVertexArray(vao);
    glDrawElements(GL_TRIANGLES, indexCount, GL_UNSIGNED_INT, nullptr);
}

void Renderer::drawEllipsoid(const Mat3& R, bool withHead, Vec3 c, Vec3 rad, Vec3 color, float spec) {
    Mat3 r = withHead ? R : Mat3{};
    Vec3 t = withHead ? head::toWorld(R, c) : c;
    drawMesh(sphereVao, sphereIndexCount, r.c0 * rad.x, r.c1 * rad.y, r.c2 * rad.z, t,
             {1.0f / rad.x, 1.0f / rad.y, 1.0f / rad.z}, color, spec);
}

void Renderer::draw(const HairSim& sim, const RenderSettings& rs, const Camera& cam, const Mat3& R, int pxW,
                    int pxH, float viewShift) {
    updateHairBuffers(sim);

    glViewport(0, 0, pxW, pxH);
    glClearColor(0.1f, 0.1f, 0.12f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_MULTISAMPLE);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);

    glDisable(GL_DEPTH_TEST);
    glUseProgram(bgProg);
    glBindVertexArray(emptyVao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glEnable(GL_DEPTH_TEST);

    const float fov = 0.52f;
    Vec3 eye = cam.eye();
    Mat4 proj = perspective(fov, (float)pxW / pxH, 0.02f, 20.0f);
    proj.m[8] -= viewShift;  // slide the image sideways to clear the control panel
    Mat4 viewProj = mul(proj, lookAt(eye, cam.target, {0, 1, 0}));
    const Vec3 light = normalize(Vec3(0.5f, 0.75f, 0.6f));
    const float width = rs.thicknessMm * 0.001f;
    const int G = HairSim::G;
    // sigma is (hair length / volume) * 1e-3; times strand width gives opacity per meter.
    const float shadowK = 1e3f * width * 0.22f;

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_3D, densityTex);
    for (GLuint p : {meshProg, hairProg}) {
        glUseProgram(p);
        setU(p, "uViewProj", viewProj);
        setU(p, "uCamPos", eye);
        setU(p, "uLightDir", light);
        setU(p, "uGridMin", sim.gridMin);
        setU(p, "uGridInvSize", 1.0f / (sim.cell * G));
        setU(p, "uHalfTexel", 0.5f / G);
        setU(p, "uShadowK", shadowK);
        glUniform1i(glGetUniformLocation(p, "uDensity"), 0);
    }

    // Mannequin.
    glUseProgram(meshProg);
    const Vec3 skin{0.74f, 0.52f, 0.42f}, cloth{0.20f, 0.22f, 0.27f}, dark{0.02f, 0.02f, 0.025f};
    drawEllipsoid(R, true, head::cranC, head::cranR, skin);
    drawEllipsoid(R, true, head::jawC, {head::jawR, head::jawR, head::jawR}, skin);
    drawEllipsoid(R, true, {0.0f, -0.03f, 0.098f}, {0.011f, 0.019f, 0.017f}, skin);          // nose
    for (float sx : {-1.0f, 1.0f}) {
        drawEllipsoid(R, true, {0.034f * sx, 0.002f, 0.087f}, {0.012f, 0.009f, 0.012f}, dark, 0.9f);  // eyes
        drawEllipsoid(R, true, {0.089f * sx, -0.012f, -0.004f}, {0.008f, 0.024f, 0.014f}, skin);      // ears
    }
    drawEllipsoid(R, false, head::shC, head::shR, cloth, 0.05f);
    {
        Vec3 axis = head::neckB - head::neckA;
        Vec3 y = normalize(axis), x = normalize(cross(y, Vec3(0, 0, 1))), z = cross(x, y);
        float len = length(axis), r = head::neckR;
        drawMesh(cylVao, cylIndexCount, x * r, y * len, z * r, head::neckA, {1.0f / r, 1.0f / len, 1.0f / r},
                 skin, 0.15f);
    }

    // Hair.
    glUseProgram(hairProg);
    setU(hairProg, "uWidth", width);
    setU(hairProg, "uPxScale", 2.0f * std::tan(fov * 0.5f) / pxH);
    setU(hairProg, "uHeadC", head::toWorld(R, head::cranC));
    setU(hairProg, "uColor", rs.hairColor);
    setU(hairProg, "uShine", rs.shine);
    glBindVertexArray(hairVao);
    const int M = (sim.K - 1) * kSub + 1;
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, sim.N * M - 1);
    glBindVertexArray(0);
}
