// warm_home: a fire in the closed room of the player, and nothing else.
#include "fake_game.h"
#include "runner.h"
#include "test_framework.h"

using namespace sc_test;
using sc::Obj;
using sc::Vec3;

namespace {

const char* kStructure = "Construction.SuperStructure";
const char* kVolume = "Sons.Atmosphere.TemperatureModifierVolume";

struct Cabin {
    FakeGame game;
    Obj *stats, *manager, *structure, *room, *next, *volume, *fire;
    explicit Cabin(std::vector<std::string> omit = {}) : game(std::move(omit)) {
        game.EnterWorld();
        game.Only("warm_home");
        stats = NewBody();
        manager = game.New("Construction.SuperStructureManager");
        structure = game.New(kStructure);
        room = game.New("Construction.SuperStructure.Room");
        next = game.New("Construction.SuperStructure.Room");
        game.StaticField<Obj*>("Construction.SuperStructureManager", "_instance") = manager;
        game.Field<Obj*>(manager, "_allSuperStructures") = game.List({structure});
        game.Field<sc::Bounds>(structure, "<AABBBounds>k__BackingField") = {{0, 0, 0}, {10, 5, 5}};
        game.Field<Obj*>(room, "Connexions") = game.List({});
        // The room is x 0..5, the next one x 5..10.
        game.On("Construction.SuperStructure::IsWithinAnyRoom", [this](Call& call) {
            const Vec3 at = call.Arg<Vec3>(0);
            *call.Arg<Obj**>(1) = at.x < 5 ? room : next;
            call.Return(at.x >= -5 && at.x <= 10);
        });
        game.On("PlayerStats::OnStayedTemperatureVolume", [this](Call& call) {
            game.Field<float>(call.self, "_temperatureModifierVolumeTemperature") = call.Arg<float>(0);
            game.Field<bool>(call.self, "_insideTemperatureModifierVolume") = true;
        });
        game.On("PlayerStats::OnExitedTemperatureVolume",
                [this](Call& call) { game.Field<bool>(call.self, "_insideTemperatureModifierVolume") = false; });
        fire = game.NewGameObject("fire", {kVolume});
        volume = game.Component(fire, kVolume);
        game.Field<float>(volume, "_temperature") = 60;
        game.Set(volume, "enabled", true);
        game.frame.room = sc::Room::kSealed;
    }
    Obj* NewBody() {
        Obj* body = game.New("PlayerStats");
        game.SetStatic("TheForest.Utils.LocalPlayer", "Stats", body);
        return body;
    }
    float Air() { return Inside() ? game.Field<float>(stats, "_temperatureModifierVolumeTemperature") : 0; }
    bool Inside() { return game.Field<bool>(stats, "_insideTemperatureModifierVolume"); }
    void MoveFire(Vec3 to) { sc::unity::SetPosition(sc::unity::TransformOf(fire), to); }
};

}  // namespace

TEST(WarmHome_ASealedRoomWithAFireIsWarm) {
    Cabin w;
    w.game.Ticks(10, 0.25f);
    CHECK_EQ(w.Air(), 20.0f);
    w.game.frame.room = sc::Room::kWalls;  // the door was opened
    w.game.Ticks(4, 0.25f);
    CHECK_EQ(w.Air(), 12.0f);
    w.game.frame.room = sc::Room::kNone;  // out into the snow
    w.game.Ticks(4, 0.25f);
    CHECK(!w.Inside());
}

TEST(WarmHome_OnlyABurningFireOfThisRoom) {
    Cabin w;
    w.MoveFire({7, 0, 0});  // the next room, no opening in between
    w.game.Ticks(10, 0.25f);
    CHECK(!w.Inside());
    w.game.Field<Obj*>(w.room, "Connexions") = w.game.List({w.next});
    w.game.Ticks(4, 0.25f);
    CHECK(w.Inside());
    w.game.Set(w.volume, "enabled", false);  // burnt down
    w.game.Ticks(4, 0.25f);
    CHECK(!w.Inside());
}

TEST(WarmHome_TheFireItselfAndSummerWin) {
    {
        Cabin w;
        w.game.Ticks(10, 0.25f);
        CHECK_EQ(w.Air(), 20.0f);
        w.game.Field<float>(w.stats, "_temperatureModifierVolumeTemperature") = 60;  // next to the flames
        w.game.Ticks(4, 0.25f);
        CHECK_EQ(w.Air(), 60.0f);
        sc::settings::SetMode(*sc::Feature::Find("warm_home"), sc::Mode::kOff);
        sc::runner::SettingsChanged();
        w.game.Ticks(1);
        CHECK_EQ(w.Air(), 60.0f);  // not ours to end
    }

    {
        Cabin hot;
        hot.game.Field<float>(hot.stats, "_ambientAirTemperature") = 28;
        hot.game.Ticks(10, 0.25f);
        CHECK(!hot.Inside());
    }
}

TEST(WarmHome_LeavesNothingBehind) {
    Cabin w;
    const int handles = Fake()->handles();
    for (int i = 0; i < 10; ++i) {
        sc::settings::SetMode(*sc::Feature::Find("warm_home"), sc::Mode::kOn);
        sc::runner::SettingsChanged();
        w.game.Ticks(8, 0.25f);
        CHECK(w.Inside());
        sc::settings::SetMode(*sc::Feature::Find("warm_home"), sc::Mode::kOff);
        sc::runner::SettingsChanged();
        w.game.Ticks(1);
        CHECK(!w.Inside());
    }
    CHECK_EQ(Fake()->handles(), handles);
}

TEST(WarmHome_ANewBodyAndADeadFire) {
    Cabin w;
    w.game.Ticks(10, 0.25f);
    w.game.Kill(w.stats);
    w.stats = w.NewBody();
    w.game.Ticks(4, 0.25f);
    CHECK(w.Inside());
    w.game.Kill(w.fire);
    w.game.Ticks(4, 0.25f);
    CHECK(!w.Inside());
    CHECK(sc::runner::StatusOf(*sc::Feature::Find("warm_home")).state == sc::runner::State::kRunning);
}

TEST(WarmHome_StaysOffWithoutItsNames) {
    Cabin w({"PlayerStats::OnStayedTemperatureVolume"});
    w.game.Ticks(10, 0.25f);
    CHECK(sc::runner::StatusOf(*sc::Feature::Find("warm_home")).state != sc::runner::State::kRunning);
    CHECK(!w.Inside());
}
