#include "gfx.h"

#include <algorithm>
#include <cstdio>
#include <string>

#include "../src/parallel.h"
#include "gl.h"

namespace {

const char* kHead = R"(#version 410 core
uniform vec3 uCamPos; uniform float uTime; uniform float uClip;
const vec3 kKeyDir = vec3(-0.4100, 0.6500, 0.6400);
const vec3 kKeyCol = vec3(1.0, 0.91, 0.82) * 1.9;
const vec3 kSunDir = vec3(0.1990, 0.1400, -0.9700);
const vec3 kSunCol = vec3(1.0, 0.42, 0.22) * 2.6;
float hash(vec2 p){ return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float noise(vec2 p){ vec2 i = floor(p), f = fract(p); f = f*f*(3.0-2.0*f);
    return mix(mix(hash(i), hash(i+vec2(1,0)), f.x), mix(hash(i+vec2(0,1)), hash(i+vec2(1,1)), f.x), f.y); }
float fbm(vec2 p){ float a = 0.5, s = 0.0; for (int i = 0; i < 5; ++i) { s += a*noise(p); p = p*2.03 + 17.1; a *= 0.5; } return s; }
// The dusk sky, also used (softened) as the environment that metal reflects.
vec3 skyBase(vec3 d){
    float h = d.y;
    vec3 c = mix(vec3(1.00, 0.36, 0.17), vec3(0.42, 0.13, 0.24), smoothstep(-0.02, 0.20, h));
    c = mix(c, vec3(0.085, 0.060, 0.19), smoothstep(0.12, 0.48, h));
    c = mix(c, vec3(0.018, 0.024, 0.085), smoothstep(0.40, 0.95, h));
    float toSun = max(dot(normalize(d*vec3(1,0.6,1)), normalize(kSunDir*vec3(1,0.6,1))), 0.0);
    return c * (0.17 + 0.40 * pow(toSun, 3.0));
}
vec3 envSoft(vec3 d, float rough){
    vec3 up = skyBase(vec3(d.x, max(d.y, 0.0), d.z));
    // A few soft light boxes so metal has something to show.
    float s1 = smoothstep(0.80 - 0.4*rough, 1.0, dot(d, kKeyDir));
    float s2 = smoothstep(0.90 - 0.5*rough, 1.0, dot(d, normalize(vec3(0.85, 0.25, 0.45))));
    float s3 = smoothstep(0.90 - 0.5*rough, 1.0, dot(d, normalize(vec3(-0.9, 0.15, -0.35))));
    up += vec3(1.0, 0.92, 0.84)*2.2*s1 + vec3(0.30, 0.52, 1.0)*1.1*s2 + vec3(1.0, 0.32, 0.42)*1.1*s3;
    vec3 floorC = vec3(0.055, 0.042, 0.055);
    return mix(floorC, up, smoothstep(-0.12 - 0.4*rough, 0.10 + 0.3*rough, d.y));
}
)";

const char* kLit = R"(
uniform sampler2DShadow uShadow; uniform mat4 uLightVP;
uniform vec3 uLPos[4]; uniform vec3 uLCol[4];
float shadowAt(vec3 p, float bias){
    vec4 q = uLightVP * vec4(p, 1.0); vec3 s = q.xyz * 0.5 + 0.5;
    if (any(lessThan(s.xy, vec2(0.0))) || any(greaterThan(s.xy, vec2(1.0)))) return 1.0;
    float sum = 0.0; vec2 px = vec2(1.0/2048.0);
    for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x)
        sum += texture(uShadow, vec3(s.xy + vec2(x, y)*px*1.4, s.z - bias));
    return sum / 9.0;
}
float ggx(float nh, float a){ float a2 = a*a, d = nh*nh*(a2-1.0)+1.0; return a2/(3.14159*d*d); }
vec3 lightOne(vec3 N, vec3 V, vec3 L, vec3 lc, vec3 alb, vec3 f0, float rough, float metal){
    float nl = max(dot(N,L),0.0); vec3 H = normalize(L+V);
    float nh = max(dot(N,H),0.0), vh = max(dot(V,H),0.0), nv = max(dot(N,V),0.05);
    float a = rough*rough, k = (rough+1.0)*(rough+1.0)/8.0;
    vec3 F = f0 + (1.0-f0)*pow(1.0-vh, 5.0);
    float G = 1.0/((nl*(1.0-k)+k)*(nv*(1.0-k)+k)*4.0);
    return (alb*(1.0-metal)*(1.0-F)/3.14159*2.2 + F*min(ggx(nh,a)*G, 30.0)) * lc * nl;
}
vec3 shade(vec3 P, vec3 N, vec3 V, vec3 alb, float metal, float rough, float sh){
    vec3 f0 = mix(vec3(0.045), alb, metal);
    vec3 c = lightOne(N, V, kKeyDir, kKeyCol*sh, alb, f0, rough, metal);
    c += lightOne(N, V, kSunDir, kSunCol, alb, f0, max(rough, 0.35), metal) * 0.8;
    c += lightOne(N, V, normalize(vec3(0.85, 0.30, 0.45)), vec3(0.22, 0.34, 0.62), alb, f0, max(rough,0.4), metal);
    for (int i = 0; i < 4; ++i) { vec3 d = uLPos[i]-P; float r2 = dot(d,d);
        c += lightOne(N, V, d/sqrt(r2+1e-4), uLCol[i]/(r2+0.08), alb, f0, max(rough,0.3), metal); }
    float nv = max(dot(N,V),0.0);
    vec3 F = f0 + (max(vec3(1.0-rough),f0)-f0)*pow(1.0-nv, 5.0);
    float grd = 0.65 + 0.35*clamp(P.y*1.5, 0.0, 1.0);
    vec3 amb = mix(vec3(0.075,0.055,0.065), vec3(0.17,0.15,0.23), N.y*0.5+0.5);
    c += alb*(1.0-metal)*amb*grd + envSoft(reflect(-V,N), rough)*F*grd*(0.65 + 0.35*sh);
    return c;
}
vec3 fog(vec3 c, vec3 P){
    float d = length(P - uCamPos); vec3 dir = (P-uCamPos)/d;
    return mix(c, mix(skyBase(vec3(dir.x, 0.10, dir.z)), vec3(0.10,0.055,0.13), 0.45)*0.8, 1.0 - exp(-max(d-12.0, 0.0)*0.009));
}
)";

const char* kFullVS = R"(#version 410 core
out vec2 vUV;
void main(){ vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2); vUV = p; gl_Position = vec4(p*2.0-1.0, 0.9999, 1.0); })";
const char* kSkyFS = R"(
in vec2 vUV; out vec4 o; uniform vec3 uRight, uUp, uFwd;
void main(){
    vec2 q = vUV*2.0-1.0; vec3 d = normalize(uFwd + uRight*q.x + uUp*q.y);
    vec3 c = skyBase(vec3(d.x, max(d.y,-0.02), d.z));
    // Big low sun, cut by thin haze bands.
    float ang = acos(clamp(dot(d, kSunDir), -1.0, 1.0));
    float disc = 1.0 - smoothstep(0.150, 0.153, ang);
    float up = clamp((d.y - kSunDir.y)/0.15*0.5+0.5, 0.0, 1.0);
    vec3 sun = mix(vec3(1.5, 0.24, 0.12), vec3(1.55, 0.62, 0.24), up);
    float band = smoothstep(0.35, 0.65, fbm(vec2(d.x*3.0 + uTime*0.004, d.y*42.0)));
    c = mix(c, sun, disc * (0.92 - 0.55*band*(1.0-up)));
    c += vec3(1.0, 0.36, 0.14) * exp(-ang*4.2) * 0.30;
    // Clouds lit from below.
    float cl = fbm(vec2(d.x/(abs(d.y)+0.22)*1.3 + uTime*0.006, d.y*9.0));
    cl = smoothstep(0.50, 0.78, cl) * smoothstep(0.05, 0.25, d.y) * (1.0 - disc*0.8);
    c = mix(c, 0.6*mix(vec3(0.95,0.34,0.22), vec3(0.16,0.09,0.22), smoothstep(0.1,0.5,d.y)), cl*0.55);
    vec2 sp = floor(d.xy/max(-d.z,0.2)*260.0);
    c += step(0.9975, hash(sp)) * smoothstep(0.30, 0.65, d.y) * (0.5+0.5*sin(uTime*2.0+hash(sp+3.0)*40.0)) * 0.8;
    o = vec4(c, 1.0);
})";

const char* kMeshVS = R"(
layout(location=0) in vec3 aPos; layout(location=1) in vec3 aN; layout(location=2) in vec3 aCol; layout(location=3) in vec3 aMat;
uniform mat4 uVP; uniform mat4 uModel;
out vec3 vP; out vec3 vN; out vec3 vCol; flat out vec3 vMat;
void main(){ vec4 w = uModel*vec4(aPos,1.0); vP = w.xyz; vN = mat3(uModel)*aN; vCol = aCol; vMat = aMat; gl_Position = uVP*w; })";
const char* kMeshFS = R"(
in vec3 vP; in vec3 vN; in vec3 vCol; flat in vec3 vMat; out vec4 o;
uniform float uFlash; uniform float uPower;
void main(){
    if (vP.y < uClip) discard;
    vec3 N = normalize(vN), V = normalize(uCamPos-vP);
    if (vMat.z < 0.0) {   // skyscraper
        vec2 uv = abs(N.y) > 0.5 ? vec2(0.0) : vec2(dot(vP, vec3(N.z,0,-N.x)), vP.y);
        vec2 g = uv / vec2(0.75, 0.95), id = floor(g), f = fract(g);
        float on = step(0.62, hash(id + floor(vP.zx*0.0) + vMat.y*91.0));
        float w = step(0.2,f.x)*step(f.x,0.8)*step(0.3,f.y)*step(f.y,0.75);
        vec3 c = vCol*(0.4+0.6*skyBase(reflect(-V,N)));
        vec3 wc = mix(vec3(1.0,0.62,0.30), vec3(0.45,0.75,1.0), step(0.78, hash(id*1.7+vMat.y)));
        c += wc*on*w*(0.35+0.75*hash(id+9.0))*(abs(N.y) > 0.5 ? 0.0 : 1.0);
        o = vec4(fog(c, vP), 1.0); return;
    }
    float ndl = dot(N, kKeyDir);
    float sh = ndl > 0.0 ? shadowAt(vP + N*0.012, 0.0006) : 0.0;
    vec3 c = shade(vP, N, V, vCol, vMat.x, vMat.y, sh);
    c = mix(c, vCol, clamp(vMat.z, 0.0, 1.0)*0.8) + vCol*vMat.z*uPower;
    c += uFlash*(vec3(0.9,0.85,0.8)*0.6 + pow(1.0-max(dot(N,V),0.0), 2.0)*2.0);
    o = vec4(fog(c, vP), 1.0);
})";

const char* kFloorVS = R"(#version 410 core
uniform mat4 uVP; out vec3 vP;
void main(){ vec2 q = vec2(gl_VertexID & 1, gl_VertexID >> 1);
    vP = vec3(mix(-9.0, 9.0, q.x), 0.0, mix(-5.0, 9.0, q.y)); gl_Position = uVP*vec4(vP,1.0); })";
const char* kFloorFS = R"(
in vec3 vP; out vec4 o; uniform sampler2D uRefl; uniform vec2 uRes;
float inlay(vec2 p){   // concentric seal in the middle of the court
    float r = length(p), a = atan(p.y, p.x);
    float d = min(abs(r-1.75)-0.022, abs(r-1.62)-0.010);
    float spokes = max(abs(fract(a/6.28318*12.0)-0.5)*r*0.52-0.012, abs(r-1.40)-0.13);
    d = min(d, spokes);
    d = min(d, max(abs(abs(p.x)-abs(p.y)*0.0-0.0)-10.0, abs(r-0.62)-0.014));
    return d;
}
void main(){
    vec3 V = normalize(uCamPos-vP); vec2 p = vP.xz;
    vec2 cell = vec2(1.25, 1.25), q = p/cell; q.x += 0.5*mod(floor(q.y),2.0);
    vec2 id = floor(q), f = (fract(q)-0.5)*cell;
    float edge = min(cell.x*0.5-abs(f.x), cell.y*0.5-abs(f.y));
    float gr = smoothstep(0.006, 0.020, edge);
    float n = fbm(p*2.3), n2 = fbm(p*9.0+4.0);
    vec3 alb = mix(vec3(0.060,0.058,0.075), vec3(0.115,0.105,0.125), n)*(0.80+0.35*hash(id));
    alb *= mix(0.30, 1.0, gr)*(0.85+0.3*n2);
    float d = inlay((p - vec2(0.0,0.0))*vec2(1.0,1.0)), w = fwidth(d)+0.002;
    float seal = 1.0 - smoothstep(-w, w, d);
    float wet = smoothstep(0.36, 0.62, fbm(p*0.9+vec2(3.0,8.0)))*gr;
    vec2 bump = vec2(noise(p*38.0)-0.5, noise(p*38.0+31.0)-0.5)*mix(0.10, 0.015, wet);
    vec3 N = normalize(vec3(bump.x, 1.0, bump.y));
    float sh = shadowAt(vP, 0.0010);
    float rough = mix(0.62, 0.22, wet);
    vec3 c = shade(vP, N, V, alb, 0.0, rough, sh) - envSoft(reflect(-V,N), rough)*0.03;
    float fr = 0.05 + 0.95*pow(1.0-max(dot(N,V),0.0), 5.0);
    vec2 uv = gl_FragCoord.xy/uRes + N.xz*vec2(0.10, 0.22);
    vec3 r = textureLod(uRefl, uv, mix(4.2, 1.2, wet)).rgb*0.6 + textureLod(uRefl, uv, mix(5.5, 2.6, wet)).rgb*0.4;
    c = max(c, 0.0) + r*mix(0.16, 0.62, wet)*(0.30 + fr*1.5)*mix(0.4,1.0,gr);
    c = mix(c, c*0.4 + vec3(1.0,0.40,0.14)*(0.55+0.20*sin(uTime*1.3)), seal*0.85);
    o = vec4(fog(c, vP), 1.0);
})";

const char* kDepthVS = R"(#version 410 core
layout(location=0) in vec3 aPos; uniform mat4 uVP; uniform mat4 uModel;
void main(){ gl_Position = uVP*uModel*vec4(aPos,1.0); })";
const char* kDepthFS = "#version 410 core\nvoid main(){}";

// One instance = one ribbon segment between two consecutive spline points (as in src/renderer.cpp).
const char* kHairVS = R"(
layout(location=0) in vec2 aCorner;
layout(location=1) in vec3 aP0; layout(location=2) in vec3 aT0; layout(location=3) in vec3 aP1; layout(location=4) in vec3 aT1;
layout(location=5) in vec2 aI0; layout(location=6) in vec2 aI1;
uniform mat4 uVP; uniform float uWidth, uPxScale; uniform vec3 uHeadC; uniform int uCheap;
uniform sampler3D uDensity; uniform vec3 uGridMin; uniform float uGridInv, uShadowK;
out vec3 vP; out vec3 vTan; out float vT; out float vRnd; out float vShadow; out float vAO;
float dens(vec3 p){ vec3 u = (p-uGridMin)*uGridInv; if (any(lessThan(u,vec3(0.0)))||any(greaterThan(u,vec3(1.0)))) return 0.0;
    return textureLod(uDensity, u*(47.0/48.0)+0.5/48.0, 0.0).r; }
void main(){
    if (aI1.x < aI0.x) { gl_Position = vec4(2.0,2.0,2.0,1.0); return; }
    float e = aCorner.y; vec3 P = mix(aP0,aP1,e), T = normalize(mix(aT0,aT1,e)+vec3(0.0,1e-6,0.0));
    float t = mix(aI0.x,aI1.x,e), rnd = aI0.y;
    vec3 toCam = uCamPos-P; float dist = length(toCam); toCam /= dist;
    vec3 side = cross(T,toCam); float sl = length(side); side = sl > 1e-4 ? side/sl : vec3(1.0,0.0,0.0);
    float w = max(uWidth*mix(1.0,0.25,smoothstep(0.7,1.0,t)), uPxScale*dist*0.9);
    vShadow = 1.0; vAO = 1.0;
    if (uCheap == 0) {
        float j = fract(rnd*7.31), tau = 0.0, ta = 0.0; const float stp = 0.014;
        for (int i = 0; i < 9; ++i) tau += dens(P + kKeyDir*((float(i)+0.3+0.7*j)*stp));
        vShadow = exp(-tau*stp*uShadowK);
        vec3 outw = normalize(P-uHeadC+vec3(0.0,0.04,0.0));
        for (int i = 0; i < 4; ++i) ta += dens(P + outw*((float(i)+0.5)*0.012));
        vAO = exp(-ta*0.012*uShadowK*0.6);
    }
    P += side*(aCorner.x*0.5*w);
    vP = P; vTan = T; vT = t; vRnd = rnd; gl_Position = uVP*vec4(P,1.0);
})";
const char* kHairFS = R"(
in vec3 vP; in vec3 vTan; in float vT; in float vRnd; in float vShadow; in float vAO; out vec4 o;
uniform vec3 uColor, uHeadC; uniform float uShine, uFlash;
float sinT(vec3 T, vec3 L){ float d = dot(T,L); return sqrt(max(0.0,1.0-d*d)); }
void main(){
    if (vP.y < uClip) discard;
    vec3 T = normalize(vTan), V = normalize(uCamPos-vP), N = normalize(vP-uHeadC);
    vec3 base = uColor*(0.65+0.7*vRnd)*mix(0.6,1.0,smoothstep(0.0,0.3,vT));
    float wrap = clamp(dot(N,kKeyDir)*0.5+0.5, 0.0, 1.0);
    float sh = vShadow*shadowAt(vP + kKeyDir*0.10, 0.0004);
    vec3 H = normalize(kKeyDir+V); float s = (vRnd-0.5)*0.22;
    vec3 T1 = normalize(T+N*(-0.10+s)), T2 = normalize(T+N*(0.12+s));
    vec3 c = base*kKeyCol*0.62*mix(0.3,1.0,sinT(T,kKeyDir))*mix(0.4,1.0,wrap)*sh;
    c += (vec3(0.30)*pow(sinT(T1,H),140.0) + (base*2.0+0.03)*pow(sinT(T2,H),26.0))*kKeyCol*0.55*uShine*sh*wrap;
    // Low sun behind the court shines through the edges of the hair.
    float back = pow(clamp(dot(-V,kSunDir)*0.5+0.5,0.0,1.0),2.0);
    c += (base*1.3+0.035)*kSunCol*0.55*sinT(T,kSunDir)*vAO*(0.25+0.75*clamp(dot(N,kSunDir)*0.5+0.6,0.0,1.0))*(0.4+0.6*back);
    c += base*vec3(0.24,0.22,0.32)*vAO;
    for (int i = 0; i < 4; ++i) { vec3 d = uLPos[i]-vP; float r2 = dot(d,d); vec3 L = d/sqrt(r2+1e-4);
        c += (base+0.03)*uLCol[i]/(r2+0.08)*sinT(T,L)*(0.3+0.7*clamp(dot(N,L)*0.5+0.5,0.0,1.0))*0.8; }
    c += uFlash*base*1.2;
    o = vec4(fog(c, vP), 1.0);
})";

const char* kSpriteVS = R"(#version 410 core
layout(location=0) in vec3 aPos; layout(location=1) in vec2 aUV; layout(location=2) in vec4 aCol; layout(location=3) in vec2 aK;
uniform mat4 uVP; out vec2 vUV; out vec4 vCol; flat out vec2 vK;
void main(){ vUV = aUV; vCol = aCol; vK = aK; gl_Position = uVP*vec4(aPos,1.0); })";
const char* kSpriteFS = R"(
in vec2 vUV; in vec4 vCol; flat in vec2 vK; out vec4 o;   // premultiplied; alpha 0 = additive
void main(){
    int k = int(vK.x+0.5); float r = length(vUV);
    if (k == 0) { float a = max(1.0-r,0.0); o = vec4(vCol.rgb*vCol.a*a*a, 0.0); }
    else if (k == 1) { float a = max(1.0-abs(vUV.x),0.0)*smoothstep(-1.0,0.7,vUV.y)*smoothstep(1.0,0.8,vUV.y); o = vec4(vCol.rgb*vCol.a*a, 0.0); }
    else if (k == 2) { float d = r*(1.0+0.35*vUV.y); if (d > 0.9) discard; o = vec4(vCol.rgb*(0.7+0.4*vUV.y), 1.0)*vCol.a; }
    else if (k == 3) { float a = smoothstep(0.62,0.90,r)*smoothstep(1.0,0.93,r); o = vec4(vCol.rgb*vCol.a*a, 0.0); }
    else if (k == 4) {
        float a = atan(vUV.y,vUV.x);
        float w = noise(vec2(a*2.5+uTime*9.0, r*5.0-uTime*14.0+vK.y))*0.35 + noise(vec2(a*2.5-uTime*7.0+9.0, r*8.0))*0.2;
        float core = smoothstep(0.46,0.10,r), halo = smoothstep(1.0,0.2,r+w);
        o = vec4((vec3(1.0)*core*3.0 + vCol.rgb*halo*2.6)*vCol.a, 0.0);
    } else { float n = fbm(vUV*1.6+vK.y); float a = smoothstep(1.0,0.2,r+n*0.5)*vCol.a; o = vec4(vCol.rgb*a, a); }
})";

const char* kDownFS = R"(#version 410 core
in vec2 vUV; out vec4 o; uniform sampler2D uTex; uniform vec2 uPx; uniform float uFirst;
vec3 s(vec2 d){ vec3 c = min(texture(uTex, vUV+d*uPx).rgb, vec3(24.0));
    if (uFirst > 0.5) { float l = max(c.r,max(c.g,c.b)); c *= max(l-1.0,0.0)/max(l,1e-4); c /= 1.0+0.06*l; } return c; }
void main(){ o = vec4(s(vec2(0))*0.25 + (s(vec2(-1,-1))+s(vec2(1,-1))+s(vec2(-1,1))+s(vec2(1,1)))*0.125
    + (s(vec2(-2,0))+s(vec2(2,0))+s(vec2(0,-2))+s(vec2(0,2)))*0.0625, 1.0); })";
const char* kUpFS = R"(#version 410 core
in vec2 vUV; out vec4 o; uniform sampler2D uTex; uniform vec2 uPx;
void main(){ vec3 c = texture(uTex,vUV).rgb*0.25;
    for (int i = 0; i < 4; ++i) { vec2 d = vec2((i&1)*2-1,(i>>1)*2-1); c += texture(uTex,vUV+d*uPx).rgb*0.1875; }
    o = vec4(c, 1.0); })";
const char* kFinalFS = R"(#version 410 core
in vec2 vUV; out vec4 o; uniform sampler2D uTex, uBloom; uniform float uDim, uWhite;
void main(){
    vec3 c = texture(uTex, vUV).rgb + texture(uBloom, vUV).rgb*0.22;
    c = c*(1.0+uWhite*2.0) + uWhite*0.35;
    vec2 q = vUV-0.5; c *= 1.0 - 0.55*dot(q,q)*1.5;
    c *= 1.0-uDim;
    c *= 1.05; c = (c*(2.51*c+0.03))/(c*(2.43*c+0.59)+0.14);
    c = pow(clamp(c,0.0,1.0), vec3(1.0/2.2));
    c = mix(vec3(dot(c,vec3(0.3,0.59,0.11))), c, 1.08);
    float g = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898,78.233)))*43758.5453);
    o = vec4(c + (g-0.5)/255.0, 1.0);
})";

GLuint compile(GLenum type, std::initializer_list<const char*> parts) {
    GLuint s = glCreateShader(type);
    std::string all;
    for (const char* p : parts) all += p;
    all = glslSource(all);
    const char* src = all.c_str();
    glShaderSource(s, 1, &src, nullptr);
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
GLuint program(std::initializer_list<const char*> vs, std::initializer_list<const char*> fs) {
    GLuint p = glCreateProgram(), a = compile(GL_VERTEX_SHADER, vs), b = compile(GL_FRAGMENT_SHADER, fs);
    glAttachShader(p, a);
    glAttachShader(p, b);
    glLinkProgram(p);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetProgramInfoLog(p, sizeof log, nullptr, log);
        std::fprintf(stderr, "Program link error:\n%s\n", log);
        return 0;
    }
    glDeleteShader(a);
    glDeleteShader(b);
    return p;
}
GLint loc(GLuint p, const char* n) { return glGetUniformLocation(p, n); }
void setU(GLuint p, const char* n, float v) { glUniform1f(loc(p, n), v); }
void setU(GLuint p, const char* n, int v) { glUniform1i(loc(p, n), v); }
void setU(GLuint p, const char* n, float a, float b) { glUniform2f(loc(p, n), a, b); }
void setU(GLuint p, const char* n, Vec3 v) { glUniform3f(loc(p, n), v.x, v.y, v.z); }
void setU(GLuint p, const char* n, const Mat4& m) { glUniformMatrix4fv(loc(p, n), 1, GL_FALSE, m.m); }

GLuint makeTex(GLint fmt, int w, int h, bool mips = false) {
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, fmt, w, h, 0, GL_RGBA, GL_HALF_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, mips ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return t;
}

const Vec3 kKeyDir{-0.41f, 0.65f, 0.64f};
}  // namespace

bool Gfx::init() {
    skyProg = program({kFullVS}, {kHead, kSkyFS});
    meshProg = program({"#version 410 core\n", kMeshVS}, {kHead, kLit, kMeshFS});
    floorProg = program({kFloorVS}, {kHead, kLit, kFloorFS});
    hairProg = program({kHead, kHairVS}, {kHead, kLit, kHairFS});
    spriteProg = program({kSpriteVS}, {kHead, kSpriteFS});
    depthProg = program({kDepthVS}, {kDepthFS});
    hairDepthProg = program({kHead, kHairVS}, {kDepthFS});
    downProg = program({kFullVS}, {kDownFS});
    upProg = program({kFullVS}, {kUpFS});
    finalProg = program({kFullVS}, {kFinalFS});
    for (GLuint p : {skyProg, meshProg, floorProg, hairProg, spriteProg, depthProg, hairDepthProg, downProg, upProg, finalProg})
        if (!p) return false;

    glGenVertexArrays(1, &emptyVao);
    glGenVertexArrays(1, &spriteVao);
    glBindVertexArray(spriteVao);
    glGenBuffers(1, &spriteVbo);
    glBindBuffer(GL_ARRAY_BUFFER, spriteVbo);
    const int sz[4] = {3, 2, 4, 2};
    for (int i = 0, off = 0; i < 4; off += sz[i++]) {
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i, sz[i], GL_FLOAT, GL_FALSE, 11 * sizeof(float), (void*)(off * sizeof(float)));
    }

    for (Hair& h : hair) {
        glGenVertexArrays(1, &h.vao);
        glBindVertexArray(h.vao);
        GLuint quad;
        glGenBuffers(1, &quad);
        glBindBuffer(GL_ARRAY_BUFFER, quad);
        const float corners[8] = {-1, 0, 1, 0, -1, 1, 1, 1};
        glBufferData(GL_ARRAY_BUFFER, sizeof corners, corners, GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
        glGenBuffers(1, &h.dyn);
        glBindBuffer(GL_ARRAY_BUFFER, h.dyn);
        for (int k = 0; k < 4; ++k) {
            glEnableVertexAttribArray(1 + k);
            glVertexAttribPointer(1 + k, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(k * 3 * sizeof(float)));
            glVertexAttribDivisor(1 + k, 1);
        }
        glGenBuffers(1, &h.info);
        glBindBuffer(GL_ARRAY_BUFFER, h.info);
        for (int k = 0; k < 2; ++k) {
            glEnableVertexAttribArray(5 + k);
            glVertexAttribPointer(5 + k, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)(k * 2 * sizeof(float)));
            glVertexAttribDivisor(5 + k, 1);
        }
        glGenTextures(1, &h.density);
        glBindTexture(GL_TEXTURE_3D, h.density);
        const int G = HairSim::G;
        glTexImage3D(GL_TEXTURE_3D, 0, GL_R16F, G, G, G, 0, GL_RED, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    }
    glBindVertexArray(0);

    glGenTextures(1, &shadowTex);
    glBindTexture(GL_TEXTURE_2D, shadowTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT32F, kShadow, kShadow, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glGenFramebuffers(1, &shadowFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, shadowTex, 0);
    const GLenum none = GL_NONE;
    glDrawBuffers(1, &none);
    glReadBuffer(GL_NONE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return true;
}

Gfx::Gpu Gfx::upload(const Mesh& m) {
    Gpu g;
    g.count = (int)m.idx.size();
    if (!g.count) return g;
    GLuint b[2];
    glGenVertexArrays(1, &g.vao);
    glBindVertexArray(g.vao);
    glGenBuffers(2, b);
    glBindBuffer(GL_ARRAY_BUFFER, b[0]);
    glBufferData(GL_ARRAY_BUFFER, m.v.size() * sizeof(Vertex), m.v.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, b[1]);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, m.idx.size() * sizeof(unsigned), m.idx.data(), GL_STATIC_DRAW);
    for (int i = 0; i < 4; ++i) {
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)(i * 3 * sizeof(float)));
    }
    glBindVertexArray(0);
    return g;
}

void Gfx::setRobot(int i, const RobotDesign& d, const RobotMeshes& m) {
    for (int b = 0; b < kBones; ++b) parts[i][b] = upload(m.bone[b]);
    openHand[i] = upload(m.openHand);
    hair[i].color = d.hairColor;
    hair[i].shine = d.hairShine;
}
void Gfx::setStage(const Mesh& m) { stage = upload(m); }

void Gfx::resize(int w, int h) {
    if (w == W && h == H) return;
    W = w; H = h;
    glDeleteFramebuffers(1, &msFbo); glDeleteFramebuffers(1, &hdrFbo); glDeleteFramebuffers(1, &reflFbo);
    glDeleteRenderbuffers(1, &msColor); glDeleteRenderbuffers(1, &msDepth); glDeleteRenderbuffers(1, &reflDepth);
    glDeleteTextures(1, &hdrTex); glDeleteTextures(1, &reflTex);
    glDeleteFramebuffers(kBloom, bloomFbo); glDeleteTextures(kBloom, bloomTex);

    glGenFramebuffers(1, &msFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, msFbo);
    glGenRenderbuffers(1, &msColor);
    glBindRenderbuffer(GL_RENDERBUFFER, msColor);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, 4, GL_RGBA16F, W, H);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, msColor);
    glGenRenderbuffers(1, &msDepth);
    glBindRenderbuffer(GL_RENDERBUFFER, msDepth);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, 4, GL_DEPTH_COMPONENT32F, W, H);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, msDepth);

    auto target = [](GLuint& fbo, GLuint tex) {
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    };
    hdrTex = makeTex(GL_RGBA16F, W, H);
    target(hdrFbo, hdrTex);
    reflTex = makeTex(GL_RGBA16F, W / 2, H / 2, true);
    target(reflFbo, reflTex);
    glGenRenderbuffers(1, &reflDepth);
    glBindRenderbuffer(GL_RENDERBUFFER, reflDepth);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT32F, W / 2, H / 2);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, reflDepth);
    for (int i = 0; i < kBloom; ++i) {
        bw[i] = std::max(1, W >> (i + 1)); bh[i] = std::max(1, H >> (i + 1));
        bloomTex[i] = makeTex(GL_RGBA16F, bw[i], bh[i]);
        target(bloomFbo[i], bloomTex[i]);
    }
}

void Gfx::uploadHair(Hair& h, const HairSim& sim) {
    const int N = sim.N, K = sim.K, M = (K - 1) * kSub + 1;
    const size_t total = (size_t)N * M;
    if (N != h.N || K != h.K) {
        std::vector<float> info(total * 2);
        for (size_t i = 0; i < total; ++i) {
            info[i * 2] = (float)(i % M) / (M - 1);
            info[i * 2 + 1] = sim.strands[i / M].rShade;
        }
        glBindBuffer(GL_ARRAY_BUFFER, h.info);
        glBufferData(GL_ARRAY_BUFFER, info.size() * sizeof(float), info.data(), GL_STATIC_DRAW);
        h.N = N; h.K = K;
    }
    h.verts.resize(total * 6);
    parallelFor(N, [&](int b, int e) {
        for (int s = b; s < e; ++s) {
            const Vec3* p = &sim.pos[(size_t)s * K];
            float* o = &h.verts[(size_t)s * M * 6];
            auto put = [&](Vec3 q, Vec3 d) { for (float f : {q.x, q.y, q.z, d.x, d.y, d.z}) *o++ = f; };
            for (int j = 0; j < K - 1; ++j) {
                Vec3 p0 = p[j ? j - 1 : 0], p1 = p[j], p2 = p[j + 1], p3 = p[std::min(j + 2, K - 1)];
                Vec3 c1 = p2 - p0, c2 = p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3, c3 = (p1 - p2) * 3.0f + p3 - p0;
                for (int u = 0; u < kSub; ++u) {
                    float t = (float)u / kSub;
                    put((p1 * 2.0f + c1 * t + c2 * (t * t) + c3 * (t * t * t)) * 0.5f, c1 + c2 * (2 * t) + c3 * (3 * t * t));
                }
            }
            put(p[K - 1], p[K - 1] - p[K - 2]);
        }
    });
    glBindBuffer(GL_ARRAY_BUFFER, h.dyn);
    glBufferData(GL_ARRAY_BUFFER, h.verts.size() * sizeof(float), h.verts.data(), GL_STREAM_DRAW);
    if (!sim.sigma.empty()) {
        const int G = HairSim::G;
        glBindTexture(GL_TEXTURE_3D, h.density);
        glTexSubImage3D(GL_TEXTURE_3D, 0, 0, 0, 0, G, G, G, GL_RED, GL_FLOAT, sim.sigma.data());
    }
}

void Gfx::frameUniforms(unsigned p, const Scene& s, const Mat4& vp, Vec3 eye, const Mat4& lightVP, float clip) {
    glUseProgram(p);
    setU(p, "uVP", vp);
    setU(p, "uCamPos", eye);
    setU(p, "uTime", s.time);
    setU(p, "uClip", clip);
    setU(p, "uLightVP", lightVP);
    setU(p, "uShadow", 1);
    setU(p, "uDensity", 0);
    setU(p, "uRefl", 2);
    float lp[12] = {}, lc[12] = {};
    for (size_t i = 0; i < 4 && i < s.lights.size(); ++i) {
        const Light& l = s.lights[i];
        lp[i * 3] = l.pos.x; lp[i * 3 + 1] = l.pos.y; lp[i * 3 + 2] = l.pos.z;
        lc[i * 3] = l.color.x; lc[i * 3 + 1] = l.color.y; lc[i * 3 + 2] = l.color.z;
    }
    glUniform3fv(loc(p, "uLPos"), 4, lp);
    glUniform3fv(loc(p, "uLCol"), 4, lc);
}

void Gfx::drawRobot(unsigned p, int i, const RobotView& r) {
    setU(p, "uFlash", r.flash);
    setU(p, "uPower", r.power);
    const GLint um = loc(p, "uModel");
    for (int b = 0; b < kBones; ++b) {
        // Right limbs reuse the left meshes, mirrored.
        bool right = b >= UpperArmL && (b - UpperArmL) % 2 == 1;
        const Gpu& g = (b == HandL || b == HandR) && r.openHands ? openHand[i] : parts[i][right ? b - 1 : b];
        if (!g.count) continue;
        const HeadPose& t = r.skel.b[b];
        Mat4 m = fromBasis(right ? -t.R.c0 : t.R.c0, t.R.c1, t.R.c2, t.t);
        glUniformMatrix4fv(um, 1, GL_FALSE, m.m);
        glBindVertexArray(g.vao);
        glDrawElements(GL_TRIANGLES, g.count, GL_UNSIGNED_INT, nullptr);
    }
}

void Gfx::drawHair(unsigned p, int i, const RobotView& r, float pxScale, bool cheap) {
    if (!r.hair || !r.hair->N) return;
    const Hair& h = hair[i];
    const float width = hairWidth;
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_3D, h.density);
    setU(p, "uWidth", width);
    setU(p, "uPxScale", pxScale);
    setU(p, "uHeadC", r.skel.b[Head].t);
    setU(p, "uCheap", cheap ? 1 : 0);
    setU(p, "uGridMin", r.hair->gridMin);
    setU(p, "uGridInv", 1.0f / (r.hair->cell * HairSim::G));
    setU(p, "uShadowK", 1e3f * width * 0.20f);
    setU(p, "uColor", h.color);
    setU(p, "uShine", h.shine);
    setU(p, "uFlash", r.flash);
    glBindVertexArray(h.vao);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, h.N * ((h.K - 1) * kSub + 1) - 1);
}

void Gfx::drawSolids(const Scene& s, const Mat4& vp, Vec3 eye, const Mat4& lightVP, bool mirror, float pxScale) {
    const float clip = mirror ? 0.0f : -1000.0f;
    // Sky first, without depth.
    glDisable(GL_DEPTH_TEST);
    glUseProgram(skyProg);
    Vec3 f = normalize(s.view.target - s.view.eye), rt = normalize(cross(f, {0, 1, 0})), up = cross(rt, f);
    float th = std::tan(s.view.fov * 0.5f), as = (float)W / H;
    if (mirror) { f.y = -f.y; rt.y = -rt.y; up.y = -up.y; }
    setU(skyProg, "uFwd", f);
    setU(skyProg, "uRight", rt * (th * as));
    setU(skyProg, "uUp", up * th);
    setU(skyProg, "uTime", s.time);
    glBindVertexArray(emptyVao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glEnable(GL_DEPTH_TEST);

    frameUniforms(meshProg, s, vp, eye, lightVP, clip);
    setU(meshProg, "uModel", Mat4{});
    setU(meshProg, "uFlash", 0.0f);
    setU(meshProg, "uPower", 1.0f);
    glBindVertexArray(stage.vao);
    glDrawElements(GL_TRIANGLES, stage.count, GL_UNSIGNED_INT, nullptr);
    for (int i = 0; i < 2; ++i) drawRobot(meshProg, i, s.robot[i]);
    frameUniforms(hairProg, s, vp, eye, lightVP, clip);
    for (int i = 0; i < 2; ++i) drawHair(hairProg, i, s.robot[i], pxScale, mirror);
}

void Gfx::draw(const Scene& s, int pxW, int pxH) {
    // On very dense displays, render a little below native resolution.
    float k = std::min(1.0f, (float)maxHeight / pxH);
    resize(std::max(16, (int)(pxW * k)), std::max(16, (int)(pxH * k)));
    for (int i = 0; i < 2; ++i) if (s.robot[i].hair) uploadHair(hair[i], *s.robot[i].hair);

    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);

    // Shadow map around the fighters.
    Vec3 c = (s.robot[0].skel.b[Pelvis].t + s.robot[1].skel.b[Pelvis].t) * 0.5f;
    c.y = 0.7f; c.z = 0;
    const float R = 3.6f;
    Mat4 lv = lookAt(c + kKeyDir * 10.0f, c, {0, 1, 0}), lp;
    lp.m[0] = lp.m[5] = 1 / R; lp.m[10] = -2.0f / 20; lp.m[14] = -1;
    Mat4 lightVP = mul(lp, lv);
    glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo);
    glViewport(0, 0, kShadow, kShadow);
    glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.5f, 2.0f);
    glUseProgram(depthProg);
    setU(depthProg, "uVP", lightVP);
    for (int i = 0; i < 2; ++i) drawRobot(depthProg, i, s.robot[i]);
    frameUniforms(hairDepthProg, s, lightVP, c + kKeyDir * 10.0f, lightVP, -1000);
    for (int i = 0; i < 2; ++i) drawHair(hairDepthProg, i, s.robot[i], 0.00022f, true);
    glDisable(GL_POLYGON_OFFSET_FILL);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, shadowTex);
    glActiveTexture(GL_TEXTURE0);

    const View& v = s.view;
    Mat4 proj = perspective(v.fov, (float)W / H, 0.05f, 200.0f);
    proj.m[8] += v.shiftX; proj.m[9] += v.shiftY;
    Mat4 vp = mul(proj, lookAt(v.eye, v.target, {0, 1, 0}));
    const float px = 2 * std::tan(v.fov * 0.5f) / H;

    // The world mirrored in the floor, half size.
    Mat4 flip;
    flip.m[5] = -1;
    Vec3 eyeM{v.eye.x, -v.eye.y, v.eye.z};
    glBindFramebuffer(GL_FRAMEBUFFER, reflFbo);
    glViewport(0, 0, W / 2, H / 2);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    drawSolids(s, mul(vp, flip), eyeM, lightVP, true, px * 2);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, reflTex);
    glGenerateMipmap(GL_TEXTURE_2D);
    glActiveTexture(GL_TEXTURE0);

    glBindFramebuffer(GL_FRAMEBUFFER, msFbo);
    glViewport(0, 0, W, H);
#ifndef __EMSCRIPTEN__
    glEnable(GL_MULTISAMPLE);
#endif
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    drawSolids(s, vp, v.eye, lightVP, false, px);
    frameUniforms(floorProg, s, vp, v.eye, lightVP, -1000);
    setU(floorProg, "uRes", (float)W, (float)H);
    glBindVertexArray(emptyVao);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

    if (!s.sprites.empty()) {
        Vec3 f = normalize(v.target - v.eye), rt = normalize(cross(f, {0, 1, 0})), up = cross(rt, f);
        std::vector<float> d;
        d.reserve(s.sprites.size() * 66);
        for (const Sprite& q : s.sprites) {
            Vec3 a = rt * q.w, b = up * q.h;
            if (q.kind == 1) {   // streak along its axis
                b = normalize(q.axis) * q.h;
                a = normalize(cross(b, v.eye - q.pos)) * q.w;
            } else if (q.kind == 2 || (q.kind == 3 && length(q.axis) > 0.1f)) {   // free-standing card facing its axis
                Vec3 n = normalize(q.axis);
                a = normalize(cross(n, std::fabs(n.y) < 0.95f ? Vec3(0, 1, 0) : Vec3(1, 0, 0)));
                b = cross(n, a) * q.h;
                a = a * q.w;
            }
            const float uv[6][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, -1}, {1, 1}, {-1, 1}};
            for (auto& t : uv) {
                Vec3 p = q.pos + a * t[0] + b * t[1];
                d.insert(d.end(), {p.x, p.y, p.z, t[0], t[1], q.color.x, q.color.y, q.color.z, q.alpha, (float)q.kind, q.seed});
            }
        }
        glUseProgram(spriteProg);
        setU(spriteProg, "uVP", vp);
        setU(spriteProg, "uTime", s.time);
        glBindVertexArray(spriteVao);
        glBindBuffer(GL_ARRAY_BUFFER, spriteVbo);
        glBufferData(GL_ARRAY_BUFFER, d.size() * sizeof(float), d.data(), GL_STREAM_DRAW);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        glDrawArrays(GL_TRIANGLES, 0, (GLsizei)(d.size() / 11));
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
    }

    glBindFramebuffer(GL_READ_FRAMEBUFFER, msFbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, hdrFbo);
    glBlitFramebuffer(0, 0, W, H, 0, 0, W, H, GL_COLOR_BUFFER_BIT, GL_NEAREST);

    // Bloom: shrink the bright parts step by step, then add them back up.
    glDisable(GL_DEPTH_TEST);
    glBindVertexArray(emptyVao);
    glUseProgram(downProg);
    setU(downProg, "uTex", 0);
    for (int i = 0; i < kBloom; ++i) {
        glBindFramebuffer(GL_FRAMEBUFFER, bloomFbo[i]);
        glViewport(0, 0, bw[i], bh[i]);
        glBindTexture(GL_TEXTURE_2D, i ? bloomTex[i - 1] : hdrTex);
        setU(downProg, "uPx", 1.0f / (i ? bw[i - 1] : W), 1.0f / (i ? bh[i - 1] : H));
        setU(downProg, "uFirst", i ? 0.0f : 1.0f);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    glUseProgram(upProg);
    setU(upProg, "uTex", 0);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    for (int i = kBloom - 1; i > 0; --i) {
        glBindFramebuffer(GL_FRAMEBUFFER, bloomFbo[i - 1]);
        glViewport(0, 0, bw[i - 1], bh[i - 1]);
        glBindTexture(GL_TEXTURE_2D, bloomTex[i]);
        setU(upProg, "uPx", 0.75f / bw[i], 0.75f / bh[i]);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    glDisable(GL_BLEND);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, pxW, pxH);
    glUseProgram(finalProg);
    setU(finalProg, "uTex", 0);
    setU(finalProg, "uBloom", 1);
    setU(finalProg, "uDim", s.dim);
    setU(finalProg, "uWhite", s.white);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, bloomTex[0]);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, hdrTex);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
}
