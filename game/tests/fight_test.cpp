// Drives the fight rules with scripted button presses and checks the outcome.
#include <cstdio>
#include <functional>

#include "../fight.h"

namespace {
int failures = 0;
void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    failures += !ok;
}
Match start(float gap) {
    Match m;
    m.cpu[0] = m.cpu[1] = false;
    m.newMatch();
    while (m.phase != Phase::Fight) m.advance(0, 0);
    m.f[0].x = m.f[0].prevX = -gap / 2;
    m.f[1].x = m.f[1].prevX = gap / 2;
    m.advance(0, 0);
    return m;
}
void hold(Match& m, unsigned a, unsigned b, int ticks) { while (ticks--) m.advance(a, b); }
// Advances until the condition holds; false if it never does.
bool until(Match& m, unsigned a, unsigned b, int limit, const std::function<bool()>& f) {
    while (limit--) { m.advance(a, b); if (f()) return true; }
    return false;
}
}  // namespace

int main() {
    const unsigned F = kRight, B = kLeft, D = kDown;
    const char* names[] = {"jab", "heavy punch", "light kick", "heavy kick"};
    for (int k = 0; k < 4; ++k)
        for (bool low : {false, true}) {
            Match m = start(0.85f);
            if (low) hold(m, D, 0, 14);
            hold(m, (kLP << k) | (low ? D : 0u), 0, 2);
            char t[64];
            std::snprintf(t, sizeof t, "%s%s connects up close", low ? "crouching " : "", names[k]);
            check(until(m, low ? D : 0u, 0, 40, [&] { return m.f[1].hp < 1000; }), t);
        }
    {
        Match m = start(3);
        hold(m, kHK, 0, 2); hold(m, 0, 0, 50);
        check(m.f[1].hp == 1000, "kick misses from far away");
    }
    {
        Match m = start(0.9f);
        hold(m, 0, F, 0);
        hold(m, kHP, F, 40);   // for the fighter on the right, holding right is holding back
        check(m.f[1].hp == 1000, "standing block stops a punch");
        m = start(0.9f);
        hold(m, D, 0, 12); hold(m, D | kLK, F, 30);
        check(m.f[1].hp < 1000, "standing block loses to a low kick");
        m = start(0.9f);
        hold(m, D, F | D, 12); hold(m, D | kLK, F | D, 30);
        check(m.f[1].hp == 1000, "crouching block stops a low kick");
    }
    for (int side : {0, 1}) {
        const unsigned f = side ? B : F, b = side ? F : B;
        auto play = [&](Match& m, std::initializer_list<unsigned> steps) {
            for (unsigned s : steps) hold(m, side ? 0 : s, side ? s : 0, 3);
        };
        Match m = start(3);
        play(m, {D, D | f, f, f | kLP});
        check(m.f[side].move == mBlast && m.f[side].st == St::Attack, side ? "blast motion (right side)" : "blast motion (left side)");
        check(until(m, 0, 0, 90, [&] { return m.f[1 - side].hp < 1000; }), "blast reaches the opponent");
        m = start(3);
        play(m, {f, D, D | f | kHP});
        check(m.f[side].move == mRise, "uppercut motion");
        check(until(m, 0, 0, 30, [&] { return m.f[side].y > 0.8f; }), "uppercut leaves the ground");
        check(until(m, 0, 0, 120, [&] { return m.f[side].st == St::Idle && m.f[side].y == 0; }), "uppercut lands and recovers");
        m = start(1.6f);
        play(m, {D, D | b, b, b | kLK});
        check(m.f[side].move == mSpin, "spin kick motion");
        check(until(m, 0, 0, 60, [&] { return m.f[1 - side].hp < 1000; }), "spin kick connects");
        check(until(m, 0, 0, 120, [&] { return m.f[side].st == St::Idle && m.f[side].y == 0; }), "spin kick recovers");
    }
    {
        Match m = start(0.9f);
        hold(m, kHP, 0, 2);
        until(m, 0, 0, 30, [&] { return m.f[1].hp < 1000; });
        hold(m, kSpecial, 0, 2);
        bool cancelled = until(m, 0, 0, 20, [&] { return m.f[0].move == mBlast; });
        check(cancelled, "a punch that hits cancels into a special");
        until(m, 0, 0, 60, [&] { return m.f[1].comboTaken >= 2; });
        check(m.comboShown[0] >= 2, "and the two hits count as a combo");
    }
    {
        Match m = start(1.2f);
        hold(m, kUp | F, 0, 6);
        check(until(m, 0, 0, 60, [&] { return m.f[0].x > m.f[1].x + 0.1f; }), "jump crosses over the opponent");
        hold(m, 0, 0, 60);
        check(m.f[0].facing == -1 && m.f[1].facing == 1, "both turn to face each other");
        m = start(1.0f);
        hold(m, kUp, 0, 3); hold(m, 0, 0, 28); hold(m, kHK, 0, 2);
        check(until(m, 0, 0, 30, [&] { return m.f[1].hp < 1000; }) || m.f[0].move == mJK, "jump attack comes out");
    }
    {
        Match m = start(3);
        float x = m.f[0].x;
        hold(m, F, 0, 3); hold(m, 0, 0, 3); hold(m, F, 0, 2);
        check(m.f[0].st == St::Dash, "double tap dashes");
        hold(m, 0, 0, 20);
        check(m.f[0].x > x + 0.6f, "dash covers ground");
        hold(m, B, 0, 400);
        check(m.f[0].x >= -Match::kStage, "stage edge holds");
    }
    {
        Match m = start(1);
        m.f[1].hp = 5;
        hold(m, kHP, 0, 2);
        check(until(m, 0, 0, 40, [&] { return m.phase == Phase::KO; }) && m.f[0].wins == 1, "knock-out wins the round");
        check(until(m, 0, 0, 900, [&] { return m.round == 2 && m.phase == Phase::Fight; }) && m.f[1].hp == 1000, "round 2 starts fresh");
        m.f[0].x = -0.5f; m.f[1].x = 0.5f; m.f[1].hp = 5;
        hold(m, kHP, 0, 2);
        check(until(m, 0, 0, 900, [&] { return m.phase == Phase::MatchEnd; }) && m.winner == 0, "two rounds win the match");
        m = start(3);
        m.f[0].hp = 900; m.timer = 5;
        check(until(m, 0, 0, 900, [&] { return m.phase == Phase::KO; }) && m.winner == 1, "time up goes to the healthier fighter");
    }
    std::printf("%d failure(s)\n", failures);
    return failures != 0;
}
