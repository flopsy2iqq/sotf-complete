// valley_echo on the game's own shots and axes: the echo comes when it has had the
// time, only from slopes that are there, and never where nothing would answer.
#include "../src/features/sound_space.h"

#include <chrono>

#include "sound_valley.h"

using namespace sc;
using namespace sc_test;

namespace {

constexpr Vec3 kHand{0.2f, -0.3f, 1.2f};

struct Heard {
    Levels before, echo;
};
// A shot at 170 m from a cliff: the echo is due after 1.0 s.
Heard Shoot(Valley& v, const char* path) {
    v.Run(5);
    v.Play(path, kHand);
    Heard h;
    h.before = v.Peak(0.9f);
    h.echo = v.Peak(0.9f);
    return h;
}

}  // namespace

TEST(ValleyEcho_AShotComesBackFromACliff) {
    Valley v;
    if (!v.Start("valley_echo", {kPistol, kAxe, kTreeLands, kBomb})) return;
    for (const char* path : {kPistol, kBomb, kTreeLands}) {
        v.cliffs.clear();
        v.Switch("valley_echo", false);
        v.Switch("valley_echo", true);
        const Heard plain = Shoot(v, path);
        v.cliffs = {{{0, 0, 1}, 170}};
        v.Switch("valley_echo", false);
        v.Switch("valley_echo", true);
        const Heard valley = Shoot(v, path);
        std::printf("  %s\n", path);
        plain.before.Print("the sound");
        valley.before.Print("the sound before a cliff");
        plain.echo.Print("a second later, in a plain");
        valley.echo.Print("a second later, before a cliff");
        CHECK(std::fabs(valley.before.all - plain.before.all) < 5);
        if (path == kPistol) CHECK(valley.echo.all > plain.echo.all + 6);
        CHECK(valley.echo.all > -32);
        CHECK(valley.echo.all < valley.before.all - 8);
        if (path == kPistol) CHECK(valley.echo.High() < valley.before.High() - 30);  // dull
    }
}

TEST(ValleyEcho_AnAxeInAClearing) {
    Valley v;
    if (!v.Start("valley_echo", {kAxe})) return;
    v.cliffs = {{{0, 0, 1}, 85}};  // half a second there and back
    v.Switch("valley_echo", false);
    v.Switch("valley_echo", true);
    v.Run(2);
    v.Play(kAxe, kHand);
    const Levels blow = v.Peak(0.4f);
    CHECK_EQ(v.Instances(kAxe), 2);
    const Levels after = v.Peak(0.6f);
    blow.Print("an axe hits a tree");
    after.Print("its echo from 85 m");
    CHECK(after.all > -34);
    // Two people at one tree: not an echo for every blow.
    v.Run(4);
    CHECK_EQ(v.Instances(kAxe), 0);
    for (int i = 0; i < 3; ++i) v.Play(kAxe, kHand);
    CHECK_EQ(v.Instances(kAxe), 4);
}

TEST(ValleyEcho_NothingAnswersWhereNothingWould) {
    Valley v;
    if (!v.Start("valley_echo", {kPistol, kAxe})) return;
    const auto echoes = [&](const char* path, Vec3 at, float upgrade = 0) {
        v.Switch("valley_echo", false);
        v.Switch("valley_echo", true);
        v.Run(1.5f);
        v.Play(path, at, upgrade);
        const int n = v.Instances(path) - 1;
        std::printf("  %d echoes\n", n);
        v.Run(8);
        CHECK_EQ(v.Instances(path), 0);  // all have ended
        return n;
    };
    CHECK_EQ(echoes(kPistol, kHand), 0);  // a plain
    v.cliffs = {{{0, 0, 1}, 170}, {{-1, 0, 0}, 320}};
    CHECK_EQ(echoes(kPistol, kHand), 2);
    CHECK_EQ(echoes(kPistol, kHand, 0.2f), 0);  // a silencer
    CHECK_EQ(echoes(kPistol, {0, 0, 160}), 0);  // too far to be worth it
    v.trees = 60;  // a dense forest
    CHECK_EQ(echoes(kPistol, kHand), 0);
    v.trees = 8;
    CHECK_EQ(echoes(kPistol, kHand), 2);
    v.game.frame.inCave = true;
    CHECK_EQ(echoes(kPistol, kHand), 0);
    v.game.frame.inCave = false;
    v.game.frame.underwater = true;
    CHECK_EQ(echoes(kPistol, kHand), 0);
    v.game.frame.underwater = false;
    v.cliffs = {{{0, 0, 1}, 20, 8}};  // the wall of a house is no hill
    CHECK_EQ(echoes(kPistol, kHand), 0);
}

TEST(ValleyEcho_LooksOnlyWhenOneHasWalked) {
    Valley v;
    if (!v.Start("valley_echo")) return;
    v.cliffs = {{{0, 0, 1}, 170}};
    v.Run(3);
    v.rays = 0;
    v.Run(2);
    CHECK_EQ(v.rays, 0);
    v.game.frame.cameraPos = {0, 0, 16};
    v.Run(3);
    std::printf("  %d rays to look around\n", v.rays);
    CHECK(v.rays > 40 && v.rays < 60);
}

TEST(ValleyEcho_LeavesNothing) {
    Valley v;
    if (!v.Start("valley_echo", {kPistol})) return;
    v.cliffs = {{{0, 0, 1}, 170}, {{-1, 0, 0}, 320}};
    for (int i = 0; i < 10; ++i) {
        v.Switch("valley_echo", true);
        v.Run(1.3f);
        v.Play(kPistol, kHand);
        v.Run(i % 2 ? 0.3f : 1.3f);  // while it waits, and while it sounds
        CHECK(v.Runs("valley_echo"));
        v.Switch("valley_echo", false);
        v.Run(0.1f);
    }
    v.Run(6);
    CHECK_EQ(v.Instances(kPistol), 0);
    v.Switch("valley_echo", true);
    v.Run(1.3f);
    v.Play(kPistol, kHand);
    v.game.LeaveWorld();
    v.Run(6);
    CHECK_EQ(v.Instances(kPistol), 0);
}

// What only happens in one frame must not be missed when the runner thinks that a
// feature is dear and runs it less often.
TEST(ValleyEcho_AnswersAlsoWhenTimeIsShort) {
    Valley v;
    if (!v.Start("valley_echo", {kPistol})) return;
    v.cliffs = {{{0, 0, 1}, 170}};
    v.Switch("valley_echo", false);
    v.Switch("valley_echo", true);
    // A clock on which every tick of a feature takes 5 ms.
    static double seconds;
    seconds = 1000;
    runner::SetClockForTest([] { return seconds += 0.005; });
    v.Run(30);
    int answered = 0;
    for (int i = 0; i < 6; ++i) {
        v.Play(kPistol, kHand);
        v.Run(0.1f);
        answered += v.Instances(kPistol) == 2;
        v.Run(8);
    }
    std::printf("  %d of 6 shots answered\n", answered);
    CHECK_EQ(answered, 6);
    for (const char* id : {"valley_echo", "far_sounds", "stunned_ears", "gun_smoke", "startled_crows"})
        CHECK(Feature::Find(id)->Info().everyFrame);
}

TEST(ValleyEcho_AndItsNeighboursCostLittle) {
    Valley v;
    if (!v.Start("valley_echo", {kPistol})) return;
    constexpr const char* kAll[] = {"valley_echo", "far_sounds", "stunned_ears", "hit_weight", "heartbeat"};
    v.cliffs = {{{0, 0, 1}, 170}};
    const auto perTick = [&](bool on) {
        for (const char* id : kAll) v.Switch(id, on);
        v.Run(3);
        const auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < 2000; ++i) {
            v.game.Ticks(1, 0.016f);
            if (i % 50 == 0) v.bench.Update(1);
        }
        return std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count() / 2000;
    };
    const double off = perTick(false), on = perTick(true);
    for (const char* id : kAll) CHECK(v.Runs(id));
    std::printf("  five features: %.0f us per tick, the fake game's %.0f included\n", on, off);
    CHECK(on - off < 200);
}
