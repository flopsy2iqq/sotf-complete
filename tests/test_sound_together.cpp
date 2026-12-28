// All features of the sound section at once: a heavy storm heard from inside a
// house, what they cost together, and that nothing of them is left.
#include "../src/features/sound_space.h"

#include <chrono>

#include "sound_bench.h"
#include "sound_house.h"

using namespace sc;
using namespace sc_test;

namespace {

constexpr const char* kIds[] = {"indoor_muffle", "roof_rain",     "thunder_delay", "wall_muffle",
                                "room_echo",     "storm_house",   "wildlife_hush", "cooking_cues",
                                "valley_echo",   "far_sounds",    "stunned_ears",  "heartbeat",
                                "hit_weight"};

void SetAll(Mode mode) {
    for (const char* id : kIds) settings::SetMode(*Feature::Find(id), mode);
    runner::SettingsChanged();
}

}  // namespace

TEST(Sound_AStormWithEverythingOn) {
    SoundWorld w;
    if (!w.Open()) return;
    House house(w.game);
    w.game.Only("indoor_muffle");
    SetAll(Mode::kOff);
    w.game.frame.wind = 0.9f;
    fmod::SetGlobal("wind", 0.9f);
    fmod::OwnEvent rain, trees, bed, fire;
    w.Preload("event:/ambient/amb_streamed/rain");
    REQUIRE(rain.Start(fmod::Find("event:/ambient/amb_streamed/rain")));
    REQUIRE(trees.Start(fmod::Find("event:/ambient/wind/wind_trees"), {6, 4, 6}));
    REQUIRE(bed.Start(fmod::Find("event:/SotF Events/Ambient/Biomes/SotF_default_amb")));
    REQUIRE(fire.Start(fmod::Find("event:/fire/fire_built"), {0, -1.6f, 7}));
    w.Settle();
    w.game.frame.rain = Rain::kHeavy;
    w.Run(10);
    const Levels stock = w.Listen(4);
    stock.Print("a storm, the game alone");

    w.game.frame.openness = 0;
    w.game.frame.room = Room::kSealed;
    SetAll(Mode::kOn);
    w.Run(12);
    const Levels indoors = w.Listen(4);
    indoors.Print("a storm, indoors, all features");
    CHECK(indoors.all < stock.all - 5);
    CHECK(indoors.High() < stock.High() - 15);
    // The runner sums up what a feature costs every five real seconds.
    for (const auto start = std::chrono::steady_clock::now();
         std::chrono::steady_clock::now() - start < std::chrono::milliseconds(5500);)
        w.Run(0.1f);
    for (const char* id : kIds) {
        const auto status = runner::StatusOf(*Feature::Find(id));
        CHECK(status.state == runner::State::kRunning);
        std::printf("  %-16s %.4f ms\n", id, status.averageMs);
    }
    std::printf("  together         %.4f ms, the fake game included\n", runner::TotalMs());
    CHECK(runner::TotalMs() < runner::kBudgetMs);

    SetAll(Mode::kOff);
    rain.Get().SetVolume(1);
    w.Run(12);
    const Levels after = w.Listen(4);
    after.Print("switched off again");
    CHECK_EQ(fmod::FindBus(sound::kSurfaceBus).Volume(), 1.0f);
    CHECK_EQ(bed.Get().Volume(), 1.0f);
    CHECK(after.High() > stock.High() - 6);
    for (const char* own : {"event:/SotF Events/Ambient/Water/rainOnProps/rain on leaves",
                            "event:/ambient/wind/wind_wood_structure_creaking"})
        CHECK_EQ(fmod::Find(own).InstanceCount(), 0);
}
