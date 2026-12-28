// distant_calls, on the game's own banks: which call at which hour, where it comes
// from, that it ends, and that nobody calls while something is near.
#include "../src/features/life_stage.h"
#include "../tools/fmod_bench/bench.h"
#include "fmod.h"
#include "wings_world.h"

using namespace sc;
using namespace sc_test;

namespace {
constexpr const char* kLoon = "event:/ambient/fauna/ambient_creatures/birdcalls/loon";
constexpr const char* kWoodpecker = "event:/ambient/amb_streamed/woodpecker";
constexpr const char* kCrow = "event:/ambient/fauna/crows/crow";
constexpr const char* kForest = "event:/SotF Events/Ambient/Biomes/SotF_default_amb";

struct Woods : WingsWorld {
    bench::Bench bench;
    bool ready = false;
    Woods() : WingsWorld("sky_birds") {
        if (!bench::Bench::Available()) {
            std::printf("  the game is not installed: skipped\n");
            return;
        }
        std::string error;
        REQUIRE(bench.Open(&error));
        for (int i = 0; i < 144; ++i) Tree(-88 + 16.0f * static_cast<float>(i % 12), -88 + 16.0f * static_cast<float>(i / 12));
        lakes.push_back({40, 200, -200, 200, 19});
        id = "distant_calls";
        game.Only(id);  // now that there is a sound engine
        ready = true;
    }
    ~Woods() {
        for (sc::Feature* f : sc::Feature::All()) settings::SetMode(*f, Mode::kOff);
        runner::SettingsChanged();
        game.Ticks(1);
    }
    static int Playing(const char* path) { return fmod::Find(path).InstanceCount(); }
    // Until one of them plays; the game's clock runs ahead of the sound.
    bool Until(const char* path, float seconds) {
        for (float t = 0; t < seconds; t += 0.1f) {
            game.Ticks(1, 0.1f);
            bench.Update(1);
            if (Playing(path)) return true;
        }
        return false;
    }
    void Run(float seconds) { Until("event:/none", seconds); }
};
}  // namespace

TEST(DistantCalls_ALoonFromTheSideOfTheLake) {
    Woods w;
    if (!w.ready) return;
    w.sky.Sun(-10);
    REQUIRE(w.Until(kLoon, 400));
    fmod::Instance one[4];
    const auto playing = fmod::Find(kLoon).Instances(one);
    REQUIRE(playing.size() == 1);
    const Vec3 from = playing[0].Position() - w.game.frame.cameraPos;
    CHECK(std::fabs(Length(from) - 11) < 0.1f);
    CHECK(from.x > 1);  // the lake lies there
    w.Run(12);
    CHECK_EQ(Woods::Playing(kLoon), 0);  // it is a loop: somebody has to end it
    CHECK_EQ(Woods::Playing(kWoodpecker) + Woods::Playing(kCrow), 0);
    w.lakes.clear();
    CHECK(!w.Until(kLoon, 900));
}

TEST(DistantCalls_AWoodpeckerByDayAndCrowsInWinter) {
    Woods w;
    if (!w.ready) return;
    REQUIRE(w.Until(kWoodpecker, 400));
    w.Run(30);
    CHECK_EQ(Woods::Playing(kWoodpecker), 0);
    w.game.frame.season = Season::kWinter;
    REQUIRE(w.Until(kCrow, 600));
    CHECK_EQ(Woods::Playing(kWoodpecker), 0);
    w.grown.clear();  // a bare hill
    w.Run(100);
    for (int i = 0; i < 160 && Woods::Playing(kCrow); ++i) w.Run(25);  // the last of them dies away
    REQUIRE(Woods::Playing(kCrow) == 0);
    CHECK(!w.Until(kCrow, 900));
}

TEST(DistantCalls_SilentInACaveInRainAndWhenSomethingIsNear) {
    Woods w;
    if (!w.ready) return;
    fmod::OwnEvent bed;
    REQUIRE(bed.Start(fmod::Find(kForest)));
    REQUIRE(w.Until(kWoodpecker, 400));
    w.game.frame.inCave = true;  // in the middle of it
    w.game.frame.inOutsideWorld = false;
    w.Run(3);
    CHECK_EQ(Woods::Playing(kWoodpecker), 0);
    CHECK(!w.Until(kWoodpecker, 600));
    w.game.frame.inCave = false;
    w.game.frame.inOutsideWorld = true;
    w.game.frame.rain = Rain::kHeavy;
    CHECK(!w.Until(kWoodpecker, 600));
    w.game.frame.rain = Rain::kNone;
    bed.Get().SetVolume(0.2f);  // as wildlife_hush does
    CHECK(!w.Until(kWoodpecker, 600));
    bed.Get().SetVolume(1);
    CHECK(w.Until(kWoodpecker, 400));
    w.Switch(false);
    w.Run(2);
    CHECK_EQ(Woods::Playing(kWoodpecker), 0);
    bed.Stop(false);
}

TEST(DistantCalls_ForTheAutopilotAtAnyHour) {
    for (const auto& [kind, path] : {std::pair{"loon", kLoon}, std::pair{"woodpecker", kWoodpecker}, std::pair{"crows", kCrow}}) {
        Woods w;
        if (!w.ready) return;
        w.sky.Sun(30);
        w.game.frame.rain = Rain::kHeavy;
        w.Run(3);
        life::Stage* stage = life::Stage::Find("distant_calls");
        REQUIRE(stage && stage->Ask(kind));
        w.Run(0.5f);
        CHECK(stage->Asked() < 0 && !stage->Refused());
        CHECK(Woods::Playing(path) > 0);
        w.Run(30);
        if (path != kCrow) CHECK_EQ(Woods::Playing(path), 0);
        CHECK(!w.Until(kWoodpecker, 300));  // and the rain counts again
    }
}

TEST(DistantCalls_LeaveNothingBehind) {
    Woods w;
    if (!w.ready) return;
    w.Switch(false);
    const int handles = Fake()->handles();
    for (int i = 0; i < 10; ++i) {
        w.Switch(true);
        CHECK(w.Until(kWoodpecker, 400));
        w.Switch(false);
        w.Run(1.5f);
        CHECK_EQ(Woods::Playing(kWoodpecker), 0);
        CHECK_EQ(Fake()->handles(), handles);
    }
}
