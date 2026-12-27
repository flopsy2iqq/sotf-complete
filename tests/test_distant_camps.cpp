// distant_camps: flames and smoke of a burning fire further away, and the
// game's own switching left alone.
#include "fake_game.h"
#include "runner.h"
#include "test_framework.h"

using namespace sc_test;
using sc::Obj;
using sc::Vec3;

namespace {

const char* kVillage = "Sons.Characters.CannibalVillage";
const char* kFire = "Sons.Ai.Vail.StimuliTypes.CampFireStimuli";
const char* kSwitch = "Sons.Gameplay.ActiveWorldLocationDistanceDisabler";
const char* kObject = "Sons.Characters.VillageObject";

struct Night {
    FakeGame game;
    Obj *village, *fireObject, *fire, *flameSwitch, *flames, *smoke, *lod, *object;
    explicit Night(std::vector<std::string> omit = {}) : game(std::move(omit)) {
        game.EnterWorld();
        game.frame.inOutsideWorld = true;
        game.SetParent(kSwitch, "Sons.Utils.DistanceActivationBase");
        game.Only("distant_camps");
        village = game.Component(game.NewGameObject("village", {kVillage}), kVillage);
        // The simulation knows every zone of the world, not only the villages.
        const std::string zone = "Sons.Ai.Vail.VailZoneBase", simulation = "Sons.Ai.Vail.VailWorldSimulation";
        Obj* lake = game.Component(game.NewGameObject("lake", {zone}), zone);
        Obj* world = game.Component(game.NewGameObject("simulation", {simulation}), simulation);
        game.Field<Obj*>(world, "_vailZoneBases") = game.List({lake, village});
        game.StaticField<Obj*>(simulation, "_instance") = world;
        fireObject = game.NewGameObject("fire", {kFire, kSwitch});
        fire = game.Component(fireObject, kFire);
        flameSwitch = game.Component(fireObject, kSwitch);
        flames = game.NewGameObject("flames");
        smoke = game.NewGameObject("smoke", {"UnityEngine.LODGroup"});
        lod = game.Component(smoke, "UnityEngine.LODGroup");
        game.Set(lod, "size", 8.0f);
        object = game.Component(game.NewGameObject("camp", {kObject}), kObject);
        game.Field<Obj*>(village, "_campFireStimuli") = fire;
        game.Field<Obj*>(village, "_villageObjects") = game.List({object});
        game.Field<Obj*>(object, "_stimuli") = fire;
        game.Field<Obj*>(object, "_smokeRenderGos") = Array({smoke});
        game.Field<Obj*>(flameSwitch, "_targetGameObjects") = game.List({flames});
        game.Field<bool>(fire, "_lit") = true;
        sc::unity::SetActive(flames, false);
        sc::unity::SetActive(smoke, false);
        At(300);
    }
    // T[]: what a List<T> keeps its items in.
    Obj* Array(const std::vector<Obj*>& items) {
        return *reinterpret_cast<Obj**>(reinterpret_cast<uint8_t*>(game.List(items)) + 0x10);
    }
    void At(float metres) { game.frame.cameraPos = {metres, 0, 0}; }
    void Look() { game.Ticks(6, 0.5f); }
    bool Flames() { return sc::unity::IsActive(flames); }
    bool Smoke() { return sc::unity::IsActive(smoke); }
    // The game's own switching, as the player comes and goes.
    void GameFlames(bool on) {
        game.Field<bool>(flameSwitch, "_isActive") = on;
        sc::unity::SetActive(flames, on);
    }
    void GameSmoke(bool on) {
        game.Field<bool>(village, "_lastSmokeVisible") = on;
        sc::unity::SetActive(smoke, on);
    }
};

}  // namespace

TEST(DistantCamps_ABurningFireIsSeenFromAHill) {
    Night w;
    w.GameSmoke(true);  // 300 m: the game still shows the smoke, but no flames
    w.Look();
    CHECK(w.Flames());
    CHECK_EQ(w.game.Get<float>(w.lod, "size"), 8.0f);
    w.At(1000);
    w.GameSmoke(false);
    w.Look();
    CHECK(!w.Flames());
    CHECK(w.Smoke());
    CHECK_EQ(w.game.Get<float>(w.lod, "size"), 32.0f);
    w.At(2000);
    w.Look();
    CHECK(!w.Smoke());
    CHECK_EQ(w.game.Get<float>(w.lod, "size"), 8.0f);
}

TEST(DistantCamps_NoFireNoLight) {
    Night w;
    w.game.Field<bool>(w.fire, "_lit") = false;
    w.Look();
    CHECK(!w.Flames());
    CHECK(!w.Smoke());
    w.game.Field<bool>(w.fire, "_lit") = true;
    w.Look();
    CHECK(w.Flames());
    w.game.Field<bool>(w.fire, "_lit") = false;  // burnt down
    w.Look();
    CHECK(!w.Flames());
}

TEST(DistantCamps_TheGameSwitchesAsBefore) {
    Night w;
    w.Look();
    CHECK(w.Flames());
    w.At(20);
    w.GameFlames(true);
    w.GameSmoke(true);
    w.Look();
    CHECK(w.Flames());
    CHECK(w.Smoke());
    w.At(60);  // the game puts the flames out behind the player's back
    w.GameFlames(false);
    w.Look();
    CHECK(w.Flames());
}

TEST(DistantCamps_ComingAndGoingBetweenTwoLooks) {
    Night w;
    w.Look();
    // On and off again before the next tick: the game's answer looks unchanged.
    w.GameFlames(true);
    w.GameFlames(false);
    w.Look();
    CHECK(w.Flames());
}

TEST(DistantCamps_GuestsSeeThemToo) {
    Night w;
    w.game.frame.role = sc::Role::kClient;
    w.Look();
    CHECK(w.Flames());
    w.game.frame.inOutsideWorld = false;  // down into a cave
    w.Look();
    CHECK(!w.Flames());
}

TEST(DistantCamps_LeavesNothingBehind) {
    Night w;
    const int handles = Fake()->handles();
    for (int i = 0; i < 10; ++i) {
        sc::settings::SetMode(*sc::Feature::Find("distant_camps"), sc::Mode::kOn);
        sc::runner::SettingsChanged();
        w.Look();
        CHECK(w.Flames());
        CHECK(w.Smoke());
        sc::settings::SetMode(*sc::Feature::Find("distant_camps"), sc::Mode::kOff);
        sc::runner::SettingsChanged();
        w.game.Ticks(1);
        CHECK(!w.Flames());
        CHECK(!w.Smoke());
        CHECK_EQ(w.game.Get<float>(w.lod, "size"), 8.0f);
    }
    CHECK_EQ(Fake()->handles(), handles);
    // What the game shows itself stays on.
    sc::settings::SetMode(*sc::Feature::Find("distant_camps"), sc::Mode::kOn);
    sc::runner::SettingsChanged();
    w.Look();
    w.GameFlames(true);
    sc::settings::SetMode(*sc::Feature::Find("distant_camps"), sc::Mode::kOff);
    sc::runner::SettingsChanged();
    w.game.Ticks(1);
    CHECK(w.Flames());
}

TEST(DistantCamps_DeadObjectsAndMissingNames) {
    {
        Night w;
        w.Look();
        w.game.Kill(w.smoke);
        w.game.Kill(w.flames);
        w.Look();
        w.game.Kill(w.fireObject);
        w.Look();
        CHECK(sc::runner::StatusOf(*sc::Feature::Find("distant_camps")).state == sc::runner::State::kRunning);
    }
    {
        Night old({"UnityEngine.LODGroup::set_size"});
        old.Look();
        CHECK(!old.Flames());
        CHECK(sc::runner::StatusOf(*sc::Feature::Find("distant_camps")).state != sc::runner::State::kRunning);
    }
}

TEST(DistantCamps_NeverSearchesForScriptsDuringPlay) {
    Night w;
    w.game.CheckPlaysWithoutSearching();
    CHECK(w.Flames());
}
