// world.h and quality.h: what the fake game says arrives in the Frame.
#include "world.h"

#include <cmath>

#include "fake_game.h"
#include "quality.h"
#include "test_framework.h"

using namespace sc;
using namespace sc_test;

namespace {

const std::string kPlayer = "TheForest.Utils.LocalPlayer";
const std::string kWeather = "TheForest.World.WeatherSystem";

struct GameTime {  // Sons.Environment.TimeOfDay
    int32_t saved[6];
    int64_t ticks;
};

Frame Read() {
    Frame f;
    world::Fill(&f);
    return f;
}

struct Room4 {
    bool ceiling, walls, sealed;
};
// A building around the origin with one room.
void Build(FakeGame& game, Room4 room) {
    Obj* structure = game.New("Construction.SuperStructure");
    game.Field<Bounds>(structure, "<AABBBounds>k__BackingField") = {{0, 1, 0}, {4, 3, 4}};
    Obj* manager = game.New("Construction.SuperStructureManager");
    game.Field<Obj*>(manager, "_allSuperStructures") = game.List({structure});
    game.StaticField<Obj*>("Construction.SuperStructureManager", "_instance") = manager;
    Obj* r = game.New("Construction.SuperStructure.Room");
    game.Field<bool>(r, "ClosedCeiling") = room.ceiling;
    game.Field<bool>(r, "ClosedWalls") = room.walls;
    game.Field<bool>(r, "IsSealed") = room.sealed;
    game.On("Construction.SuperStructure::IsWithinAnyRoom", [r](Call& c) {
        *c.Arg<Obj**>(1) = r;
        c.Return(true);
    });
}

}  // namespace

TEST(World_MenuLoadingAndWorldAreToldApart) {
    FakeGame game;
    REQUIRE(world::Ready(nullptr));
    CHECK(Read().place == Place::kMenu);
    game.EnterWorld({5, 1, 7});
    Frame f = Read();
    REQUIRE(f.InWorld());
    CHECK_EQ(f.playerPos.x, 5.0f);
    CHECK_EQ(f.cameraPos.y, 2.7f);
    CHECK(f.camera && f.player && f.cameraTransform);
    CHECK_EQ(f.fieldOfView, 60.0f);
    CHECK(f.role == Role::kSingle && f.IsHost());
    game.SetStatic<int32_t>(kPlayer, "CurrentView", 0);
    CHECK(Read().place == Place::kLoading);
    game.LeaveWorld();
    CHECK(Read().place == Place::kMenu);
}

TEST(World_TheMainCameraStandsInWhenThePlayerHasNone) {
    FakeGame game;
    REQUIRE(world::Ready(nullptr));
    game.EnterWorld();
    Obj* cam = game.GetStatic<Obj*>(kPlayer, "MainCam");
    game.SetStatic<Obj*>(kPlayer, "MainCam", nullptr);
    CHECK(Read().place == Place::kLoading);
    game.SetStatic("UnityEngine.Camera", "main", cam);
    const Frame f = Read();
    CHECK(f.InWorld() && f.camera == cam);
}

TEST(World_WeatherSeasonAndTime) {
    FakeGame game;
    REQUIRE(world::Ready(nullptr));
    game.EnterWorld();
    Obj* w = game.New(kWeather);
    game.StaticField<Obj*>(kWeather, "Instance") = w;
    game.Field<int32_t>(w, "_currentRainType") = 3;
    game.Field<bool>(w, "_isSnowing") = true;
    game.Field<float>(w, "_wetnessCurrent") = 1.5f;
    game.Field<float>(w, "_windIntensity") = 0.4f;
    game.SetStatic("Sons.Atmosphere.SeasonsManager", "Instance", game.New("Sons.Atmosphere.SeasonsManager"));
    game.SetStatic<int32_t>("Sons.Atmosphere.SeasonsManager", "ActiveSeason", 3);
    game.On("Sons.Environment.TimeOfDayHolder::GetTimeOfDay", [](Call& c) {
        GameTime t{};
        t.ticks = (3 * 24 + 21) * 36000000000 + 18000000000;  // day 3, half past nine
        c.Return(t);
    });
    game.On("Sons.Environment.TimeOfDayHolder::IsNight", [](Call& c) { c.Return(true); });
    const Frame f = Read();
    CHECK(f.rain == Rain::kHeavy && f.snowing && f.season == Season::kWinter && f.night);
    CHECK_EQ(f.wetness, 1.0f);
    CHECK_EQ(f.wind, 0.4f);
    CHECK_EQ(f.hour, 21.5f);
}

TEST(World_TheRoomIsWhatTheGameSaysAboutItsWalls) {
    const std::pair<Room4, Room> cases[] = {{{true, true, true}, Room::kSealed},
                                            {{true, true, false}, Room::kWalls},
                                            {{true, false, false}, Room::kCeiling},
                                            {{false, true, false}, Room::kOpenRoof}};
    for (const auto& [room, expected] : cases) {
        FakeGame game;
        REQUIRE(world::Ready(nullptr));
        game.EnterWorld();
        Build(game, room);
        CHECK(Read().room == expected);
    }
    FakeGame game;
    REQUIRE(world::Ready(nullptr));
    game.EnterWorld({50, 0, 50});  // outside of the building's bounds: not even asked
    Build(game, {true, true, true});
    CHECK(Read().room == Room::kNone);
    CHECK_EQ(game.Calls("Construction.SuperStructure::IsWithinAnyRoom"), 0);
}

TEST(World_ATentIsARoomOfItsOwn) {
    FakeGame game;
    REQUIRE(world::Ready(nullptr));
    game.EnterWorld();
    Obj* probe = game.Component(game.NewGameObject("probe", {"Construction.ConstructionWarmthProbe"}),
                                "Construction.ConstructionWarmthProbe");
    unity::SetParent(unity::TransformOf(probe), unity::TransformOf(game.StaticField<Obj*>(kPlayer, "_instance")));
    game.Field<bool>(probe, "_isInRoom") = true;
    CHECK(Read().room == Room::kTent);
}

TEST(World_OpennessGoesFromTheFieldToTheCave) {
    FakeGame game;
    REQUIRE(world::Ready(nullptr));
    game.EnterWorld();
    Frame f;
    for (int i = 0; i < 40; ++i) f = Read();
    CHECK(f.openness > 0.99f);
    game.ray = [](Vec3, Vec3, float, RaycastHit*) { return true; };
    game.SetStatic(kPlayer, "IsInCaves", true);
    float last = f.openness;
    for (int i = 0; i < 40; ++i) {
        Sleep(10);
        f = Read();
        CHECK(f.openness <= last);
        last = f.openness;
    }
    CHECK(f.openness < 0.6f);  // glides, does not jump
    CHECK(f.openness > 0.0f);
}

TEST(World_TheRaysLookEverywhereAbove) {
    Vec3 sum{};
    for (int i = 0; i < 48; ++i) {
        const Vec3 d = world::SkyDirection(i, 48);
        CHECK(std::fabs(Length(d) - 1) < 1e-3f);
        CHECK(d.y > 0.19f);
        for (int k = 0; k < i; ++k) CHECK(Distance(d, world::SkyDirection(k, 48)) > 0.05f);
        sum = sum + d;
    }
    CHECK(std::fabs(sum.x) < 3 && std::fabs(sum.z) < 3);
    CHECK_EQ(world::OpennessOf(0), 0.0f);
    CHECK_EQ(world::OpennessOf(1), 1.0f);
    CHECK(world::OpennessOf(0.1f) > 0.3f);
}

TEST(World_ABrokenPartKeepsItsDefaultsAndTheRestWorks) {
    FakeGame game({kWeather + "::_windIntensity"});
    REQUIRE(world::Ready(nullptr));
    game.EnterWorld();
    game.On("Construction.SuperStructure::IsWithinAnyRoom", [&](Call&) { game.Throw("no room"); });
    Build(game, {true, true, true});
    game.On("Construction.SuperStructure::IsWithinAnyRoom", [&](Call&) { game.Throw("no room"); });
    const Frame f = Read();
    CHECK(f.InWorld());
    CHECK(f.room == Room::kNone);
    CHECK_EQ(f.wind, 0.0f);
    CHECK(f.season == Season::kSummer);
}

TEST(World_WithoutThePlayerClassTheModStaysOut) {
    FakeGame game({kPlayer});
    std::string why;
    CHECK(!world::Ready(&why));
    CHECK(why.find("LocalPlayer") != why.npos);
}

TEST(World_AGuestIsNotTheHost) {
    FakeGame game;
    REQUIRE(world::Ready(nullptr));
    game.EnterWorld();
    game.SetStatic("BoltNetwork", "isRunning", true);
    game.SetStatic("BoltNetwork", "isClient", true);
    CHECK(Read().role == Role::kClient);
}

// ---- Quality

TEST(Quality_StepsDownWhenSlowAndDoesNotSwing) {
    quality::Governor g(10000);
    CHECK(g.Current() == Tier::kMedium);
    double now = 0;
    const auto run = [&](double seconds, float ms) {
        for (const double end = now + seconds; now < end; now += 0.1) g.Update(now, ms, ms);
        return g.Current();
    };
    CHECK(run(29, 30) == Tier::kMedium);  // not before half a minute
    CHECK(run(5, 30) == Tier::kLow);
    CHECK(run(200, 8) == Tier::kLow);     // fast now, but it was too slow recently
    CHECK(run(110, 8) == Tier::kMedium);
    CHECK(run(60, 8) == Tier::kHigh);
    CHECK(run(200, 16) == Tier::kHigh);   // neither slow nor fast: stay
}

TEST(Quality_TheCardAndTheProcessorCountEachByItsOwnLimit) {
    const auto after = [](float gpuMs, float cpuMs) {
        quality::Governor g(10000);
        for (double now = 0; now < 100; now += 0.1) g.Update(now, gpuMs, cpuMs);
        return g.Current();
    };
    CHECK(after(8, 15) == Tier::kHigh);     // a strong card behind a usual processor
    CHECK(after(13, 8) == Tier::kMedium);
    CHECK(after(19, 8) == Tier::kLow);      // 50 frames per second at best
    CHECK(after(8, 19) == Tier::kMedium);
    CHECK(after(8, 26) == Tier::kLow);
}

TEST(Quality_AFrameLimitDoesNotCountAsSlow) {
    FakeGame game;
    game.EnterWorld();
    game.SetStatic<int32_t>("UnityEngine.SystemInfo", "graphicsMemorySize", 10240);
    game.On("UnityEngine.FrameTimingManager::GetLatestTimings", [](Call& c) {
        // totalFrameTime, main thread, waiting, render thread, card
        const double ms[] = {33.3, 7, 26, 4, 6};
        std::memcpy(unity::RawArray(c.Arg<Obj*>(1), 88).data(), ms, sizeof(ms));
        c.Return<uint32_t>(1);
    });
    game.frame.dt = 0.0333f;  // locked to 30
    Tier tier = Tier::kMedium;
    for (int i = 0; i < 4000; ++i) {
        ++game.frame.number;
        game.frame.now += 0.0333;
        tier = quality::Update(game.frame);
    }
    CHECK_EQ(quality::GpuMs(), 6.0f);
    CHECK_EQ(quality::CpuMs(), 7.0f);
    CHECK(tier == Tier::kHigh);
}

TEST(Quality_LittleVideoMemorySetsALimit) {
    quality::Governor small(4096), tiny(2048);
    double now = 0;
    for (; now < 400; now += 0.1) small.Update(now, 5, 5), tiny.Update(now, 5, 5);
    CHECK(small.Current() == Tier::kMedium);
    CHECK(tiny.Current() == Tier::kLow);
}

TEST(Quality_TheSettingWinsOverTheMeasurement) {
    FakeGame game;
    game.EnterWorld();
    game.SetStatic<int32_t>("UnityEngine.SystemInfo", "graphicsMemorySize", 10240);
    CHECK(quality::Update(game.frame) == Tier::kMedium);
    settings::Get().quality.Set("high");
    CHECK(quality::Update(game.frame) == Tier::kHigh);
    settings::Get().quality.Set("low");
    CHECK(quality::Update(game.frame) == Tier::kLow);
}

TEST(World_OnlyTheFirstTwoSecondsOfAWorldAreUnseen) {
    FakeGame game;
    REQUIRE(world::Ready(nullptr));
    const Frame menu = Read();
    CHECK(!menu.unseen);
    game.EnterWorld();
    game.SetStatic<int32_t>(kPlayer, "CurrentView", 0);
    const Frame loading = Read();
    CHECK(loading.unseen && loading.world != menu.world);
    game.SetStatic<int32_t>(kPlayer, "CurrentView", 2);
    const Frame first = Read();
    CHECK(first.InWorld() && first.unseen && first.world == loading.world);
    Sleep(2050);
    CHECK(!Read().unseen);
    // A cutscene takes the camera away: the same world, and everybody is watching.
    Obj* cam = game.GetStatic<Obj*>(kPlayer, "MainCam");
    game.SetStatic<Obj*>(kPlayer, "MainCam", nullptr);
    const Frame scene = Read();
    CHECK(scene.place == Place::kLoading && !scene.unseen && scene.world == first.world);
    game.SetStatic<Obj*>(kPlayer, "MainCam", cam);
    CHECK(!Read().unseen);
    game.LeaveWorld();
    game.EnterWorld();
    const Frame next = Read();
    CHECK(next.unseen && next.world != first.world);
}

TEST(World_TheRoomIsReadWithoutASearch) {
    FakeGame game;
    REQUIRE(world::Ready(nullptr));
    game.EnterWorld();
    for (int i = 0; i < 5; ++i) Read();
    CHECK_EQ(game.Calls("UnityEngine.Object::FindObjectsByType"), 0);
}
