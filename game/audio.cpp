#include "audio.h"

#include <algorithm>
#include <cmath>
#include <functional>

namespace {
constexpr int SR = 44100;
constexpr float TAU = 6.2831853f;
uint32_t seed = 99;
float noise() { seed = seed * 1664525u + 1013904223u; return (int32_t)seed / 2147483648.0f; }

std::vector<float> render(float secs, const std::function<float(float)>& fn) {
    std::vector<float> o((size_t)(secs * SR));
    for (size_t i = 0; i < o.size(); ++i) {
        float t = (float)i / SR;
        o[i] = fn(t) * std::min(1.0f, (secs - t) * 60);
    }
    return o;
}
struct LP { float y = 0; float operator()(float x, float hz) { y += (x - y) * (1 - std::exp(-TAU * hz / SR)); return y; } };
struct BP {   // state-variable band-pass
    float lo = 0, bd = 0;
    float operator()(float x, float hz, float q) {
        float f = 2 * std::sin(3.14159f * std::min(hz, 9000.0f) / SR);
        lo += f * bd;
        float hi = x - lo - q * bd;
        bd += f * hi;
        return bd;
    }
};
float metal(float t, float f, float decay) {   // inharmonic ring
    static const float r[6] = {1, 1.47f, 2.09f, 2.56f, 3.41f, 4.62f};
    float s = 0;
    for (int i = 0; i < 6; ++i) s += std::sin(TAU * f * r[i] * t) * std::exp(-t * decay * (1 + i * 0.45f)) / (1 + i * 0.4f);
    return s * 0.4f;
}
float thump(float t, float f0, float f1, float k, float decay) {   // falling sine
    return std::sin(TAU * (f1 * t + (f0 - f1) / k * (1 - std::exp(-k * t)))) * std::exp(-t * decay);
}
}  // namespace

bool Audio::init() {
    auto set = [&](Sfx s, float secs, std::function<float(float)> f) { bank[(int)s] = render(secs, f); };
    { BP b; set(Sfx::Whoosh, 0.22f, [b](float t) mutable { return b(noise(), 700 + 2600 * std::sin(t * 14), 0.5f) * std::sin(t / 0.22f * 3.14f) * 0.45f; }); }
    { LP l; set(Sfx::HitLight, 0.28f, [l](float t) mutable { return l(noise(), 5200) * std::exp(-t * 55) * 1.1f + thump(t, 260, 90, 40, 22) * 0.8f + metal(t, 640, 26) * 0.35f; }); }
    { LP l; set(Sfx::HitHeavy, 0.60f, [l](float t) mutable { return std::tanh(l(noise(), 3600) * std::exp(-t * 26) * 1.6f + thump(t, 190, 42, 22, 8) * 1.5f + metal(t, 410, 11) * 0.45f); }); }
    set(Sfx::Block, 0.35f, [](float t) { return metal(t, 980, 15) * 0.7f + noise() * std::exp(-t * 80) * 0.5f; });
    { BP b; LP l; set(Sfx::Blast, 0.85f, [b, l](float t) mutable {
        float saw = std::fmod(t * (90 + 260 * std::exp(-t * 5)), 1.0f) * 2 - 1;
        return std::tanh((l(saw, 1800) * 0.8f + b(noise(), 500 + 2400 * std::exp(-t * 4), 0.4f) * 0.7f + thump(t, 300, 60, 14, 6)) * std::exp(-t * 3.6f)); }); }
    { LP l; set(Sfx::Clash, 0.7f, [l](float t) mutable { return std::tanh((l(noise(), 6000 * std::exp(-t * 6) + 200) * 2 + thump(t, 240, 40, 12, 5)) * std::exp(-t * 6)); }); }
    { BP b; set(Sfx::Jump, 0.20f, [b](float t) mutable { return b(noise(), 400 + 5000 * t, 0.5f) * std::exp(-t * 12) * 0.4f + std::sin(TAU * (180 + 900 * t) * t) * std::exp(-t * 20) * 0.12f; }); }
    { LP l; set(Sfx::Land, 0.18f, [l](float t) mutable { return l(noise(), 900) * std::exp(-t * 35) * 1.1f + thump(t, 120, 60, 30, 28) * 0.7f; }); }
    { LP l; set(Sfx::Fall, 0.65f, [l](float t) mutable { return std::tanh(l(noise(), 1300) * std::exp(-t * 16) * 1.8f + thump(t, 130, 36, 20, 8) * 1.4f + metal(t, 300, 14) * 0.35f); }); }
    { BP b; set(Sfx::Rise, 0.50f, [b](float t) mutable { return b(noise(), 500 + 5200 * t, 0.35f) * std::exp(-t * 4) * 0.55f + std::sin(TAU * (160 * t + 700 * t * t)) * std::exp(-t * 7) * 0.3f; }); }
    { BP b; set(Sfx::Spin, 0.72f, [b](float t) mutable { return b(noise(), 900 + 1500 * std::fabs(std::sin(t * 15.7f)), 0.4f) * std::fabs(std::sin(t * 15.7f)) * 0.55f; }); }
    set(Sfx::Gong, 3.2f, [](float t) { return std::tanh(metal(t, 98, 1.0f) * 1.3f + metal(t, 147.6f, 1.4f) * 0.7f + thump(t, 160, 50, 18, 5)); });
    set(Sfx::Bell, 1.3f, [](float t) { return metal(t, 523, 3.4f) * 0.6f + metal(t, 784, 4.0f) * 0.35f; });
    { LP l; set(Sfx::Fight, 0.9f, [l](float t) mutable { return std::tanh(thump(t, 220, 55, 12, 4) * 1.6f + l(noise(), 2400) * std::exp(-t * 14) + metal(t, 262, 5) * 0.4f); }); }
    set(Sfx::Blip, 0.07f, [](float t) { return std::sin(TAU * 880 * t) * std::exp(-t * 50) * 0.4f; });
    set(Sfx::Select, 0.35f, [](float t) { return (std::sin(TAU * 587 * t) + (t > 0.07f ? std::sin(TAU * 880 * t) : 0)) * std::exp(-t * 10) * 0.28f; });
    compose();

    SDL_AudioSpec spec{SDL_AUDIO_F32, 2, SR};
    stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, feed, this);
    if (!stream) return false;   // no sound card: the game still runs
    SDL_ResumeAudioStreamDevice(stream);
    return true;
}

// 16 bars at 132 bpm in a Japanese "in" scale: drums, bass, plucked lead, low pad.
void Audio::compose() {
    const float beat = 60.0f / 132, s16 = beat / 4;
    const size_t len = (size_t)(16 * 4 * beat * SR);
    music.assign(len * 2, 0);
    auto add = [&](float at, const std::vector<float>& s, float g, float pan) {
        size_t o = (size_t)(at * SR);
        for (size_t i = 0; i < s.size(); ++i) {
            size_t k = (o + i) % len;   // tails wrap so the loop is seamless
            music[k * 2] += s[i] * g * (1 - pan);
            music[k * 2 + 1] += s[i] * g * (1 + pan);
        }
    };
    const int scale[5] = {0, 1, 5, 7, 8};
    auto hz = [&](int root, int deg) {
        int oct = (int)std::floor(deg / 5.0f);
        return 440.0f * std::pow(2.0f, (root + 12 * oct + scale[deg - oct * 5] - 69) / 12.0f);
    };
    LP l1, l2;
    auto taiko = render(0.6f, [&](float t) { return thump(t, 150, 52, 18, 7) + l1(noise(), 1500) * std::exp(-t * 45) * 0.6f; });
    auto rim = render(0.12f, [&](float t) { return metal(t, 830, 60) * 0.8f + l2(noise(), 5000) * std::exp(-t * 90); });
    BP hb;
    auto hat = render(0.06f, [&](float t) { return hb(noise(), 8500, 0.7f) * std::exp(-t * 80); });
    auto pluck = [&](float f, float secs) {   // Karplus-Strong string
        int n = std::max(2, (int)(SR / f));
        std::vector<float> d(n);
        float prev = 0;
        for (float& x : d) { x = noise() * 0.6f + prev * 0.4f; prev = x; }
        int i = 0;
        return render(secs, [&](float) { int j = (i + 1) % n; float y = d[i]; d[i] = (d[i] + d[j]) * 0.4985f; i = j; return y; });
    };
    auto bass = [&](float f) {
        LP a, b;
        return render(s16 * 1.8f, [=](float t) mutable {
            float saw = std::fmod(t * f, 1.0f) * 2 - 1 + 0.6f * (std::fmod(t * f * 1.007f, 1.0f) * 2 - 1);
            float c = 180 + 1500 * std::exp(-t * 18);
            return b(a(saw, c), c) * std::exp(-t * 5);
        });
    };
    const int roots[8] = {50, 50, 46, 48, 50, 50, 43, 45};   // D D Bb C  D D G A
    const char* kick = "x..x..x...x..x..", *rims = "....x..x....x.xx";
    const int leadA[16] = {5, -9, 7, 8, -9, 7, 5, -9, 4, -9, 5, -9, 3, 2, -9, -9};
    const int leadB[16] = {10, -9, 9, 8, -9, 9, -9, 7, 8, -9, 7, 5, -9, 7, 8, -9};
    for (int bar = 0; bar < 16; ++bar) {
        float t0 = bar * 4 * beat;
        int root = roots[bar / 2];
        for (int k = 0; k < 16; ++k) {
            float t = t0 + k * s16;
            if (kick[k] == 'x') add(t, taiko, k == 0 ? 0.62f : 0.44f, -0.1f);
            if (rims[k] == 'x' && bar >= 2) add(t, rim, 0.16f, 0.35f);
            if (bar >= 4) add(t, hat, k % 4 == 2 ? 0.20f : 0.08f, -0.3f);
            if (bar % 4 == 3 && k >= 12) add(t, taiko, 0.3f + 0.08f * (k - 12), 0.2f);
            if (k % 2 == 0 || k == 7 || k == 15) add(t, bass(440 * std::pow(2.0f, (root - 24 + (k == 7 || k == 14 ? 12 : 0) - 69) / 12.0f)), 0.34f, 0);
            int deg = (bar % 4 < 2 ? leadA : leadB)[k];
            if (bar >= 4 && deg > -9 && !(bar >= 12 && k % 4 == 3)) add(t, pluck(hz(62, deg), 0.9f), 0.26f, 0.25f);
            if (bar >= 8 && k % 4 == 2) add(t, pluck(hz(50, (k + bar) % 7), 0.7f), 0.20f, -0.45f);
        }
        if (bar % 2 == 0) {
            float f = 440 * std::pow(2.0f, (root - 12 - 69) / 12.0f);
            LP a;
            add(t0, render(8 * beat, [=](float t) mutable {
                float s = 0;
                for (float m : {1.0f, 1.498f, 2.004f}) s += std::fmod(t * f * m, 1.0f) * 2 - 1;
                return a(s, 420 + 160 * std::sin(t * 1.1f)) * std::min(1.0f, t * 1.5f) * std::min(1.0f, (8 * beat - t) * 2);
            }), 0.10f, 0);
        }
    }
    for (float& x : music) x = std::tanh(x * 0.95f);
}

void Audio::feed(void* self, SDL_AudioStream* st, int need, int) {
    Audio& a = *(Audio*)self;
    float buf[1024];
    while (need > 0) {
        int frames = std::min(need / 8 + 1, 512);
        for (int i = 0; i < frames; ++i) {
            a.musicNow += (a.musicGain - a.musicNow) * 0.00012f;
            float l = a.music[a.musicAt * 2] * a.musicNow, r = a.music[a.musicAt * 2 + 1] * a.musicNow;
            a.musicAt = (a.musicAt + 1) % (a.music.size() / 2);
            for (Voice& v : a.voices) {
                if (!v.s) continue;
                size_t k = (size_t)v.at;
                if (k + 1 >= v.s->size()) { v.s = nullptr; continue; }
                float f = (float)(v.at - k), s = (*v.s)[k] * (1 - f) + (*v.s)[k + 1] * f;
                l += s * v.l;
                r += s * v.r;
                v.at += v.rate;
            }
            float g = a.muted ? 0.0f : 0.8f;
            buf[i * 2] = std::tanh(l) * g;
            buf[i * 2 + 1] = std::tanh(r) * g;
        }
        SDL_PutAudioStreamData(st, buf, frames * 8);
        need -= frames * 8;
    }
}

void Audio::play(Sfx s, float gain, float pan, float pitch) {
    if (!stream) return;
    SDL_LockAudioStream(stream);
    Voice* best = &voices[0];
    for (Voice& v : voices) { if (!v.s) { best = &v; break; } if (v.at > best->at) best = &v; }
    pan = std::clamp(pan, -0.8f, 0.8f);
    *best = {&bank[(int)s], 0, gain * (1 - pan) * 0.7f, gain * (1 + pan) * 0.7f, pitch};
    SDL_UnlockAudioStream(stream);
}
void Audio::setMuted(bool m) { if (stream) SDL_LockAudioStream(stream); muted = m; if (stream) SDL_UnlockAudioStream(stream); }
void Audio::setMusicGain(float g) { if (stream) SDL_LockAudioStream(stream); musicGain = g; if (stream) SDL_UnlockAudioStream(stream); }
void Audio::quit() { if (stream) SDL_DestroyAudioStream(stream); stream = nullptr; }
