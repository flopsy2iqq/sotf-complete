// startled_crows, with the game's own sounds: who startles them, that they come out
// of real trees, that the trees are empty afterwards; and a cave, a cut tree and a
// second magazine, which is what an evening does to it.
#include "../src/features/life_stage.h"
#include "../src/features/life_voice.h"
#include "../tools/fmod_bench/bench.h"
#include "fmod.h"
#include "wings_world.h"

using namespace sc;
using namespace sc_test;

namespace {
constexpr const char* kMesh = "sotf-complete crows";
constexpr const char* kRifle = "event:/SotF Events/player sounds/Weapons/Rifle/rifle_fire";
constexpr const char* kPistol = "event:/SotF Events/player sounds/Weapons/PistolTactical/PistoltacticalFire";
constexpr const char* kTree = "event:/player/build/tree_ground";

struct Woods : WingsWorld {
    bench::Bench bench;
    bool ready = false;
    explicit Woods() : WingsWorld("sky_birds") {
        if (!bench::Bench::Available()) {
            std::printf("  the game is not installed: skipped\n");
            return;
        }
        std::string error;
        REQUIRE(bench.Open(&error));
        for (int i = 0; i < 30; ++i) Tree(-30 + 9.0f * static_cast<float>(i % 6), 18 + 8.0f * static_cast<float>(i / 6));
        id = "startled_crows";
        game.Only(id);  // now that there is a sound engine
        ready = true;
    }
    ~Woods() {
        for (sc::Feature* f : sc::Feature::All()) settings::SetMode(*f, Mode::kOff);
        runner::SettingsChanged();
        game.Ticks(1);
    }
    void Run(float seconds) {
        const float tick = 2 * 1024 / 48000.0f;
        for (float t = 0; t < seconds; t += tick) {
            game.Ticks(1, tick);
            bench.Update(2);
        }
    }
    void Noise(const char* path, Vec3 at) {
        REQUIRE(fmod::PlayOnce(fmod::Find(path), at));
    }
    size_t Crows() {
        size_t triangles = Show(kMesh).size();
        return triangles / 8;  // at least 8 of each
    }
};
}  // namespace

TEST(StartledCrows_RiseFromTheTreesAtAShot) {
    Woods w;
    if (!w.ready) return;
    CHECK(Feature::Find("startled_crows")->Info().everyFrame);  // a noise is there for one frame
    w.Run(4);
    CHECK_EQ(w.Crows(), size_t{0});
    w.Noise(kRifle, w.game.frame.cameraPos + Vec3{0.3f, -0.2f, 0.5f});
    w.Run(1.2f);
    auto shown = w.Show(kMesh);
    REQUIRE(shown.size() >= 15 * 8);  // a flock, not a few
    float high = 0;
    for (const Seen& s : shown) {
        // Out of a crown: some tree is near below.
        float tree = 1e9f;
        for (Obj* t : w.grown) {
            const Vec3 at = w.game.Field<Vec3>(t, "_position");
            tree = std::min(tree, std::hypot(at.x - s.Middle().x, at.z - s.Middle().z));
        }
        CHECK(tree < 14);
        high = std::max(high, s.Middle().y);
    }
    CHECK(high > WingsWorld::kGround + 12);
    w.Run(8);
    CHECK(!w.Show(kMesh).empty());  // they circle
    CHECK(WingsWorld::Middle(w.Show(kMesh)).y > WingsWorld::kGround + 13);
    w.Run(80);
    CHECK(w.Show(kMesh).empty());  // and are gone
    // The same trees again: empty for some minutes.
    w.Noise(kRifle, w.game.frame.cameraPos + Vec3{0.3f, -0.2f, 0.5f});
    w.Run(3);
    CHECK(w.Show(kMesh).empty());
}

// As test_life_size.cpp does for the others: how large they are on the screen while
// they burst out and circle, and whether they are in it.
TEST(StartledCrows_AreAnEventOnTheScreen) {
    Woods w;
    if (!w.ready) return;
    w.Run(4);
    std::vector<float> pixels;
    int inside = 0;
    for (int shot = 0; shot < 5; ++shot) {
        w.game.frame.now += 1000;
        w.Run(0.3f);
        w.Noise(kRifle, w.game.frame.cameraPos + Vec3{0.3f, -0.2f, 0.5f});
        w.Run(0.8f);
        for (int i = 0; i < 24; ++i) {
            w.Run(0.25f);
            for (const Animal& a : w.Animals(kMesh, 1.3f)) {
                pixels.push_back(a.pixels);
                inside += w.InPicture(a.at);
            }
        }
        w.Run(80);
    }
    std::printf("  %zu crows in 5 x 24 looks\n", pixels.size());
    REQUIRE(pixels.size() > 5 * 24 * 8);
    std::sort(pixels.begin(), pixels.end());
    const float half = pixels[pixels.size() / 2], most = pixels[pixels.size() / 10];
    const float share = static_cast<float>(inside) / static_cast<float>(pixels.size());
    std::printf("  crows: half of them %.0f pixels, nine of ten %.0f, %.0f %% in the picture\n", static_cast<double>(half),
                static_cast<double>(most), static_cast<double>(share * 100));
    CHECK(half > 20);
    CHECK(most > 11);
    CHECK(share > 0.6f);
}

TEST(StartledCrows_AppearForTheAutopilotWithoutAShotOrATree) {
    Woods w;
    if (!w.ready) return;
    w.grown.clear();
    w.game.frame.rain = Rain::kHeavy;
    w.Run(4);
    life::Stage* stage = life::Stage::Find("startled_crows");
    REQUIRE(stage && stage->Ask(""));
    w.Run(2);
    CHECK(stage->Asked() < 0 && !stage->Refused());
    std::printf("  %s\n", stage->Answer().c_str());
    CHECK(w.Animals(kMesh, 1.3f).size() > 10);
    CHECK(w.InPicture(WingsWorld::Middle(w.Show(kMesh))));
}

TEST(StartledCrows_ASilencerAndAFarShotDoNot) {
    Woods w;
    if (!w.ready) return;
    w.Run(4);
    const fmod::Instance quiet = fmod::Find(kPistol).Create();
    REQUIRE(quiet);
    quiet.SetPosition(w.game.frame.cameraPos + Vec3{0.3f, 0, 0.5f});
    quiet.Set("upgrade", 0.2f);
    quiet.Start();
    quiet.Release();
    w.Run(2);
    CHECK(w.Show(kMesh).empty());
    w.Noise(kRifle, w.game.frame.cameraPos + Vec3{300, 0, 0});
    w.Run(2);
    CHECK(w.Show(kMesh).empty());
}

TEST(StartledCrows_AFallingTreeACaveAndNoTrees) {
    Woods w;
    if (!w.ready) return;
    w.Run(4);
    w.Noise(kTree, {0, WingsWorld::kGround, 30});
    w.Run(1.5f);
    REQUIRE(!w.Show(kMesh).empty());
    // The tree they came from is cut in the meantime, and the player goes below.
    for (Obj* t : w.grown) w.game.Field<int32_t>(t, "_worldObjectState") = 3;
    w.Run(2);
    CHECK(!w.Show(kMesh).empty());
    w.game.frame.inCave = true;
    w.game.frame.inOutsideWorld = false;
    w.Run(0.1f);
    CHECK(w.Show(kMesh).empty());
    w.game.frame.inCave = false;
    w.game.frame.inOutsideWorld = true;
    w.Run(400);  // the time of the empty trees is over, but there are none any more
    w.Noise(kRifle, w.game.frame.cameraPos + Vec3{0.3f, -0.2f, 0.5f});
    w.Run(2);
    CHECK(w.Show(kMesh).empty());
    CHECK(w.Status().state == runner::State::kRunning);
}

TEST(StartledCrows_LeaveNothingBehind) {
    Woods w;
    if (!w.ready) return;
    w.Run(3);  // behind the black screen nobody rises
    int rose = 0;
    w.LeavesNothing([&] {
        w.game.frame.now += 1000;  // others sit there by now
        w.Run(0.3f);
        w.Noise(kRifle, w.game.frame.cameraPos + Vec3{0.3f, -0.2f, 0.5f});
        w.Run(1.5f);
        rose += !w.Show(kMesh).empty();
    });
    CHECK_EQ(rose, 10);
}

// Looking up a sound of the game waits for its sound engine. With every animal that
// has a voice: all of them are found before the player sees the world.
TEST(LifeVoices_AreFoundBehindTheBlackScreen) {
    struct Case {
        const char *feature, *kind;
    };
    for (const Case& c : {Case{"startled_crows", ""}, Case{"fish_jump", ""}, Case{"dusk_bats", "bats"}, Case{"sky_birds", "geese"},
                          Case{"sky_birds", "crows"}, Case{"distant_calls", "crows"}}) {
        Woods w;
        if (!w.ready) return;
        w.lakes.push_back({-60, 60, 5, 120, 19.5f});
        w.id = c.feature;
        w.game.Only(c.feature);
        w.game.frame.unseen = true;
        w.Run(1);
        w.game.frame.unseen = false;
        const int before = life::Voice::Late();
        life::Stage* stage = life::Stage::Find(c.feature);
        REQUIRE(stage && stage->Ask(c.kind));
        w.Run(12);
        CHECK(!stage->Refused());
        std::printf("  %s %s: %d looked up in front of the player\n", c.feature, c.kind, life::Voice::Late() - before);
        CHECK_EQ(life::Voice::Late(), before);
    }
}
