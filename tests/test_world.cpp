// world.h and quality.h: what the fake game says arrives in the Frame.
#include "world.h"

#include <cmath>

#include "clock.h"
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
// The same on a clock of the test's own, so long after the last one.
double g_time = 0;
Frame ReadAfter(double seconds) {
    SetRealSecondsForTest([] { return g_time; });
    g_time += seconds;
    return Read();
}
// Frames of a tenth of a second.
Frame Pass(double seconds) {
    Frame f;
    for (double t = 0; t < seconds; t += 0.1) f = ReadAfter(0.1);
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

// While a film is recorded the game counts a sixtieth of a second for a picture
// that takes a third of one to write; what the mod fades has to do the same.
TEST(World_DuringARecordingTimeIsTheFilms) {
    FakeGame game;
    REQUIRE(world::Ready(nullptr));
    game.EnterWorld();
    ReadAfter(0);  // the first frame has no length
    const Frame before = ReadAfter(0.02);
    CHECK(std::fabs(before.dt - 0.02f) < 1e-4f);
    world::SetFilmStep(1 / 60.0f);
    const Frame first = ReadAfter(0.3), second = ReadAfter(0.3);
    CHECK(std::fabs(second.dt - 1 / 60.0f) < 1e-5f);
    CHECK(std::fabs(second.now - first.now - 1 / 60.0) < 1e-6);
    world::SetFilmStep(0);
    const Frame after = ReadAfter(0.02);
    CHECK(std::fabs(after.dt - 0.02f) < 1e-4f);
    CHECK(std::fabs(after.now - second.now - 0.02) < 1e-6);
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
    quality::Governor g(Tier::kMedium);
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
        quality::Governor g(Tier::kMedium);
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

TEST(Quality_PlentyOfRoomGivesOneStepMoreButNeverMoreThanTheMemoryAllows) {
    const auto after = [](Tier start, Tier limit) {
        quality::Governor g(start, limit);
        for (double now = 0; now < 400; now += 0.1) g.Update(now, 5, 5);
        return g.Current();
    };
    CHECK(after(Tier::kLow, Tier::kUltra) == Tier::kMedium);
    CHECK(after(Tier::kHigh, Tier::kUltra) == Tier::kUltra);
    CHECK(after(Tier::kUltra, Tier::kUltra) == Tier::kUltra);
    CHECK(after(Tier::kMedium, Tier::kMedium) == Tier::kMedium);
    CHECK(quality::Governor(Tier::kUltra, Tier::kLow).Current() == Tier::kLow);
}

void GiveComputer(FakeGame& game, const char* card, int32_t cardMemory, const char* processor, int32_t threads) {
    const std::string info = "UnityEngine.SystemInfo";
    game.SetStatic<Obj*>(info, "graphicsDeviceName", game.String(card));
    game.SetStatic<int32_t>(info, "graphicsMemorySize", cardMemory);
    game.SetStatic<Obj*>(info, "processorType", game.String(processor));
    game.SetStatic<int32_t>(info, "processorCount", threads);
    game.SetStatic<int32_t>(info, "systemMemorySize", 16334);
    game.SetStatic<int32_t>("UnityEngine.Screen", "width", 1920);
    game.SetStatic<int32_t>("UnityEngine.Screen", "height", 1080);
}

TEST(Quality_StartsWithWhatSuitsTheComputer) {
    FakeGame game;
    GiveComputer(game, "NVIDIA GeForce RTX 3080", 10053, "Intel(R) CC150 CPU @ 3.50GHz", 16);
    CHECK(quality::Update(game.frame) == Tier::kUltra);  // already in the main menu
    CHECK(quality::Automatic() == Tier::kUltra);
    CHECK(quality::Machine().card == "NVIDIA GeForce RTX 3080");
    CHECK_EQ(quality::Machine().threads, 16);
    CHECK_EQ(quality::Machine().height, 1080);
    // The next world with a larger picture.
    game.SetStatic<int32_t>("UnityEngine.Screen", "width", 3840);
    game.SetStatic<int32_t>("UnityEngine.Screen", "height", 2160);
    CHECK(quality::Update(game.frame) == Tier::kUltra);
    game.EnterWorld();
    CHECK(quality::Update(game.frame) == Tier::kMedium);
}

TEST(Quality_WorksWithoutKnowingTheComputer) {
    FakeGame game({"UnityEngine.SystemInfo::get_graphicsDeviceName"});
    game.EnterWorld();
    CHECK(quality::Update(game.frame) == Tier::kMedium);
    CHECK(quality::Machine().card.empty());
}

TEST(Quality_TheChosenPresetWinsOverTheComputer) {
    FakeGame game;
    GiveComputer(game, "NVIDIA GeForce RTX 3080", 10053, "", 16);
    game.EnterWorld();
    settings::Get().quality.Set("low");
    CHECK(quality::Update(game.frame) == Tier::kLow);
    settings::Get().quality.Set("ultra");
    CHECK(quality::Update(game.frame) == Tier::kUltra);
    settings::Get().quality.Set("high");
    CHECK(quality::Update(game.frame) == Tier::kHigh);
    CHECK(quality::Automatic() == Tier::kUltra);
}

TEST(World_OnlyTheFirstTwoSecondsOfAWorldAreUnseen) {
    FakeGame game;
    REQUIRE(world::Ready(nullptr));
    const Frame menu = ReadAfter(0);
    CHECK(!menu.unseen);
    game.EnterWorld();
    game.SetStatic<int32_t>(kPlayer, "CurrentView", 0);
    const Frame loading = ReadAfter(0.02);
    CHECK(loading.unseen && loading.world != menu.world);
    game.SetStatic<int32_t>(kPlayer, "CurrentView", 2);
    const Frame first = ReadAfter(0.02);
    CHECK(first.InWorld() && first.unseen && first.world == loading.world);
    for (int i = 0; i < 95; ++i) CHECK(ReadAfter(0.02).unseen);
    for (int i = 0; i < 10; ++i) ReadAfter(0.02);
    CHECK(!ReadAfter(0.02).unseen);
    // A cutscene takes the camera away: the same world, and everybody is watching.
    Obj* cam = game.GetStatic<Obj*>(kPlayer, "MainCam");
    game.SetStatic<Obj*>(kPlayer, "MainCam", nullptr);
    const Frame scene = ReadAfter(0.02);
    CHECK(scene.place == Place::kLoading && !scene.unseen && scene.world == first.world);
    game.SetStatic<Obj*>(kPlayer, "MainCam", cam);
    CHECK(!ReadAfter(0.02).unseen);
    game.LeaveWorld();
    game.EnterWorld();
    const Frame next = ReadAfter(0.02);
    CHECK(next.unseen && next.world != first.world);
}

// The first frame of the real game takes some three seconds, and the screen is
// still black after it.
TEST(World_ALongFirstFrameDoesNotUseUpTheBlackScreen) {
    FakeGame game;
    REQUIRE(world::Ready(nullptr));
    game.EnterWorld();
    CHECK(ReadAfter(0.02).unseen);
    CHECK(ReadAfter(3).unseen);
    for (int i = 0; i < 15; ++i) CHECK(ReadAfter(0.1).unseen);
    for (int i = 0; i < 6; ++i) ReadAfter(0.1);
    CHECK(!ReadAfter(0.1).unseen);
}

// Looking up names and layers takes some 50 ms, once.
TEST(World_WhatIsSlowTheFirstTimeIsReadBehindTheBlackScreen) {
    FakeGame game;
    REQUIRE(world::Ready(nullptr));
    ReadAfter(0);
    game.EnterWorld();
    CHECK(ReadAfter(0.02).unseen);
    const std::string names = "UnityEngine.LayerMask::NameToLayer";
    const int first = game.Calls(names);
    CHECK(first > 0);
    CHECK_EQ(game.Calls("UnityEngine.Physics::Raycast"), 2);
    Pass(5);
    CHECK_EQ(game.Calls(names), first);
}

TEST(World_TheRoomIsReadWithoutASearch) {
    FakeGame game;
    REQUIRE(world::Ready(nullptr));
    game.EnterWorld();
    for (int i = 0; i < 5; ++i) Read();
    CHECK_EQ(game.Calls("UnityEngine.Object::FindObjectsByType"), 0);
}

// ---- The role, which decides what a player may change for everybody

TEST(World_AGuestIsAGuestAlsoWhileTheNetworkGoesDown) {
    FakeGame game;
    REQUIRE(world::Ready(nullptr));
    ReadAfter(0);
    game.EnterWorld();
    game.SetStatic("BoltNetwork", "isRunning", true);
    game.SetStatic("BoltNetwork", "isClient", true);
    game.On("BoltNetwork::get_IsSinglePlayer", [&](Call&) { game.Throw("NullReferenceException"); });
    CHECK(Pass(2).role == Role::kClient);
    game.SetStatic("BoltNetwork", "isClient", false);  // the socket is gone, and it still "runs"
    CHECK(Pass(8).role == Role::kClient);
}

TEST(World_ThreeSessionsThatEndedBadlyDoNotMakeAHost) {
    FakeGame game;
    REQUIRE(world::Ready(nullptr));
    ReadAfter(0);
    game.EnterWorld();
    bool dying = false;
    game.On("BoltNetwork::get_IsSinglePlayer", [&](Call& c) {
        if (dying) game.Throw("NullReferenceException");
        c.Return(false);
    });
    for (int i = 0; i < 4; ++i) {
        game.SetStatic("BoltNetwork", "isRunning", true);
        CHECK(Pass(6).role == Role::kServer);
        dying = true;
        CHECK(Pass(1.5).role == Role::kServer);  // it keeps what it was
        dying = false;
        game.SetStatic("BoltNetwork", "isRunning", false);
        CHECK(Pass(7).role == Role::kSingle);
    }
    game.SetStatic("BoltNetwork", "isRunning", true);
    game.SetStatic("BoltNetwork", "isClient", true);
    CHECK(Pass(2).role == Role::kClient);
}

TEST(World_WithoutAnAnswerFromTheNetworkNobodyIsTheHost) {
    FakeGame older({"BoltNetwork::get_isClient"});
    REQUIRE(world::Ready(nullptr));
    older.EnterWorld();
    CHECK(ReadAfter(0).role == Role::kClient);
}

TEST(World_ANetworkThatFailsForLongTakesTheHostAwayUntilItAnswers) {
    FakeGame game;
    REQUIRE(world::Ready(nullptr));
    ReadAfter(0);
    game.EnterWorld();
    CHECK(Pass(2).role == Role::kSingle);
    bool broken = true;
    game.On("BoltNetwork::get_isRunning", [&](Call& c) {
        if (broken) game.Throw("NullReferenceException");
        c.Return(false);
    });
    CHECK(Pass(30).role == Role::kClient);
    broken = false;
    CHECK(Pass(70).role == Role::kSingle);
}

TEST(World_ANewWorldAsksForTheRoleAtOnce) {
    FakeGame game;
    REQUIRE(world::Ready(nullptr));
    CHECK(ReadAfter(0).role == Role::kSingle);
    game.SetStatic("BoltNetwork", "isRunning", true);
    game.SetStatic("BoltNetwork", "isClient", true);
    game.EnterWorld();
    CHECK(ReadAfter(0.02).role == Role::kClient);
}

// A player left a world, and 9 seconds later the menu had a frame of 35 ms and
// the log an exception.
TEST(World_InTheMenuNobodyAsksTheNetwork) {
    FakeGame game;
    REQUIRE(world::Ready(nullptr));
    game.EnterWorld();
    CHECK(Pass(2).role == Role::kSingle);
    game.LeaveWorld();
    game.SetStatic("BoltNetwork", "isRunning", true);
    game.On("BoltNetwork::get_IsSinglePlayer", [&](Call&) { game.Throw("NullReferenceException"); });
    CHECK(Pass(20).role == Role::kSingle);
    CHECK_EQ(game.Calls("BoltNetwork::get_IsSinglePlayer"), 0);
    // The next world is a new question, and no answer is not the old one.
    game.EnterWorld();
    CHECK(ReadAfter(0.02).role == Role::kClient);
}

// ---- Parts that fail

TEST(World_WhatFailsForLongGoesBackToItsDefaults) {
    FakeGame game;
    REQUIRE(world::Ready(nullptr));
    ReadAfter(0);
    game.EnterWorld();
    Obj* w = game.New(kWeather);
    game.StaticField<Obj*>(kWeather, "Instance") = w;
    game.Field<int32_t>(w, "_currentRainType") = 3;
    game.Field<float>(w, "_wetnessCurrent") = 1;
    const std::string seasons = "Sons.Atmosphere.SeasonsManager";
    game.SetStatic(seasons, "Instance", game.New(seasons));
    game.SetStatic<int32_t>(seasons, "ActiveSeason", 3);
    Frame f = Pass(2);
    CHECK(f.rain == Rain::kHeavy && f.season == Season::kWinter);
    bool broken = true;
    game.On(seasons + "::get_ActiveSeason", [&](Call& c) {
        if (broken) game.Throw("NullReferenceException");
        c.Return<int32_t>(3);
    });
    CHECK(Pass(2).rain == Rain::kHeavy);  // one bad moment changes nothing
    f = Pass(20);
    CHECK(f.rain == Rain::kNone && f.wetness == 0 && f.season == Season::kSummer);
    broken = false;
    f = Pass(70);  // it is asked again now and then
    CHECK(f.rain == Rain::kHeavy && f.season == Season::kWinter);
}

TEST(World_ABadMomentNowAndThenIsForgotten) {
    FakeGame game;
    REQUIRE(world::Ready(nullptr));
    ReadAfter(0);
    game.EnterWorld();
    bool night = false;
    int bad = 0;
    game.On("Sons.Environment.TimeOfDayHolder::IsNight", [&](Call& c) {
        if (bad > 0 && bad--) game.Throw("NullReferenceException");
        c.Return(night);
    });
    for (int i = 0; i < 6; ++i) {
        bad = 1;
        Pass(20);
        night = !night;
        CHECK_EQ(Pass(2).night, night);
    }
}

TEST(World_AfterACrashAPartIsReadNoMoreAndSaysNothing) {
    FakeGame game;
    REQUIRE(world::Ready(nullptr));
    ReadAfter(0);
    game.EnterWorld();
    Build(game, {true, true, true});
    CHECK(Pass(1).room == Room::kSealed);
    game.On("Construction.SuperStructure::IsWithinAnyRoom", [](Call&) { *reinterpret_cast<volatile int*>(8) = 1; });
    CHECK(Pass(1).room == Room::kNone);
    const int calls = game.Calls("Construction.SuperStructure::IsWithinAnyRoom");
    Pass(100);
    CHECK_EQ(game.Calls("Construction.SuperStructure::IsWithinAnyRoom"), calls);
}
