// cave_drips: drops from the ceiling that is there to the floor that is there, in
// caves only, and the sound of one where it lands, on the game's own banks.
#include "../tools/fmod_bench/bench.h"
#include "cave_world.h"
#include "fmod.h"

using namespace sc_test;

namespace {

constexpr const char* kDrop = "event:/ambient/caves/cave_drips_loud";

struct Cave : CaveWorld {
    explicit Cave(const std::vector<std::string>& omit = {}) : CaveWorld("cave_drips", omit) {}
    std::vector<Emitted> Drops() const {
        std::vector<Emitted> out;
        for (const Emitted& e : emitted)
            if (e.position.y > 1) out.push_back(e);
        return out;
    }
    std::vector<Emitted> Splashes() const {
        std::vector<Emitted> out;
        for (const Emitted& e : emitted)
            if (e.position.y <= 1) out.push_back(e);
        return out;
    }
    void Seconds(float s) { game.Ticks(static_cast<int>(s * 60), 1.0f / 60); }
};

}  // namespace

TEST(CaveDrips_FromTheCeilingToTheFloor) {
    Cave w;
    w.Seconds(40);
    const auto drops = w.Drops();
    std::printf("  %zu drops in 40 s\n", drops.size());
    CHECK(drops.size() > 100 && drops.size() < 450);
    const float fall = std::sqrt(2 * w.high / 9.81f);
    for (const Emitted& e : drops) {
        CHECK(w.Inside(e.position));
        CHECK(std::fabs(e.position.y - w.high) < 0.05f);
        CHECK(std::fabs(e.lifetime - fall) < 0.02f);
        CHECK(sc::Distance({e.position.x, 0, e.position.z}, {}) < 13);
    }
    w.Outside();  // those in the air are forgotten, not splashed over the grass
    w.emitted.clear();
    w.Seconds(3);
    CHECK(w.emitted.empty());
}

TEST(CaveDrips_EveryDropSplashesWhereItLands) {
    Cave w;
    w.Seconds(20);
    const auto drops = w.Drops(), splashes = w.Splashes();
    REQUIRE(splashes.size() > 20);
    for (const Emitted& s : splashes) {
        CHECK(s.position.y < 0.05f);
        CHECK(std::any_of(drops.begin(), drops.end(), [&](const Emitted& d) {
            return std::fabs(d.position.x - s.position.x) < 1e-3f && std::fabs(d.position.z - s.position.z) < 1e-3f;
        }));
    }
}

TEST(CaveDrips_OntoTheLakeNotItsBed) {
    Cave w;
    w.water = 0.8f;
    w.Seconds(20);
    const auto splashes = w.Splashes();
    REQUIRE(!splashes.empty());
    for (const Emitted& s : splashes) CHECK(s.position.y > 0.79f && s.position.y < 0.86f);
}

TEST(CaveDrips_OnlyUnderARoofOfRock) {
    Cave w;
    w.Seconds(3);
    w.emitted.clear();
    w.open = true;  // a shaft, or the free camera outside
    w.Seconds(1);
    w.game.frame.cameraPos = {0, 1.7f, 40};
    w.Seconds(2);
    w.emitted.clear();
    w.Seconds(10);
    CHECK(w.emitted.empty());
    w.open = false;
    for (int32_t elsewhere : {32, 131072, 256, 2 | 32}) {  // bunkers, the cave of the artifact, between two areas
        w.Area(elsewhere);
        w.Seconds(1);
        w.emitted.clear();
        w.Seconds(5);
        CHECK(w.emitted.empty());
    }
    w.Area(128);
    w.Seconds(5);
    CHECK(!w.emitted.empty());
}

TEST(CaveDrips_NotUnderWaterAndNotInTheInventory) {
    Cave w;
    for (bool sc::Frame::*state : {&sc::Frame::underwater, &sc::Frame::inInventory}) {
        w.Seconds(5);
        CHECK(!w.emitted.empty());
        w.game.frame.*state = true;
        w.Seconds(1);
        w.emitted.clear();
        w.Seconds(5);
        CHECK(w.emitted.empty());
        w.game.frame.*state = false;
    }
}

TEST(CaveDrips_ALowTunnelHasNone) {
    Cave w;
    w.high = 1.1f;
    w.game.frame.cameraPos = {0, 0.8f, 0};
    w.Seconds(10);
    CHECK(w.emitted.empty());
}

TEST(CaveDrips_AFewRaysAtATime) {
    Cave w;
    int all = 0;
    for (int i = 0; i < 600; ++i) {
        w.rays = 0;
        w.game.Ticks(1, 1.0f / 60);
        CHECK(w.rays <= 3);
        all += w.rays;
    }
    CHECK(all < 600);
}

TEST(CaveDrips_LeavesNothingBehind) {
    Cave w;
    w.CheckLeavesNothing([&] { w.Seconds(4); });
}

TEST(CaveDrips_StaysOffWithoutTheAreas) {
    Cave w({"Sons.Areas.CaveSystem::_entrances"});
    w.game.Ticks(3);
    CHECK(w.Status().state == sc::runner::State::kUnavailable);
}

TEST(CaveDrips_ADropIsHeardWhereItLandsAndOnlyOnce) {
    if (!sc::bench::Bench::Available()) {
        std::printf("  the game is not installed: skipped\n");
        return;
    }
    sc::bench::Bench bench;
    std::string error;
    REQUIRE(bench.Open(&error));
    Cave w;
    const sc::fmod::Event drop = sc::fmod::Find(kDrop);
    REQUIRE(drop);
    CHECK(drop.MaxDistance() > 12);  // farther than any of the drops
    std::printf("  heard as far as %.0f m\n", drop.MaxDistance());
    int heard = 0, most = 0;
    float longest = 0, since = 0;
    bool was = false;
    for (int i = 0; i < 60 * 60; ++i) {
        w.game.Ticks(1, 1.0f / 60);
        if (i % 2) bench.Update(1);
        sc::fmod::Instance playing[8];
        const auto now = drop.Instances(playing);
        most = std::max(most, static_cast<int>(now.size()));
        if (!now.empty() && !was) {
            ++heard;
            const Vec3 at = now[0].Position();
            CHECK(std::fabs(at.y) < 0.05f);
            bool there = false;
            for (const Emitted& s : w.Splashes()) there |= sc::Distance(s.position, at) < 0.1f;
            CHECK(there);
        }
        was = !now.empty();
        since = was ? since + 1.0f / 60 : 0;
        longest = std::max(longest, since);
    }
    std::printf("  heard %d times in a minute, at most %d at once\n", heard, most);
    CHECK(heard >= 6 && heard <= 40);
    CHECK(most <= 4);
    w.Outside();
    for (int i = 0; i < 60 * 4; ++i) {
        w.game.Ticks(1, 1.0f / 60);
        bench.Update(1);
    }
    CHECK_EQ(drop.InstanceCount(), 0);
    w.Switch(false);
}
