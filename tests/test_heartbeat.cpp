// heartbeat: silent while the player is well, faster and louder towards death,
// silent when dead, and nothing of it stays in the mix.
#include "sound_bench.h"

using namespace sc;
using namespace sc_test;

namespace {

struct Body : SoundWorld {
    float health = 1, stamina = 1;
    Obj* vitals = nullptr;
    bool Start(const char* feature = "heartbeat") {
        if (!Open()) return false;
        const std::string player = "TheForest.Utils.LocalPlayer";
        vitals = game.Component(game.NewGameObject("player", {"Vitals"}), "Vitals");
        game.SetStatic(player, "IsInWorld", true);
        game.SetStatic(player, "Vitals", vitals);
        game.On("Vitals::GetHealthFactor", [this](Call& c) { c.Return(health); });
        game.On("Vitals::GetStaminaFactor", [this](Call& c) { c.Return(stamina); });
        game.Only(feature);
        Run(0.5f);
        return true;
    }
};

}  // namespace

TEST(Heartbeat_LouderTowardsDeath) {
    Body b;
    if (!b.Start()) return;
    CHECK(b.Listen(3).all < -100);
    b.health = 0.3f;
    b.Run(3);
    const Levels low = b.Peak(4);
    b.health = 0.07f;
    b.Run(3);
    const Levels worst = b.Peak(4);
    low.Print("health at 30 %");
    worst.Print("health at 7 %");
    CHECK(low.all > -34);
    CHECK(worst.all > low.all + 5);
    CHECK(worst.all < -10);
    CHECK(worst.band[2] < worst.Low() - 25);  // below everything an enemy sounds like
    b.health = 0;  // dead
    b.Run(0.5f);
    CHECK(b.Listen(2).all < -100);
    b.health = 1;
    b.stamina = 0.03f;
    b.Run(3);
    const Levels tired = b.Peak(4);
    tired.Print("out of breath");
    CHECK(tired.all > -38);
    CHECK(tired.all < worst.all - 5);
    b.stamina = 1;
    b.Run(8);
    CHECK(b.Listen(2).all < -100);
}

TEST(Heartbeat_LeavesNothingAndSurvivesTheEndOfThePlayer) {
    Body b;
    if (!b.Start()) return;
    b.health = 0.1f;
    Feature& feature = *Feature::Find("heartbeat");
    for (int i = 0; i < 10; ++i) {
        settings::SetMode(feature, Mode::kOn);
        runner::SettingsChanged();
        b.Run(1.2f);
        CHECK(runner::StatusOf(feature).state == runner::State::kRunning);
        settings::SetMode(feature, Mode::kOff);
        runner::SettingsChanged();
        b.Run(0.1f);
    }
    CHECK(b.Listen(2).all < -100);
    settings::SetMode(feature, Mode::kOn);
    runner::SettingsChanged();
    b.Run(3);
    CHECK(b.Peak(2).all > -30);
    b.game.frame.paused = true;
    b.Run(1);
    CHECK(b.Listen(2).all < -100);
    b.game.frame.paused = false;
    b.game.Kill(b.vitals);
    b.Run(1);
    CHECK(b.Listen(1).all < -100);
    CHECK(runner::StatusOf(feature).state == runner::State::kRunning);
    b.game.LeaveWorld();
    b.Run(0.2f);
    CHECK(runner::StatusOf(feature).state == runner::State::kWaiting);
}

TEST(Heartbeat_AVersionWithoutVitals) {
    FakeGame game({"Vitals::GetHealthFactor"});
    game.EnterWorld();
    game.Only("heartbeat");
    game.Ticks(5);
    CHECK(runner::StatusOf(*Feature::Find("heartbeat")).state != runner::State::kRunning);
}
