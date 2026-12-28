// Whether a player sees the animals at all: how many pixels wide each one is where it
// usually flies, on a screen of 1080 lines with a field of view of 85 degrees, and
// how much of its time it spends in the picture. Measured on the triangles that are
// drawn, not on what the features say. And the autopilot's "animal", which lets one
// appear in front of the camera on demand (life_stage.h).
//
// The crows that a shot startles and the calls from afar need the game's sounds:
// test_startled_crows.cpp and test_distant_calls.cpp.
#include "../src/features/autopilot_tools.h"
#include "../src/features/life_stage.h"
#include "wings_world.h"

using namespace sc;
using namespace sc_test;

namespace {

constexpr const char* kBirds = "sotf-complete birds";
constexpr const char* kBats = "sotf-complete bats";
constexpr const char* kFish = "sotf-complete fish";
constexpr const char* kButterflies = "sotf-complete butterflies";
constexpr const char* kDragonflies = "sotf-complete dragonflies";

struct Watched {
    std::vector<float> pixels;  // of every animal in every look
    int inside = 0;             // of them in the picture
    float Share() const { return static_cast<float>(inside) / static_cast<float>(std::max<size_t>(pixels.size(), 1)); }
    // The width that so large a share of them has at least.
    float Of(float share) {
        if (pixels.empty()) return 0;
        std::sort(pixels.begin(), pixels.end());
        return pixels[static_cast<size_t>((1 - share) * static_cast<float>(pixels.size() - 1))];
    }
};

void Look(WingsWorld& w, const char* mesh, float gap, Watched* seen) {
    for (const Animal& a : w.Animals(mesh, gap)) {
        seen->pixels.push_back(a.pixels);
        seen->inside += w.InPicture(a.at);
    }
}

Watched Watch(WingsWorld& w, const char* mesh, float gap, float seconds) {
    Watched seen;
    for (float t = 0; t < seconds; t += 0.2f) {
        w.Seconds(0.2f);
        Look(w, mesh, gap, &seen);
    }
    return seen;
}

}  // namespace

TEST(LifeSize_ButterfliesAndDragonfliesBeforeTheEyes) {
    WingsWorld meadow("butterflies");
    meadow.Seconds(20);
    Watched b = Watch(meadow, kButterflies, 0.2f, 90);
    std::printf("  butterflies: half of them %.0f pixels, nine of ten %.0f, %.0f %% in the picture\n",
                static_cast<double>(b.Of(0.5f)), static_cast<double>(b.Of(0.9f)), static_cast<double>(b.Share() * 100));
    CHECK(b.pixels.size() > 1000);
    CHECK(b.Of(0.5f) > 11 && b.Of(0.9f) > 6);
    CHECK(b.Share() > 0.7f);

    WingsWorld shore("dragonflies");
    shore.lakes.push_back({-30, 30, 3, 40, 19.4f});
    shore.Seconds(20);
    Watched d = Watch(shore, kDragonflies, 0.25f, 90);
    std::printf("  dragonflies: half of them %.0f pixels, nine of ten %.0f, %.0f %% in the picture\n",
                static_cast<double>(d.Of(0.5f)), static_cast<double>(d.Of(0.9f)), static_cast<double>(d.Share() * 100));
    CHECK(d.pixels.size() > 1000);
    CHECK(d.Of(0.5f) > 14 && d.Of(0.9f) > 8);
    CHECK(d.Share() > 0.7f);
}

TEST(LifeSize_AfterThePlayerHasTurnedRound) {
    WingsWorld w("butterflies");
    w.Seconds(30);
    w.game.frame.cameraForward = {0, 0, -1};
    w.Seconds(12);
    Watched seen = Watch(w, kButterflies, 0.2f, 30);
    CHECK(seen.pixels.size() > 200);
    CHECK(seen.Share() > 0.6f);
}

TEST(LifeSize_BatsAgainstTheSunset) {
    WingsWorld w("dusk_bats");
    w.sky.Sun(2);
    w.game.frame.hour = 18;
    w.Seconds(20);
    Watched seen = Watch(w, kBats, 0.45f, 60);
    std::printf("  bats: half of them %.0f pixels, nine of ten %.0f, %.0f %% in the picture\n",
                static_cast<double>(seen.Of(0.5f)), static_cast<double>(seen.Of(0.9f)), static_cast<double>(seen.Share() * 100));
    CHECK(seen.pixels.size() > 1000);
    CHECK(seen.Of(0.5f) > 20 && seen.Of(0.9f) > 11);
    CHECK(seen.Share() > 0.55f);
}

TEST(LifeSize_TheFishAtItsHighest) {
    WingsWorld w("fish_jump");
    w.lakes.push_back({-60, 60, 5, 120, 19.5f});
    w.sky.Sun(8);
    Watched seen;
    for (int i = 0; i < 40; ++i) {
        REQUIRE(w.Wait(kFish, 200));
        w.Seconds(0.3f);
        Look(w, kFish, 2, &seen);
        while (!w.Show(kFish).empty()) w.game.Ticks(1, 1.0f / 30);
    }
    std::printf("  fish: half of them %.0f pixels, nine of ten %.0f\n", static_cast<double>(seen.Of(0.5f)),
                static_cast<double>(seen.Of(0.9f)));
    CHECK(seen.pixels.size() > 30);
    CHECK(seen.Of(0.5f) > 20 && seen.Of(0.9f) > 12);
    CHECK(seen.Share() > 0.9f);
}

// For how long each flock can be seen as what it is, by a player who looks straight
// ahead all the time, in an hour and a half.
TEST(LifeSize_FlocksOnTheirWayThroughThePicture) {
    struct Kind {
        const char* name;
        float gap;     // metres: less than from one bird to the next, more than from a wing to the other
        float wanted;  // pixels
        int flocks = 0;
        std::vector<float> seconds, largest;
        int readable = 0;  // of the Vs
    };
    Kind kinds[] = {{"small birds", 0.85f, 10}, {"crows", 1.25f, 14}, {"geese", 2.2f, 16}, {"a bird of prey", 2.6f, 16}};
    WingsWorld w("sky_birds");
    sc_test::Option("sky_birds", "amount", "4");
    DefaultOptions back{"sky_birds"};
    for (int hour = 0; hour < 2; ++hour) {
        w.sky.Sun(hour ? 50.0f : 10.0f);
        w.game.frame.season = hour ? Season::kSummer : Season::kAutumn;
        Kind* kind = nullptr;
        float good = 0, largest = 0, vee = 0;
        for (float t = 0; t < 45 * 60; t += 0.2f) {
            w.game.Ticks(1, 0.2f);
            const auto shown = w.Show(kBirds);
            if (shown.empty()) {
                if (kind) {
                    ++kind->flocks;
                    kind->seconds.push_back(good);
                    kind->largest.push_back(largest);
                    kind->readable += vee >= 3;
                }
                kind = nullptr;
                good = largest = vee = 0;
                continue;
            }
            if (!kind) {  // by the colour of the wing, from above or from below
                const Color c = shown[0].color;
                kind = &kinds[c.r < 0.03f ? 1 : c.r < 0.055f ? 0 : c.r > 0.1f || c.g < c.r * 0.7f ? 3 : 2];
            }
            std::vector<Animal> inside;
            for (const Animal& a : w.Animals(kBirds, kind->gap))
                if (w.InPicture(a.at)) inside.push_back(a);
            if (inside.empty()) continue;
            std::vector<float> wide;
            for (const Animal& a : inside) wide.push_back(a.pixels);
            std::nth_element(wide.begin(), wide.begin() + static_cast<ptrdiff_t>(wide.size() / 2), wide.end());
            const float middle = wide[wide.size() / 2];
            largest = std::max(largest, middle);
            if (middle >= kind->wanted) good += 0.2f;
            // A V is one when it is a quarter as high on the screen as it is long, less is a line,
            // and when each of its geese is more than a dot.
            if (kind == &kinds[2] && middle > 9 && inside.size() >= 8 && w.Flatness(inside) > 0.25f) vee += 0.2f;
        }
    }
    for (Kind& k : kinds) {
        REQUIRE(k.flocks >= 5);
        std::sort(k.seconds.begin(), k.seconds.end());
        std::sort(k.largest.begin(), k.largest.end());
        const size_t half = k.seconds.size() / 2, fifth = k.seconds.size() / 5;
        std::printf("  %s: %d, above %.0f pixels for %.0f s, four of five for %.0f s; the largest %.0f pixels, %d Vs\n", k.name,
                    k.flocks, static_cast<double>(k.wanted), static_cast<double>(k.seconds[half]),
                    static_cast<double>(k.seconds[fifth]), static_cast<double>(k.largest[half]), k.readable);
        CHECK(k.seconds[half] >= 4);
        CHECK(k.seconds[fifth] >= 2);
        CHECK(k.largest[half] > k.wanted * 1.2f);
    }
    CHECK(kinds[2].readable * 10 >= kinds[2].flocks * 8);
}

TEST(LifeSize_WhatTheScreenShows) {
    CHECK(std::fabs(life::kFocal - 540 / std::tan(42.5f * 0.0174533f)) < 1);
    CHECK(std::fabs(life::PixelsWide(1, 10) - 58.9f) < 0.01f);
    // In front of the eye, higher when the player looks ahead, and never behind.
    for (const Vec3 look : {Vec3{0, 0, 1}, Vec3{0, 0.6f, 0.8f}, Vec3{0, -0.8f, 0.6f}, Vec3{0, 1, 0}, Vec3{0, -1, 0}}) {
        const Vec3 at = life::InView({5, 20, 5}, look, 30, 0.3f);
        CHECK(std::fabs(Distance(at, {5, 20, 5}) - 30) < 1e-2f);
        CHECK(at.y > 28 && at.z > 5);
    }
}

// Asks as the autopilot does, in the worst weather, and looks at what is drawn.
TEST(LifeStage_EveryAnimalAppearsBeforeTheCameraWhenAsked) {
    struct Case {
        const char *feature, *kind, *mesh;
        float gap, least, share;
    };
    const auto commands = autopilot::LifeCommands();
    REQUIRE(commands.size() == 1 && std::string(commands[0].name) == "animal");
    // Out of the cave only the first bat is there yet, and its wings may be half shut.
    for (const Case& c : {Case{"sky_birds", "small", kBirds, 0.85f, 10, 0.8f}, Case{"sky_birds", "crows", kBirds, 1.25f, 15, 0.8f},
                          Case{"sky_birds", "geese", kBirds, 2.2f, 20, 0.8f}, Case{"sky_birds", "hawk", kBirds, 2.6f, 16, 1},
                          Case{"dusk_bats", "bats", kBats, 0.5f, 16, 0.9f}, Case{"dusk_bats", "cave", kBats, 0.5f, 7, 0.5f},
                          Case{"fish_jump", "", kFish, 2, 20, 1}, Case{"butterflies", "", kButterflies, 0.2f, 12, 0.9f},
                          Case{"dragonflies", "", kDragonflies, 0.25f, 16, 0.9f}}) {
        WingsWorld w(c.feature);
        w.lakes.push_back({-60, 60, 5, 120, 19.5f});
        w.sky.Sun(-30);  // a winter's night with a storm
        w.game.frame.season = Season::kWinter;
        w.game.frame.rain = Rain::kHeavy;
        w.game.frame.wind = 1;
        w.Seconds(4);
        CHECK(w.Show(c.mesh).empty());
        autopilot::Args args{c.feature};
        if (*c.kind) args.push_back(c.kind);
        int step = 0;
        double retry = 0, limit = commands[0].limit;
        std::string note;
        float waited = 0;
        while (!commands[0].run(args, w.game.frame, {waited == 0, waited, step, retry, limit, note})) {
            w.game.Ticks(1, 1.0f / 30);
            waited += 1.0f / 30;
            REQUIRE(waited < 2);
        }
        Watched seen;
        Look(w, c.mesh, c.gap, &seen);
        const life::Stage* stage = life::Stage::Find(c.feature);
        std::printf("  %s %s: %s\n", c.feature, c.kind, stage->Answer().c_str());
        CHECK(!stage->Refused() && stage->Asked() < 0);
        CHECK(!seen.pixels.empty());
        std::printf("    drawn: %zu, half of them %.0f pixels, %.0f %% in the picture\n", seen.pixels.size(),
                    static_cast<double>(seen.Of(0.5f)), static_cast<double>(seen.Share() * 100));
        CHECK(seen.Of(0.5f) > c.least);
        CHECK(seen.Share() >= c.share);
        // Long enough for a photograph, and then it is over without anybody's help.
        if (std::string(c.feature) != "fish_jump") {
            w.Seconds(1.5f);
            CHECK(!w.Show(c.mesh).empty());
        }
        w.Seconds(200, 0.1f);
        CHECK(w.Show(c.mesh).empty());
        CHECK(w.Status().state == runner::State::kRunning);
    }
}

TEST(LifeStage_SaysWhyNothingAppears) {
    const auto animal = autopilot::LifeCommands()[0];
    const auto fails = [&](const autopilot::Args& args, const Frame& frame, double elapsed) {
        int step = 0;
        double retry = 0, limit = animal.limit;
        std::string note;
        try {
            animal.run(args, frame, {elapsed == 0, elapsed, step, retry, limit, note});
        } catch (const std::exception& e) {
            return std::string(e.what());
        }
        return std::string();
    };
    WingsWorld w("fish_jump");
    w.Seconds(4);
    CHECK(fails({"dog"}, w.game.frame, 0).find("sky_birds") != std::string::npos);
    CHECK(fails({"sky_birds", "penguin"}, w.game.frame, 0).find("geese") != std::string::npos);
    CHECK(fails({"fish_jump"}, w.game.frame, 0).empty());
    w.game.Ticks(1);
    CHECK(fails({"fish_jump"}, w.game.frame, 0.1).find("no lake") != std::string::npos);
    // It is off: nobody answers, and nothing turns up later.
    CHECK(fails({"butterflies"}, w.game.frame, 0).empty());
    CHECK(fails({"butterflies"}, w.game.frame, 9.8).find("does not answer") != std::string::npos);
    CHECK(life::Stage::Find("butterflies")->Asked() < 0);
}
