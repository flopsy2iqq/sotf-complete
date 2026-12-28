// sky_birds: what flies when, that it comes from afar and goes, and the three
// moments of an evening most likely to break it: a cave in the middle of a flight,
// rain that sets in, and the way out to the sea.
#include "wings_world.h"

using namespace sc_test;
using sc::runner::State;

namespace {
constexpr const char* kMesh = "sotf-complete birds";

struct Sky : WingsWorld {
    explicit Sky(const std::vector<std::string>& omit = {}) : WingsWorld("sky_birds", omit) {}
    float Nearest() {
        float least = 1e9f;
        for (const Seen& s : Show(kMesh)) least = std::min(least, Distance(s.Middle(), game.frame.cameraPos));
        return least;
    }
    // Runs until so many flocks have passed; `each` gets the triangles of every tenth of a second.
    void Watch(float minutes, const std::function<void(const std::vector<Seen>&)>& each) {
        for (float t = 0; t < minutes * 60; t += 0.1f) {
            game.Ticks(1, 0.1f);
            if (!game.frame.unseen) each(Show(kMesh));
        }
    }
};
}  // namespace

TEST(SkyBirds_AFlockComesFromAfarAndGoes) {
    Sky w;
    w.sky.Sun(10);
    REQUIRE(w.Wait(kMesh, 200));
    CHECK(w.Nearest() > 140);  // it does not appear overhead
    float nearest = 1e9f, most = 0;
    Vec3 last = WingsWorld::Middle(w.Show(kMesh));
    int seconds = 0;
    for (; seconds < 90 * 30; ++seconds) {
        w.game.Ticks(1, 1.0f / 30);
        const auto shown = w.Show(kMesh);
        if (shown.empty()) break;
        CHECK(shown.size() % 8 == 0 || shown.size() > 29);
        const Vec3 middle = WingsWorld::Middle(shown);
        nearest = std::min(nearest, Distance(middle, w.game.frame.cameraPos));
        for (const Seen& s : shown) {
            most = std::max(most, s.alpha);
            CHECK(s.Middle().y > WingsWorld::kGround + 6);
        }
        // Whole birds come and go at the edge, but nobody jumps in the middle.
        if (nearest < 150 && Length(middle - last) > 3) CHECK(Distance(middle, w.game.frame.cameraPos) > 170);
        last = middle;
    }
    CHECK(seconds < 90 * 30);
    CHECK(nearest < 75);
    CHECK(most > 0.95f);
}

TEST(SkyBirds_MoreOftenWhenTheSunIsLowAndNoneInTheDark) {
    int flocks[3] = {};
    const float sun[] = {10, 50, -12};
    for (int i = 0; i < 3; ++i) {
        Sky w;
        w.sky.Sun(sun[i]);
        bool there = false;
        w.Watch(25, [&](const std::vector<Seen>& shown) {
            flocks[i] += !shown.empty() && !there;
            there = !shown.empty();
        });
    }
    CHECK(flocks[0] >= 6);
    CHECK(flocks[1] >= 3 && flocks[1] < flocks[0]);
    CHECK_EQ(flocks[2], 0);
}

TEST(SkyBirds_ABirdOfPreyCirclesAtNoon) {
    Sky w;
    w.sky.Sun(60);
    Option("sky_birds", "amount", "4");
    DefaultOptions back{"sky_birds"};
    float circled = 0, turned = 0, yaw = 0;
    Vec3 last{};
    w.Watch(40, [&](const std::vector<Seen>& shown) {
        const Vec3 at = shown.empty() ? Vec3{} : WingsWorld::Middle(shown);
        // One alone, and not the last of a flock: a bird of prey is drawn 2.6 m wide.
        float wide = 0;
        for (const Seen& s : shown)
            for (const Vec3& p : s.at) wide = std::max(wide, Distance(p, at));
        if (wide < 1.1f || wide > 1.75f) {
            last = {};
            return;
        }
        if (last.y > 0) {
            const Vec3 way = at - last;
            const float now = std::atan2(way.x, way.z);
            turned += std::fabs(std::remainder(now - yaw, 6.2831853f));
            yaw = now;
            circled += 0.1f;
            CHECK(at.y > WingsWorld::kGround + 16);
        }
        last = at;
    });
    CHECK(circled > 60);
    CHECK(turned > 6.28f * 5);  // several rounds
}

TEST(SkyBirds_GeeseOnlyInAutumnAndSpring) {
    for (const auto season : {sc::Season::kAutumn, sc::Season::kSummer}) {
        Sky w;
        w.sky.Sun(10);
        w.game.frame.season = season;
        Option("sky_birds", "amount", "4");
        DefaultOptions back{"sky_birds"};
        int south = 0;
        Vec3 last{};
        w.Watch(20, [&](const std::vector<Seen>& shown) {
            // By the colour of their wings, from above or from below: nobody else in a flock has it.
            if (shown.size() < 8 * 5 || shown[0].color.r < 0.06f || shown[0].color.r > 0.09f) {
                last = {};
                return;
            }
            const Vec3 at = WingsWorld::Middle(shown);
            if (last.y > 0) south += at.z < last.z;
            last = at;
        });
        if (season == sc::Season::kAutumn) CHECK(south > 200);
        else CHECK(south < 60);
    }
}

TEST(SkyBirds_ACaveRainAndTheOpenSea) {
    Sky w;
    w.sky.Sun(10);
    REQUIRE(w.Wait(kMesh, 200));
    w.Seconds(8);
    REQUIRE(!w.Show(kMesh).empty());
    // The pause menu: nothing moves, nothing goes.
    const Vec3 before = WingsWorld::Middle(w.Show(kMesh));
    w.game.Ticks(30, 0);
    CHECK(Distance(WingsWorld::Middle(w.Show(kMesh)), before) < 1e-3f);
    // The player turns to go into a cave.
    w.game.frame.inCave = true;
    w.game.frame.inOutsideWorld = false;
    w.game.Ticks(1);
    CHECK(w.Show(kMesh).empty());
    w.game.frame.inCave = false;
    w.game.frame.inOutsideWorld = true;
    REQUIRE(w.Wait(kMesh, 300));
    w.Seconds(8);
    // A storm: they are gone within seconds, and none come.
    w.game.frame.rain = sc::Rain::kHeavy;
    w.Seconds(4);
    CHECK(w.Show(kMesh).empty());
    CHECK(!w.Wait(kMesh, 300, 0.1f));
    w.game.frame.rain = sc::Rain::kNone;
    w.land = false;  // on a raft, far out
    CHECK(!w.Wait(kMesh, 600, 0.1f));
    CHECK(w.Status().state == State::kRunning);
}

TEST(SkyBirds_CheapOnLow) {
    for (const auto tier : {sc::Tier::kLow, sc::Tier::kUltra}) {
        Sky w;
        w.game.frame.tier = tier;
        w.sky.Sun(10);
        size_t most = 0;
        w.Watch(12, [&](const std::vector<Seen>& shown) { most = std::max(most, shown.size()); });
        if (tier == sc::Tier::kLow) CHECK(most <= 18 * 8);
        CHECK(most <= 46 * 8 + 8 * 21);
    }
}

TEST(SkyBirds_LeaveNothingBehind) {
    Sky w;
    w.sky.Sun(10);
    w.LeavesNothing([&] { w.game.Ticks(900, 0.1f); });
}

TEST(SkyBirds_StayOffWithoutWhatTheyNeed) {
    for (const char* missing : {"UnityEngine.Mesh::set_colors", "Sons.Atmosphere.CloudManager::_sunLight"}) {
        LifeWorld w("sky_birds", {missing});
        w.game.Ticks(3);
        CHECK(w.Status().state == State::kUnavailable);
    }
}

TEST(SkyBirds_NeverSearch) {
    Sky w;
    w.sky.Sun(10);
    w.game.CheckPlaysWithoutSearching();
}
