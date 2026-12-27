// storm_house: creaks in a wooden house, flapping in a tent, silence otherwise.
#include "../src/features/sound_space.h"

#include "sound_bench.h"
#include "sound_house.h"

using namespace sc;
using namespace sc_test;

namespace {

constexpr const char* kCreaks = "event:/ambient/wind/wind_wood_structure_creaking";
constexpr const char* kFlaps = "event:/ambient/wind/tent_flaps";

struct Gale : SoundWorld {
    std::unique_ptr<House> house;
    fmod::Event creaks, flaps;

    bool Start() {
        if (!Open()) return false;
        house = std::make_unique<House>(game);
        creaks = fmod::Find(kCreaks);
        flaps = fmod::Find(kFlaps);
        game.frame.openness = 0;
        game.frame.room = Room::kSealed;
        Blow(0.85f);
        game.Only("storm_house");
        return true;
    }
    void Blow(float wind) {
        game.frame.wind = wind;
        fmod::SetGlobal("wind", wind);
    }
    // How often the creaking starts in so many seconds.
    int Bouts(float seconds) {
        int bouts = 0;
        bool was = false;
        for (float t = 0; t < seconds; t += 0.5f) {
            Run(0.5f);
            fmod::Instance list[4];
            bool now = false;
            for (const auto& i : creaks.Instances(list)) now |= i.State() == fmod::Playing::kPlaying;
            bouts += now && !was;
            was = now;
        }
        return bouts;
    }
};

}  // namespace

TEST(StormHouse_CreaksMoreInAStrongerWind) {
    Gale g;
    if (!g.Start()) return;
    g.Blow(0.3f);
    CHECK_EQ(g.Bouts(60), 0);
    g.Blow(0.55f);
    const int some = g.Bouts(180);
    g.Blow(1);
    const int many = g.Bouts(180);
    std::printf("  creaks in three minutes: %d in a fresh wind, %d in a storm\n", some, many);
    CHECK(some >= 2 && some < many);
    CHECK(many <= 18);
    CHECK_EQ(g.flaps.InstanceCount(), 0);
}

TEST(StormHouse_IsHeardButDoesNotShout) {
    Gale g;
    if (!g.Start()) return;
    g.Preload(kCreaks);
    g.Preload(kFlaps);
    settings::SetMode(*Feature::Find("indoor_muffle"), Mode::kOn);
    runner::SettingsChanged();
    const Levels house = g.Listen(60);
    house.Print("a minute in a house, wind 0.85");
    CHECK(house.all > -70 && house.all < -42);

    House tarp(g.game, "PresetTentTarpFlatElement(Clone)");
    g.Run(4);
    CHECK_EQ(g.flaps.InstanceCount(), 2);  // the preloaded one is the other
    const Levels tent = g.Listen(8);
    tent.Print("under a tarp, wind 0.85");
    CHECK(tent.all > -56 && tent.all < -38);
}

TEST(StormHouse_StopsOutsideAndLeavesNothing) {
    Gale g;
    if (!g.Start()) return;
    g.game.frame.room = Room::kTent;
    g.Run(3);
    CHECK_EQ(g.flaps.InstanceCount(), 1);
    g.game.frame.openness = 1;
    g.game.frame.room = Room::kNone;
    g.Run(5);
    CHECK_EQ(g.flaps.InstanceCount(), 0);
    CHECK_EQ(g.Bouts(60), 0);
    for (int i = 0; i < 10; ++i) {
        g.game.frame.room = Room::kTent;
        g.Run(1);
        settings::SetMode(*Feature::Find("storm_house"), Mode::kOff);
        runner::SettingsChanged();
        g.Run(0.3f);
        CHECK_EQ(g.flaps.InstanceCount(), 0);
        g.game.Only("storm_house");
    }
    g.game.frame.inCave = true;
    g.Run(5);
    CHECK_EQ(g.flaps.InstanceCount(), 0);
    CHECK_EQ(g.Bouts(30), 0);
}
