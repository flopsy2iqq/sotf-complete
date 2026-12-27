// indoor_muffle and what it knows about its surroundings (sound_space.h), with
// the rays of a real cabin and the sounds of the game's own banks.
#include "../src/features/sound_space.h"

#include "sound_bench.h"
#include "sound_house.h"

using namespace sc;
using namespace sc_test;

namespace {

constexpr const char* kRain = "event:/ambient/amb_streamed/rain";
constexpr const char* kThunder = "event:/SotF Events/Ambient/Thunder/thunder_close";
constexpr const char* kTrees = "event:/ambient/wind/wind_trees";
constexpr const char* kBrook = "event:/SotF Events/Ambient/Water/stream_babbling";

// Lets the space look around for some seconds without any feature.
float Look(FakeGame& game, float seconds, float dt = 0.016f) {
    for (float t = 0; t < seconds; t += dt) {
        game.frame.now += dt;
        game.frame.dt = dt;
        ++game.frame.number;
        sound::Space::Get().Update(game.frame);
    }
    return sound::Space::Get().Exposure();
}

struct Cabin {
    FakeGame game;
    House house{game};
    Cabin() {
        game.EnterWorld();
        game.frame.cameraPos = {0, 0, 0};
        game.frame.now += 100;  // later than any other test: a new world
        game.frame.openness = 0;
        game.frame.room = Room::kSealed;
    }
};

}  // namespace

TEST(Space_ADoorAndAWindowLetTheOutsideIn) {
    Cabin c;
    const float shut = Look(c.game, 3);
    c.house.window = true;
    const float window = Look(c.game, 3);
    c.house.door = true;
    const float both = Look(c.game, 3);
    c.house.window = false;
    const float door = Look(c.game, 3);
    c.game.frame.cameraPos = {0, 0, 2.9f};  // on the doorstep
    const float doorstep = Look(c.game, 3);
    c.house.walls = false;
    c.game.frame.cameraPos = {0, 0, 0};
    const float posts = Look(c.game, 3);
    std::printf("  exposure: shut %.2f, window %.2f, door %.2f, both %.2f, doorstep %.2f, a roof on posts %.2f\n", shut,
                window, door, both, doorstep, posts);
    CHECK_EQ(shut, 0.0f);
    CHECK(window > 0.15f && door > window - 0.05f && both > door);
    CHECK(doorstep > door + 0.1f && doorstep < 0.9f);
    CHECK(posts > 0.8f && posts < 0.9f);
}

TEST(Space_GlidesThroughADoorAndSnapsAfterLoading) {
    Cabin c;
    // Loaded into a closed house: at once closed, no slow fade of the rain.
    CHECK(Look(c.game, 0.4f) < 0.05f);
    Look(c.game, 3);
    c.house.door = true;
    float last = 0, biggest = 0;
    for (int i = 0; i < 180; ++i) {
        const float now = Look(c.game, 0.016f);
        biggest = std::max(biggest, std::fabs(now - last));
        last = now;
    }
    CHECK(last > 0.2f);
    CHECK(biggest < 0.05f);  // of the whole way per frame: nothing jumps
}

TEST(Space_TheOpenCostsNoRays) {
    Cabin c;
    c.game.frame.room = Room::kNone;
    c.game.frame.openness = 0.95f;
    const int before = c.house.rays;
    CHECK_EQ(Look(c.game, 2), 1.0f);
    CHECK_EQ(c.house.rays, before);
    // Indoors two directions per 1/30 s and one column per 0.1 s, two rays each.
    c.game.frame.room = Room::kSealed;
    c.game.frame.openness = 0;
    Look(c.game, 2);
    const int start = c.house.rays;
    Look(c.game, 10);
    const float perTick = static_cast<float>(c.house.rays - start) / 625;
    std::printf("  %.1f rays per tick indoors\n", perTick);
    CHECK(perTick < 3);
}

TEST(Space_KnowsRoofsTentsAndCaves) {
    {
        Cabin c;
        Look(c.game, 1);
        auto& space = sound::Space::Get();
        CHECK(space.RoofAbove() == sound::Roof::kWood);
        CHECK(std::fabs(space.RoofHeight() - 0.9f) < 0.01f);
        CHECK_EQ(space.Drum(), 1.0f);
        CHECK(space.Width() > 5 && space.Width() < 9);
        c.house.upstairs = true;
        Look(c.game, 1);
        CHECK(space.Drum() < 0.4f && space.Drum() > 0.3f);
        c.house.roof = false;
        c.house.upstairs = false;
        Look(c.game, 1);
        CHECK(space.RoofAbove() == sound::Roof::kNone);
        CHECK_EQ(space.Drum(), 0.0f);
        c.game.frame.inCave = true;
        CHECK_EQ(Look(c.game, 3), 0.0f);
        CHECK(!space.Underground());
    }
    {
        FakeGame game;
        House tarp(game, "PresetTentTarpFlatElement(Clone)");
        game.EnterWorld();
        game.frame.cameraPos = {0, 0, 0};
        game.frame.now += 300;
        game.frame.openness = 0;
        game.frame.room = Room::kSealed;
        const float cloth = Look(game, 3);
        CHECK(sound::Space::Get().RoofAbove() == sound::Roof::kCloth);
        CHECK(cloth > 0.35f && cloth < 0.5f);  // cloth keeps the rain off, not its sound
        tarp.roof = tarp.walls = false;        // a tent that rays go through
        game.frame.openness = 1;
        game.frame.room = Room::kTent;
        const float tent = Look(game, 3);
        CHECK(tent > 0.5f && tent < 0.6f);
        // Far below the ground, in a bunker.
        game.frame.cameraPos = {0, -40, 0};
        game.frame.openness = 0;
        game.frame.room = Room::kNone;
        Look(game, 3);
        CHECK(sound::Space::Get().Underground());
    }
    const auto roof = [](const char* name) {
        sound::Roof r = sound::Roof::kCloth;
        return sound::RoofFromName(name, &r) ? r : sound::Roof::kCloth;
    };
    CHECK(roof("GrayRockCliffGBCollider") == sound::Roof::kStone);
    CHECK(roof("CrashedHelicopterCollisionPrimitives") == sound::Roof::kMetal);
    CHECK(roof("_TreeArbutusAColliderA") == sound::Roof::kNone);
    CHECK(roof("LogPlankQuarterX1Element(Clone)") == sound::Roof::kWood);
    CHECK(roof("Collider") == sound::Roof::kCloth);  // says nothing
}

TEST(Space_ATreeOverheadIsNoRoof) {
    FakeGame game;
    House house(game, "Collider");
    house.walls = false;
    game.EnterWorld();
    game.frame.cameraPos = {0, 0, 0};
    game.frame.now += 500;
    game.frame.openness = 0.7f;  // among trees, one of them leans over the head
    game.frame.room = Room::kNone;
    Look(game, 3);
    CHECK(sound::Space::Get().RoofAbove() == sound::Roof::kNone);
    CHECK_EQ(sound::Space::Get().Drum(), 0.0f);
    game.frame.room = Room::kCeiling;  // a roof on posts the player built
    Look(game, 3);
    CHECK(sound::Space::Get().RoofAbove() == sound::Roof::kWood);
    CHECK_EQ(sound::Space::Get().Drum(), 1.0f);
}

TEST(IndoorMuffle_RainWindAndThunderIndoors) {
    SoundWorld w;
    if (!w.Open()) return;
    House house(w.game);
    w.game.Only("indoor_muffle");
    const fmod::Bus bus = fmod::FindBus(sound::kSurfaceBus);

    const auto hear = [&](const char* path, Vec3 position, float wait, float listen, const char* what) {
        w.Preload(path);
        fmod::OwnEvent own;
        REQUIRE(own.Start(fmod::Find(path), position));
        own.Get().Set("size", 1);
        w.Settle();
        w.Run(wait);
        const Levels heard = w.Listen(listen);
        heard.Print(what);
        own.Stop(false);
        w.Run(0.3f);
        return heard;
    };
    // The game picks one of several recordings each time, some 10 dB apart: only
    // the average of many says what the feature does.
    const auto often = [&](const char* path, Vec3 position, int takes, float seconds, const char* what) {
        w.Preload(path);
        const auto from = w.Now();
        for (int i = 0; i < takes; ++i) {
            fmod::OwnEvent own;
            REQUIRE(own.Start(fmod::Find(path), position));
            w.Run(seconds);
            own.Stop(false);
        }
        const Levels heard = w.Measure(from, w.Now());
        heard.Print(what);
        return heard;
    };
    const auto inside = [&](bool door) {
        w.game.frame.openness = 0;
        w.game.frame.room = Room::kSealed;
        house.door = door;
        w.Run(3);
    };
    const auto outside = [&] {
        w.game.frame.openness = 1;
        w.game.frame.room = Room::kNone;
        w.Run(3);
    };
    // Rain. The bench runs faster than time, and a disk that is busy or cold
    // delivers the first recording too late: again, until it can be heard.
    Levels rainOut = hear(kRain, {}, 14, 5, "rain, outside");
    for (int i = 0; i < 4 && rainOut.all < -45; ++i) rainOut = hear(kRain, {}, 14, 5, "rain, outside");
    inside(true);
    const Levels rainDoor = hear(kRain, {}, 14, 5, "rain, inside, door open");
    inside(false);
    const Levels rainIn = hear(kRain, {}, 14, 5, "rain, inside, all closed");
    CHECK(rainIn.all < rainOut.all - 12);
    CHECK(rainIn.High() < rainOut.High() - 25);
    CHECK(rainDoor.all < rainOut.all - 5 && rainDoor.all > rainIn.all + 2);
    // Thunder keeps its body: duller, still big.
    outside();
    const Levels thunderOut = often(kThunder, {0, 700, 700}, 14, 4, "14 thunderclaps, outside");
    inside(false);
    const Levels thunderIn = often(kThunder, {0, 700, 700}, 14, 4, "14 thunderclaps, inside");
    CHECK(thunderIn.Low() < thunderOut.Low() - 2 && thunderIn.Low() > thunderOut.Low() - 9);
    CHECK(thunderIn.High() < thunderOut.High() - 15);
    // The wind in the trees leaves the mix like thunder does.
    fmod::SetGlobal("wind", 0.8f);
    const Levels treesIn = often(kTrees, {0, 3, 6}, 5, 6, "wind in a tree, inside");
    outside();
    const Levels treesOut = often(kTrees, {0, 3, 6}, 5, 6, "wind in a tree, outside");
    CHECK(treesIn.all < treesOut.all - 5 && treesIn.High() < treesOut.High() - 20);

    // Switched on and off: nothing of it stays on the bus.
    fmod::OwnEvent rain;
    REQUIRE(rain.Start(fmod::Find(kRain)));
    w.Settle();
    inside(false);
    for (int i = 0; i < 10; ++i) {
        CHECK(bus.Volume() < 0.7f);
        settings::SetMode(*Feature::Find("indoor_muffle"), Mode::kOff);
        runner::SettingsChanged();
        w.Run(0.1f);
        CHECK_EQ(bus.Volume(), 1.0f);
        CHECK_EQ(sound::g_muffle.closed, 0.0f);
        settings::SetMode(*Feature::Find("indoor_muffle"), Mode::kOn);
        runner::SettingsChanged();
        w.Run(2);
    }
    settings::SetMode(*Feature::Find("indoor_muffle"), Mode::kOff);
    runner::SettingsChanged();
    w.Run(10);
    const Levels off = w.Listen(5);
    off.Print("rain, switched off again, inside");
    CHECK(off.High() > rainOut.High() - 4);
}

TEST(IndoorMuffle_ABrookToo) {
    SoundWorld w;
    if (!w.Open()) return;
    House house(w.game);
    w.game.Only("indoor_muffle");
    w.Preload(kBrook);
    fmod::OwnEvent brook;
    REQUIRE(brook.Start(fmod::Find(kBrook), {0, -1.6f, 12}));
    w.Settle();
    w.Run(4);
    const Levels outside = w.Listen(4);
    outside.Print("a brook, outside");
    w.game.frame.openness = 0;
    w.game.frame.room = Room::kSealed;
    w.Run(4);
    const Levels inside = w.Listen(4);
    inside.Print("a brook, inside, all closed");
    CHECK(inside.High() < outside.High() - 20 && inside.all < outside.all - 8);
    w.game.frame.inCave = true;  // water in a cave is not behind a wall
    w.Run(4);
    const Levels cave = w.Listen(4);
    cave.Print("a brook, in a cave");
    CHECK(cave.High() > outside.High() - 4);
}

TEST(IndoorMuffle_LeavesTheBusAsItWasWhenTheWorldEnds) {
    SoundWorld w;
    if (!w.Open()) return;
    House house(w.game);
    w.game.Only("indoor_muffle");
    const fmod::Bus bus = fmod::FindBus(sound::kSurfaceBus);
    bus.SetVolume(0.5f);  // somebody's setting
    w.game.frame.openness = 0;
    w.game.frame.room = Room::kSealed;
    fmod::OwnEvent thunder;
    REQUIRE(thunder.Start(fmod::Find(kThunder), {0, 700, 700}));
    w.Settle();
    w.Run(3);
    CHECK(bus.Volume() < 0.4f);
    bus.SetVolume(0.8f);  // the player moves a slider: kept, and muffled again
    w.Run(0.2f);
    CHECK(bus.Volume() > 0.4f && bus.Volume() < 0.6f);
    thunder.Stop(false);  // an instance that ends takes its effect along
    w.Run(0.5f);
    w.game.LeaveWorld();
    w.Run(0.2f);
    CHECK_EQ(bus.Volume(), 0.8f);
    CHECK(runner::StatusOf(*Feature::Find("indoor_muffle")).state == runner::State::kWaiting);
}
