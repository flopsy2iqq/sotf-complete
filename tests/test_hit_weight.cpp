// hit_weight: a thump under hits nearby and under lost health, once per blow.
#include "sound_bench.h"

using namespace sc;
using namespace sc_test;

namespace {

constexpr const char* kMachete = "event:/SotF Events/Combat/Machete/Machete_impact_flesh";

struct Fight : SoundWorld {
    float health = 100;
    Obj* vitals = nullptr;
    bool Start() {
        if (!Open()) return false;
        const std::string player = "TheForest.Utils.LocalPlayer";
        vitals = game.Component(game.NewGameObject("player", {"Vitals"}), "Vitals");
        game.SetStatic(player, "IsInWorld", true);
        game.SetStatic(player, "Vitals", vitals);
        game.On("Vitals::GetHealth", [this](Call& c) { c.Return(health); });
        Preload(kMachete);
        game.Only("hit_weight");
        Run(2.5f);
        return true;
    }
    Levels Hit(Vec3 at) {
        Run(2);
        fmod::PlayOnce(fmod::Find(kMachete), at);
        return Peak(0.35f);
    }
    void Switch(bool on) {
        settings::SetMode(*Feature::Find("hit_weight"), on ? Mode::kOn : Mode::kOff);
        runner::SettingsChanged();
        Run(0.2f);
    }
};

}  // namespace

TEST(HitWeight_AMacheteInFleshHasBass) {
    Fight f;
    if (!f.Start()) return;
    f.Switch(false);
    const Levels plain = f.Hit({0, 0, 1.5f});
    const Levels farPlain = f.Hit({0, 0, 12});
    f.Switch(true);
    const Levels heavy = f.Hit({0, 0, 1.5f});
    const Levels farOne = f.Hit({0, 0, 12});  // somebody else's fight
    plain.Print("a machete, the game");
    heavy.Print("with weight");
    CHECK(heavy.Low() > plain.Low() + 4);
    CHECK(std::fabs(heavy.High() - plain.High()) < 6);
    CHECK(farOne.Low() < farPlain.Low() + 6);
}

TEST(HitWeight_ABlowThatIsFelt) {
    Fight f;
    if (!f.Start()) return;
    f.Run(1);
    const auto lose = [&](float points) {
        f.health -= points;
        const Levels l = f.Peak(0.35f);
        f.Run(1);
        return l;
    };
    const Levels hunger = lose(1), light = lose(8), hard = lose(35);
    light.Print("8 points lost");
    hard.Print("35 points lost");
    CHECK(hunger.all < -100);
    CHECK(light.all > -30);
    CHECK(hard.all > light.all + 3);
    CHECK(hard.all < -5);
    f.health = 100;  // healed
    CHECK(f.Peak(0.3f).all < -100);
    // The save is read behind the black screen: from full health to what it was.
    f.game.LeaveWorld();
    f.Run(0.2f);
    f.game.EnterWorld();
    f.Run(1);
    f.health = 20;
    CHECK(f.Peak(0.3f).all < -100);
    f.Run(2);
    f.health = 10;
    CHECK(f.Peak(0.3f).all > -30);
}

TEST(HitWeight_LeavesNothing) {
    Fight f;
    if (!f.Start()) return;
    for (int i = 0; i < 10; ++i) {
        f.Switch(true);
        f.health -= 5;
        f.Run(0.1f);
        CHECK(runner::StatusOf(*Feature::Find("hit_weight")).state == runner::State::kRunning);
        f.Switch(false);
    }
    f.health -= 5;
    CHECK(f.Peak(0.5f).all < -100);
    f.Switch(true);
    f.game.Kill(f.vitals);
    f.Run(0.2f);
    CHECK(runner::StatusOf(*Feature::Find("hit_weight")).state == runner::State::kRunning);
}
