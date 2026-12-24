// All sound is synthesised at start-up: effects and a looping music track.
#pragma once
#include <SDL3/SDL.h>
#include <vector>

enum class Sfx { Whoosh, HitLight, HitHeavy, Block, Blast, Clash, Jump, Land, Fall, Rise, Spin, Gong, Bell, Fight, Blip, Select, kCount };

class Audio {
public:
    bool init();
    void quit();
    void play(Sfx s, float gain = 1, float pan = 0, float pitch = 1);
    void setMuted(bool m);
    bool isMuted() const { return muted; }
    void setMusicGain(float g);

private:
    struct Voice { const std::vector<float>* s = nullptr; double at = 0; float l = 0, r = 0, rate = 1; } voices[24];
    std::vector<float> bank[(int)Sfx::kCount], music;   // mono; music is interleaved stereo
    size_t musicAt = 0;
    float musicGain = 0.5f, musicNow = 0;
    bool muted = false;
    SDL_AudioStream* stream = nullptr;
    static void SDLCALL feed(void* self, SDL_AudioStream* st, int need, int total);
    void compose();
};
