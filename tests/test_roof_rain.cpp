// roof_rain: when it plays, how loud each kind of rain and roof is, and that it
// is still heard through what indoor_muffle does to its bus.
#include "../src/features/sound_space.h"

#include "sound_bench.h"
#include "sound_house.h"

using namespace sc;
using namespace sc_test;

namespace {

constexpr const char* kLeaves = "event:/SotF Events/Ambient/Water/rainOnProps/rain on leaves";
constexpr const char* kTarps = "event:/SotF Events/Ambient/Water/rainOnProps/rain on tarps";

void Indoors(SoundWorld& w) {
    w.game.frame.openness = 0;
    w.game.frame.room = Room::kSealed;
}

}  // namespace

TEST(RoofRain_DrumsOnlyUnderARoofInTheRain) {
    SoundWorld w;
    if (!w.Open()) return;
    House house(w.game);
    w.game.Only("roof_rain");
    const fmod::Event leaves = fmod::Find(kLeaves);
    Indoors(w);
    w.Run(1);
    CHECK_EQ(leaves.InstanceCount(), 0);  // dry
    w.game.frame.rain = Rain::kHeavy;
    w.Run(2);
    CHECK_EQ(leaves.InstanceCount(), 1);
    w.game.frame.snowing = true;  // snow makes no sound
    w.Run(3);
    CHECK_EQ(leaves.InstanceCount(), 0);
    w.game.frame.snowing = false;
    w.Run(1);
    CHECK_EQ(leaves.InstanceCount(), 1);
    w.game.frame.inCave = true;
    w.Run(3);
    CHECK_EQ(leaves.InstanceCount(), 0);
    w.game.frame.inCave = false;
    w.Run(1);
    CHECK_EQ(leaves.InstanceCount(), 1);
    w.game.frame.openness = 1;  // out of the door
    w.game.frame.room = Room::kNone;
    w.Run(3);
    CHECK_EQ(leaves.InstanceCount(), 0);
    Indoors(w);
    w.Run(1);
    CHECK_EQ(leaves.InstanceCount(), 1);
    w.game.LeaveWorld();
    w.Run(2);
    CHECK_EQ(leaves.InstanceCount(), 0);
}

TEST(RoofRain_LoudnessByRainAndRoof) {
    SoundWorld w;
    if (!w.Open()) return;
    House house(w.game);
    w.game.Only("roof_rain");
    Indoors(w);
    const auto hear = [&](Rain rain, const char* what) {
        w.game.frame.rain = rain;
        w.Run(3);
        w.Settle();
        w.Run(1);
        const Levels heard = w.Listen(4);
        heard.Print(what);
        return heard;
    };
    const Levels heavy = hear(Rain::kHeavy, "roof alone, heavy rain, logs");
    const Levels medium = hear(Rain::kMedium, "roof alone, medium rain, logs");
    const Levels light = hear(Rain::kLight, "roof alone, light rain, logs");
    CHECK(heavy.all > medium.all + 2 && medium.all > light.all + 3);
    CHECK(heavy.all > -50 && heavy.all < -40);
    CHECK(heavy.band[1] + 3 > heavy.High());  // a knock, not a hiss

    // With the muffle, as the player has it: everything together indoors.
    settings::SetMode(*Feature::Find("indoor_muffle"), Mode::kOn);
    runner::SettingsChanged();
    const Levels through = hear(Rain::kHeavy, "roof alone, through the muffle");
    CHECK(through.all > heavy.all - 6);
    // The recording of the rain swells by some 7 dB: always the same part of it.
    const auto withRain = [&](const char* what) {
        fmod::OwnEvent rain;
        REQUIRE(rain.Start(fmod::Find("event:/ambient/amb_streamed/rain")));
        w.Settle();
        w.Run(10);
        const Levels heard = hear(Rain::kHeavy, what);
        rain.Stop(false);
        w.Run(0.3f);
        return heard;
    };
    const Levels together = withRain("rain and roof, inside, all closed");
    settings::SetMode(*Feature::Find("roof_rain"), Mode::kOff);
    settings::SetMode(*Feature::Find("indoor_muffle"), Mode::kOff);
    runner::SettingsChanged();
    const Levels game = withRain("rain, inside, without the mod");
    CHECK(together.all < game.all - 5);
    CHECK(together.High() < game.High() - 12);
}

TEST(RoofRain_ATarpSoundsLikeOne) {
    SoundWorld w;
    if (!w.Open()) return;
    House house(w.game, "PresetTentTarpFlatElement(Clone)");
    w.game.Only("roof_rain");
    Indoors(w);
    w.game.frame.rain = Rain::kHeavy;
    w.Run(2);
    CHECK_EQ(fmod::Find(kLeaves).InstanceCount(), 0);
    CHECK_EQ(fmod::Find(kTarps).InstanceCount(), 1);
    w.Settle();
    w.Run(1);
    const Levels tarp = w.Listen(4);
    tarp.Print("roof alone, heavy rain, tarp");
    CHECK(tarp.all > -50 && tarp.all < -38);
}
