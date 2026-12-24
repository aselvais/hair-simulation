// Fighting-game rules. No graphics or sound here: advance() runs one 1/60 s tick and
// reports what happened through `events`; the renderer reads poses and positions.
#pragma once
#include <cstdint>
#include <vector>
#include "skeleton.h"

enum Btn : unsigned {
    kUp = 1, kDown = 2, kLeft = 4, kRight = 8,
    kLP = 16, kHP = 32, kLK = 64, kHK = 128,
    kSpecial = 256   // one-button specials: alone = projectile, + forward = uppercut, + back = spin kick
};

enum class St { Idle, Walk, Crouch, PreJump, Jump, Land, Dash, BackDash, Attack, Guard, BlockStun, HitStun, Launch, Down, GetUp, Win, Lose };
enum MoveId { mLP, mHP, mLK, mHK, mCLP, mCHP, mCLK, mCHK, mJP, mJK, mBlast, mRise, mSpin, kMoves };

struct Fighter {
    float x = 0, y = 0, vx = 0, vy = 0;   // metres, metres per second
    int facing = 1;
    float turn = 0;                        // 0 = facing +x, 1 = facing -x, in between while turning
    St st = St::Idle;
    int t = 0;                             // ticks in this state
    int move = -1;
    bool hitDone = false;
    int stun = 0;
    bool crouching = false, lowHit = false;
    int invuln = 0;
    int jumpDir = 0;
    bool airUsed = false;
    float hp = 1000, hpShown = 1000;
    int wins = 0;
    int comboTaken = 0;                    // hits in the combo she is currently suffering
    float walkPhase = 0;
    float flash = 0;                       // white hit flash, fades out
    float charge = 0;                      // glow in the hands while preparing a projectile

    Pose pose, entry;                      // current pose; pose when the state began
    // Previous tick, for smooth slow motion.
    Pose prevPose;
    float prevX = 0, prevY = 0, prevTurn = 0;

    // Input.
    unsigned held = 0, last = 0;
    int buffer[4] = {99, 99, 99, 99};      // ticks since each attack button was pressed
    int specialBuf = 99;
    uint8_t dirs[32] = {};                 // recent directions relative to facing (bit 1 fwd, 2 back, 4 down, 8 up)
    int dirPos = 0, tapFwd = 99, tapBack = 99;

    bool grounded() const { return y <= 0.0001f; }
    bool airborneState() const { return st == St::Jump || st == St::Launch || !grounded(); }
    // alpha: 0 = previous tick, 1 = this tick.
    Skeleton skeleton(float alpha = 1) const;
};

struct Projectile { bool on = false; float x = 0, y = 0, vx = 0, prevX = 0; int age = 0; };

enum class Ev { Whoosh, Hit, Block, Blast, Clash, Jump, Land, Fall, KO, Round, Fight, Win, Rise, Spin, TimeUp, Perfect };
struct Event { Ev type; int who; Vec3 pos; float power; };

enum class Phase { Intro, Fight, KO, RoundEnd, MatchEnd };

class Match {
public:
    static constexpr float kStage = 4.3f;   // half width
    static constexpr int kRoundTicks = 99 * 45;
    Fighter f[2];
    Projectile shot[2];
    Phase phase = Phase::Intro;
    int phaseT = 0, round = 1, timer = kRoundTicks, winner = -1;   // winner of the round / match, 2 = draw
    int hitstop = 0;
    int comboShown[2] = {0, 0}, comboT[2] = {99, 99};              // combo landed by each fighter
    bool cpu[2] = {false, true};
    int cpuLevel = 1;                                              // 0 easy, 1 normal, 2 hard
    std::vector<Event> events;

    void newMatch();
    void newRound();
    void advance(unsigned in0, unsigned in1);
    float timeScale() const;                                       // slow motion after a KO

    void enter(int i, St s, int move = -1);   // public for the test harness

private:
    uint32_t rng = 0x1234567;
    struct Brain { int wait = 0, hold = 0; unsigned keys = 0; int seen = -1, react = 0; bool guard = false, guardLow = false; } brain[2];

    float rnd() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (rng >> 8) / 16777216.0f; }
    unsigned think(int i);
    void readInput(int i, unsigned in, bool allow);
    void act(int i);
    void animate(int i);
    void physics(int i);
    void pushApart();
    void attacks(int i);
    void shots();
    void strike(int att, int def, int move, Vec3 at, bool projectile);
    bool startMove(int i, bool cancel);
};
