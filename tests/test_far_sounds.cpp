// far_sounds: the bang follows the flash, dull, explosions carry on where the game
// lets them end, and nothing stays paused.
#include "../src/features/sound_space.h"
#include "sound_valley.h"

using namespace sc;
using namespace sc_test;

TEST(FarSounds_TheBangFollowsTheFlash) {
    Valley v;
    if (!v.Start("far_sounds", {kBomb})) return;
    const auto blast = [&](bool on) {
        v.Switch("far_sounds", on);
        v.Run(3);
        v.Play(kBomb, {0, 0, 68});  // 0.2 s
        const Levels first = v.Peak(0.15f), then = v.Peak(1.5f);
        v.Run(16);
        CHECK_EQ(v.Instances(kBomb), 0);
        return std::pair{first, then};
    };
    const auto [at0, plain] = blast(false);
    const auto [at1, late] = blast(true);
    at0.Print("the first 0.15 s, plain");
    at1.Print("the first 0.15 s, late");
    plain.Print("then, plain");
    late.Print("then, late");
    CHECK(at0.all > -60);
    CHECK(at1.all < -90);
    CHECK(late.all > at0.all - 6);
    CHECK(late.High() < at0.High() - 3);
}

TEST(FarSounds_AnExplosiveArrowIsHeardFarAway) {
    Valley v;
    if (!v.Start("far_sounds", {kExplosiveArrow, kBomb})) return;
    for (const float metres : {60.0f, 120.0f, 250.0f}) {
        v.Switch("far_sounds", false);
        v.Run(1);
        v.Play(kExplosiveArrow, {0, 0, metres});
        const Levels plain = v.Peak(1.5f);
        v.Run(6);
        v.Switch("far_sounds", true);
        v.Run(1);
        v.Play(kExplosiveArrow, {0, 0, metres});
        const Levels carried = v.Peak(1.5f);
        std::printf("  %.0f m\n", metres);
        plain.Print("the game");
        carried.Print("with far_sounds");
        CHECK(plain.all < -90);
        CHECK(carried.all > (metres < 200 ? -30 : -40));
        CHECK(carried.High() < carried.Low() - 10);
        v.Run(9);
    }
    v.Play(kExplosiveArrow, {0, 0, 500});  // too far for anybody
    CHECK_EQ(v.Instances(kExplosiveArrow), 1);
}

TEST(FarSounds_WhatIsNearStaysAsItIs) {
    Valley v;
    if (!v.Start("far_sounds", {kPistol, kAxe})) return;
    const auto shot = [&](bool on) {
        v.Switch("far_sounds", on);
        v.Run(5);
        v.Play(kPistol, {0, 0, 15});
        CHECK_EQ(v.Instances(kPistol), 1);
        return v.Peak(0.3f);
    };
    const Levels off = shot(false), on = shot(true);
    CHECK(std::fabs(off.all - on.all) < 3);
    // A sound that was there before the feature is left alone.
    v.Switch("far_sounds", false);
    v.Run(5);
    v.Play(kPistol, {0, 0, 60});
    v.Run(0.05f);
    v.Switch("far_sounds", true);
    CHECK(v.Peak(0.5f).all > -60);
}

TEST(FarSounds_NothingStaysPaused) {
    Valley v;
    if (!v.Start("far_sounds", {kBomb})) return;
    for (int i = 0; i < 10; ++i) {
        v.Switch("far_sounds", true);
        v.Run(0.1f);
        v.Play(kBomb, {0, 0, 170});  // half a second
        v.Run(0.1f);
        CHECK(v.Runs("far_sounds"));
        v.Switch("far_sounds", false);
        v.Run(0.05f);
    }
    CHECK_EQ(v.Instances(kBomb), 10);  // the copies went at once, the game's own play on
    v.Run(17);
    CHECK_EQ(v.Instances(kBomb), 0);
    v.Switch("far_sounds", true);
    v.Run(0.1f);
    v.Play(kBomb, {0, 0, 170});
    v.game.frame.paused = true;
    CHECK(v.Peak(1.5f).all < -90);
    v.game.frame.paused = false;
    v.Run(0.3f);
    CHECK(v.Peak(1).all > -40);
    v.Play(kBomb, {0, 0, 170});
    v.game.LeaveWorld();
    v.Run(17);
    CHECK_EQ(v.Instances(kBomb), 0);
}

// Together: the copy that carries a blast on is no blast of its own to the others.
TEST(FarSounds_AndTheHillsDoNotAnswerEachOther) {
    Valley v;
    if (!v.Start("far_sounds", {kExplosiveArrow})) return;
    v.cliffs = {{{0, 0, -1}, 170}};
    v.Switch("valley_echo", true);
    v.Switch("stunned_ears", true);
    v.Run(2);
    v.Play(kExplosiveArrow, {0, 0, 60});
    v.Run(0.5f);
    CHECK_EQ(v.Instances(kExplosiveArrow), 3);  // the game's, the one carried on, the echo
    v.Run(10);
    CHECK_EQ(v.Instances(kExplosiveArrow), 0);
}
