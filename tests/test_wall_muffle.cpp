// wall_muffle: a wall counts and a tree does not, a voice is dull from its first
// moment, few rays and calls, and nothing stays on an instance.
#include "../src/features/sound_space.h"

#include <chrono>

#include "sound_bench.h"
#include "sound_house.h"

using namespace sc;
using namespace sc_test;

namespace {

constexpr const char* kFire = "event:/fire/fire_built";

// Lets the feature sort the events of the banks.
void Warm(SoundWorld& w) {
    w.game.Only("wall_muffle");
    w.game.Ticks(140, 0.016f);
}

}  // namespace

TEST(WallMuffle_AWallMakesAFireDull) {
    SoundWorld w;
    if (!w.Open()) return;
    House house(w.game);
    house.roof = house.walls = false;
    Warm(w);
    w.Preload(kFire);
    fmod::OwnEvent fire;
    REQUIRE(fire.Start(fmod::Find(kFire), {0, -1.6f, 7}));
    fire.Get().Set("size", 1);
    w.Settle();
    w.Run(4);
    const Levels open = w.Listen(5);
    open.Print("a fire 7 m away");
    house.walls = house.roof = true;  // a wall with a closed door between
    w.Run(4);
    const Levels behind = w.Listen(5);
    behind.Print("the same behind a wall");
    CHECK(behind.High() < open.High() - 20);
    CHECK(behind.all < open.all - 3);
    CHECK(behind.Low() > open.Low() - 9);
    house.walls = house.roof = false;
    w.Run(4);
    const Levels again = w.Listen(5);
    again.Print("in the open again");
    CHECK(std::fabs(again.High() - open.High()) < 3);
    house.walls = house.roof = true;
    w.Run(4);
    for (int i = 0; i < 10; ++i) {
        settings::SetMode(*Feature::Find("wall_muffle"), Mode::kOff);
        runner::SettingsChanged();
        w.Run(0.1f);
        if (i < 9) Warm(w);
    }
    const Levels off = w.Listen(5);
    off.Print("switched off, behind the wall");
    CHECK(std::fabs(off.High() - open.High()) < 3);
}

TEST(WallMuffle_ATreeIsNoWall) {
    SoundWorld w;
    if (!w.Open()) return;
    Warm(w);
    w.Preload(kFire);
    // A trunk of 0.4 m half way: it stops the straight ray only.
    w.game.ray = [](Vec3 origin, Vec3 direction, float distance, RaycastHit*) {
        if (direction.z < 0.1f) return false;
        const float t = (4 - origin.z) / direction.z;
        const Vec3 p = origin + direction * t;
        return t < distance && std::fabs(p.x) < 0.2f;
    };
    fmod::OwnEvent fire;
    REQUIRE(fire.Start(fmod::Find(kFire), {0, -0.9f, 8}));
    w.Settle();
    w.Run(4);
    const Levels tree = w.Listen(4);
    w.game.ray = nullptr;
    w.Run(2);
    const Levels open = w.Listen(4);
    std::printf("  above 4 kHz: behind a tree %.1f dB, open %.1f dB\n", tree.High(), open.High());
    CHECK(std::fabs(tree.High() - open.High()) < 3);
}

TEST(WallMuffle_ManySourcesStayCheap) {
    SoundWorld w;
    if (!w.Open()) return;
    House house(w.game);
    Warm(w);
    std::vector<fmod::OwnEvent> fires(40);
    for (size_t i = 0; i < fires.size(); ++i)
        REQUIRE(fires[i].Start(fmod::Find(i % 2 ? kFire : "event:/fire/fire_standing"),
                               {static_cast<float>(i), -1.6f, 7}));
    w.Settle();
    w.Run(3);
    const int before = house.rays;
    const auto start = std::chrono::steady_clock::now();
    w.game.Ticks(500, 0.016f);
    const auto took = std::chrono::steady_clock::now() - start;
    const float rays = static_cast<float>(house.rays - before) / 500;
    std::printf("  40 fires: %.1f rays and %.0f us per tick, the fake game included\n", rays,
                std::chrono::duration<double, std::micro>(took).count() / 500);
    CHECK(rays <= 4.5f);
    for (auto& f : fires) f.Stop(false);
    w.Run(0.5f);
    w.game.LeaveWorld();
    w.Run(0.2f);
    CHECK(runner::StatusOf(*Feature::Find("wall_muffle")).state == runner::State::kWaiting);
}

// The banks carry a fire 85 m. One at 900 m took rays and one of the few places.
TEST(WallMuffle_WhatNobodyCanHearIsLeftAlone) {
    SoundWorld w;
    if (!w.Open()) return;
    House house(w.game);
    Warm(w);
    const fmod::Event event = fmod::Find(kFire);
    const float reach = event.MaxDistance();
    std::printf("  a fire reaches %.0f m\n", reach);
    REQUIRE(reach > 20 && reach < 500);
    fmod::OwnEvent fire;
    REQUIRE(fire.Start(event, {0, -1.6f, 2 * reach + 10}));
    w.Settle();
    const auto rays = [&](float seconds) {
        const int before = house.rays;
        w.Run(seconds);
        return house.rays - before;
    };
    rays(3);
    CHECK_EQ(rays(2), 0);
    fire.Get().SetPosition({0, -1.6f, reach + 5});  // the player comes nearer; it is not quite silent there
    CHECK(rays(2) > 0);
    fire.Get().SetPosition({0, -1.6f, 2 * reach + 10});
    rays(1);
    CHECK_EQ(rays(2), 0);
    // The game can give one source a distance of its own.
    using SetProperty = int(__stdcall*)(void*, int, float);
    const auto set = reinterpret_cast<SetProperty>(reinterpret_cast<void*>(
        GetProcAddress(GetModuleHandleW(L"fmodstudio.dll"), "FMOD_Studio_EventInstance_SetProperty")));
    REQUIRE(set);
    REQUIRE(set(fire.Get().handle, 4, reach + 20) == 0);
    CHECK(rays(2) > 0);
}
