// distant_camps: flames and smoke of a burning fire further away, and the
// game's own switching left alone.
#include "life_world.h"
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

struct Night : LifeWorld {
    Obj *village, *fireObject, *fire, *flameSwitch, *flames, *tongues, *smoke, *lod, *object;
    explicit Night(std::vector<std::string> omit = {}) : LifeWorld("distant_camps", omit) {
        game.frame.inOutsideWorld = true;
        game.SetParent(kSwitch, "Sons.Utils.DistanceActivationBase");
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
        game.SetParent("UnityEngine.ParticleSystemRenderer", "UnityEngine.Renderer");
        tongues = game.NewGameObject("tongues", {"UnityEngine.ParticleSystemRenderer"});
        sc::unity::SetParent(sc::unity::TransformOf(tongues), sc::unity::TransformOf(flames));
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

// The camera of the game leaves out what is on the layer "Default" and 150 m away.
TEST(DistantCamps_TheCameraDoesNotLeaveTheFlamesOut) {
    Night w;
    CHECK_EQ(sc::unity::Layer(w.tongues), 0);
    w.Look();
    CHECK_EQ(sc::unity::Layer(w.tongues), 13);
    w.At(40);
    w.GameFlames(true);
    w.Look();
    CHECK(w.Flames());
    CHECK_EQ(sc::unity::Layer(w.tongues), 0);
    w.At(300);
    w.GameFlames(false);
    w.Look();
    CHECK_EQ(sc::unity::Layer(w.tongues), 13);
    w.At(2000);
    w.Look();
    CHECK(!w.Flames());
    CHECK_EQ(sc::unity::Layer(w.tongues), 0);
    // What the game has put on a layer of its own stays there.
    sc::unity::SetLayer(w.tongues, 21);
    w.At(300);
    w.Look();
    CHECK_EQ(sc::unity::Layer(w.tongues), 21);
}

// Three hundred metres away a flame is smaller than a pixel.
TEST(DistantCamps_ByNightAGlowStandsOverTheFire) {
    Night w;
    w.game.frame.night = true;
    w.Look();
    REQUIRE(!w.emitted.empty());
    float widest = 0, opaque = 0;
    for (const Emitted& e : w.emitted) {
        CHECK_EQ(sc::unity::Layer(e.system), 13);
        CHECK(sc::Distance(e.position, {0, 1, 0}) < 1);
        widest = std::max(widest, e.size);
        opaque = std::max(opaque, e.alpha / 255.0f);
    }
    CHECK(widest > 6 && widest < 16);
    CHECK(opaque > 0.6f);
    const auto seen = [&](float metres) {
        w.At(metres);
        w.Look();
        w.emitted.clear();
        w.Look();
        return !w.emitted.empty();
    };
    CHECK(seen(900));
    CHECK(!seen(1100));
    CHECK(!seen(40));  // here the flames are enough
    w.game.Field<bool>(w.fire, "_lit") = false;
    CHECK(!seen(300));
    w.game.Field<bool>(w.fire, "_lit") = true;
    w.game.frame.night = false;
    CHECK(!seen(300));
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
