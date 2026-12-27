// wildlife_hush: who counts as a danger, how fast the forest falls silent and
// comes back, and that every volume is the game's again afterwards.
#include "../src/features/sound_space.h"

#include "sound_bench.h"

using namespace sc;
using namespace sc_test;

namespace {

constexpr const char* kForest = "event:/SotF Events/Ambient/Biomes/SotF_default_amb";
constexpr int32_t kCannibal = 1, kCreepy = 2, kAnimal = 3;

struct Forest : SoundWorld {
    Obj* manager = nullptr;
    fmod::OwnEvent bed;

    bool Start() {
        if (!Open()) return false;
        manager = game.Component(game.NewGameObject("Vail", {"Sons.Ai.Vail.VailActorManager"}),
                                 "Sons.Ai.Vail.VailActorManager");
        game.StaticField<Obj*>("Sons.Ai.Vail.VailActorManager", "_instance") = manager;
        game.On("Sons.Ai.Vail.VailActor::Position", [this](Call& c) { c.Return(game.Get<Vec3>(c.self, "at")); });
        game.On("Sons.Ai.Vail.VailActor::IsDead", [this](Call& c) { c.Return(game.Get<bool>(c.self, "dead")); });
        Around({});
        REQUIRE(bed.Start(fmod::Find(kForest)));
        Settle();
        game.Only("wildlife_hush");
        return true;
    }
    Obj* Actor(int32_t kind, float metres) {
        Obj* actor = game.Component(game.NewGameObject("actor", {"Sons.Ai.Vail.VailActor"}), "Sons.Ai.Vail.VailActor");
        game.Set(actor, "ClassId", kind);
        game.Set(actor, "at", Vec3{metres, 0, 0});
        return actor;
    }
    void Around(const std::vector<Obj*>& actors) {
        game.Field<Obj*>(manager, "_activeActors") = game.List(actors);
    }
    float GainDb() const { return GainToDb(bed.Get().Volume()); }
};

}  // namespace

TEST(WildlifeHush_FallsSilentWhenDangerIsNear) {
    Forest f;
    if (!f.Start()) return;
    f.Run(5);
    const Levels calm = f.Listen(5);
    calm.Print("forest, calm");
    CHECK_EQ(f.bed.Get().Volume(), 1.0f);
    Obj* cannibal = f.Actor(kCannibal, 60);
    f.Around({f.Actor(kAnimal, 5), cannibal});  // a deer is no danger, sixty metres are far
    f.Run(3);
    CHECK_EQ(f.bed.Get().Volume(), 1.0f);
    f.game.Set(cannibal, "at", Vec3{20, 0, 0});
    f.Run(1);
    CHECK(f.GainDb() < -3 && f.GainDb() > -17);  // not at once
    f.Run(5);
    CHECK(f.GainDb() < -16);
    const Levels silent = f.Listen(5);
    silent.Print("forest, a cannibal 20 m away");
    CHECK(silent.all < calm.all - 10);
    f.game.Set(cannibal, "dead", true);
    f.Run(4);
    CHECK(f.GainDb() < -4);  // they wait a while
    f.Run(40);
    CHECK_EQ(f.bed.Get().Volume(), 1.0f);
    f.Around({f.Actor(kCreepy, 15)});
    f.Run(6);
    CHECK(f.GainDb() < -16);
    f.game.Kill(unity::GameObjectOf(f.manager));  // the world goes away around it
    f.Run(1);
    CHECK(runner::StatusOf(*Feature::Find("wildlife_hush")).state == runner::State::kRunning);
}

TEST(WildlifeHush_RainAndReset) {
    Forest f;
    if (!f.Start()) return;
    f.bed.Get().SetVolume(0.5f);  // the game's own idea of it
    f.game.frame.rain = Rain::kHeavy;
    f.Run(8);
    CHECK(f.bed.Get().Volume() < 0.1f);
    for (int i = 0; i < 10; ++i) {
        settings::SetMode(*Feature::Find("wildlife_hush"), Mode::kOff);
        runner::SettingsChanged();
        f.Run(0.1f);
        CHECK_EQ(f.bed.Get().Volume(), 0.5f);
        f.game.Only("wildlife_hush");
        f.Run(1);
        CHECK(f.bed.Get().Volume() < 0.5f);
    }
    f.game.LeaveWorld();
    f.Run(0.1f);
    CHECK_EQ(f.bed.Get().Volume(), 0.5f);
}
