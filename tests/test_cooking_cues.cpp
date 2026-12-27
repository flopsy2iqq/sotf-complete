// cooking_cues: each sign once and at the right moment, the swelling sizzle, and
// a fire in somebody else's game, whose spots have no times.
#include "../src/features/sound_space.h"

#include "sound_bench.h"

using namespace sc;
using namespace sc_test;

namespace {

constexpr const char* kSpot = "Sons.Gameplay.Cooking.CookingSurfaceHookPoint";
constexpr const char* kSizzle = "event:/fire/burn_flesh";
constexpr const char* kDone = "event:/SotF Events/player sounds/Cooking/cooking_intoWater";
constexpr const char* kSoon = "event:/fire/fire_built_start";
constexpr const char* kBurnt = "event:/SotF Events/player sounds/Weapons/ArrowsUpgraded/ArrowFire_putOut";

struct Fire : SoundWorld {
    Obj* spot = nullptr;
    fmod::OwnEvent sizzle;

    bool Start() {
        if (!Open()) return false;
        spot = game.Component(game.NewGameObject("spot", {kSpot}), kSpot);
        Obj* transform = unity::TransformOf(spot);
        game.Set(transform, "position", Vec3{0, 0, 2});
        for (const char* path : {kSizzle, kDone, kSoon, kBurnt}) Preload(path);
        REQUIRE(sizzle.Start(fmod::Find(kSizzle), {0, 0, 2}));
        game.Field<sound::GameInstance>(spot, "_duringCookingAudio") = {sizzle.Get().handle};
        game.Only("cooking_cues");
        return true;
    }
    void Hang(float cook = 480, float burn = 600) {
        game.Field<Obj*>(spot, "_attachedPickup") = game.NewGameObject("meat");
        Times(cook, burn);
    }
    void Times(float cook, float burn) {
        game.Field<float>(spot, "_cookTimeRemaining") = cook;
        game.Field<float>(spot, "_burntTimeRemaining") = burn;
    }
    // How many of them play besides the preloaded one.
    int Playing(const char* path) const { return fmod::Find(path).InstanceCount() - 1; }
};

}  // namespace

TEST(CookingCues_DoneSoonBurnt) {
    Fire f;
    if (!f.Start()) return;
    f.Hang();
    f.Run(6);
    const float raw = f.sizzle.Get().Volume();
    const Levels rawLevel = f.Listen(3);
    rawLevel.Print("raw meat");
    CHECK(raw < 0.6f && f.Playing(kDone) == 0);
    f.Times(200, 600);
    f.Run(0.3f);
    CHECK(f.sizzle.Get().Volume() > raw + 0.1f);
    f.Times(-1, 599);
    const auto start = f.Now();
    f.Run(0.3f);
    CHECK_EQ(f.Playing(kDone), 1);
    f.Run(1.5f);
    const Levels done = f.Measure(start, f.Now());
    done.Print("the moment it is done");
    CHECK(done.all > rawLevel.all + 3);
    f.Run(4);
    CHECK_EQ(f.Playing(kDone), 0);  // once
    f.Times(-1, 150);
    f.Run(0.3f);
    CHECK_EQ(f.Playing(kSoon), 1);
    CHECK(f.sizzle.Get().Volume() > 1.3f);
    f.Times(-1, -1);
    f.Run(0.3f);
    CHECK_EQ(f.Playing(kBurnt), 1);
    CHECK(f.sizzle.Get().Volume() < 0.5f);
    // Taken off, and a new piece in its place starts from the beginning.
    f.game.Field<Obj*>(f.spot, "_attachedPickup") = nullptr;
    f.Run(0.3f);
    CHECK_EQ(f.sizzle.Get().Volume(), 1.0f);
    f.Hang();
    f.Run(6);
    CHECK(f.sizzle.Get().Volume() < 0.6f);
    f.Times(-1, 600);
    f.Run(0.3f);
    CHECK_EQ(f.Playing(kDone), 1);
}

TEST(CookingCues_LeavesTheFireAlone) {
    Fire f;
    if (!f.Start()) return;
    // Seen for the first time when it is already done: nothing to announce.
    f.Hang(-1, 500);
    f.Run(6);
    CHECK_EQ(f.Playing(kDone), 0);
    for (int i = 0; i < 10; ++i) {
        settings::SetMode(*Feature::Find("cooking_cues"), Mode::kOff);
        runner::SettingsChanged();
        f.Run(0.1f);
        CHECK_EQ(f.sizzle.Get().Volume(), 1.0f);
        f.game.Only("cooking_cues");
        f.Run(1);
    }
    f.game.Kill(unity::GameObjectOf(f.spot));  // the fire is torn down
    f.Run(1);
    CHECK_EQ(f.sizzle.Get().Volume(), 1.0f);
    CHECK(runner::StatusOf(*Feature::Find("cooking_cues")).state == runner::State::kRunning);
}

TEST(CookingCues_AGuestHearsTheGame) {
    Fire f;
    if (!f.Start()) return;
    f.game.frame.role = Role::kClient;
    f.Hang(0, 0);
    f.Run(8);
    CHECK_EQ(f.sizzle.Get().Volume(), 1.0f);
    CHECK_EQ(f.Playing(kDone) + f.Playing(kSoon) + f.Playing(kBurnt), 0);
}
