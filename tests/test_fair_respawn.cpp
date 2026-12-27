// fair_respawn: which wake-up places are passed over, and that all are given back.
#include "fake_game.h"
#include "runner.h"
#include "test_framework.h"

using namespace sc_test;
using sc::Obj;
using sc::Vec3;

namespace {

const char* kGroup = "Sons.Cutscenes.DeathMarkerGroup";
const char* kMarker = "Sons.Cutscenes.PlayerDeathCutsceneMarker";

struct Island {
    FakeGame game;
    Obj *simulation, *group, *here, *there;
    std::vector<Obj*> actors, dead;
    explicit Island(std::vector<std::string> omit = {}) : game(std::move(omit)) {
        game.EnterWorld();
        game.Only("fair_respawn");
        simulation = game.New("Sons.Ai.Vail.VailWorldSimulation");
        game.StaticField<Obj*>("Sons.Ai.Vail.VailWorldSimulation", "_instance") = simulation;
        group = game.Component(game.NewGameObject("group", {kGroup}), kGroup);
        here = NewMarker({0, 0, 0}, 3);
        there = NewMarker({200, 0, 0}, 3);
        game.Field<Obj*>(group, "_markers") = game.List({here, there});
        Register({nullptr, group});
        game.On("Sons.Ai.Vail.VailTypes::GetActorClass", [](Call& call) {
            const int type = call.Arg<int32_t>(0);
            call.Return<int32_t>(type == 12 ? 1 : type == 18 ? 2 : 3);
        });
        game.On("Sons.Ai.Vail.WorldSimActor::IsLiving", [this](Call& call) {
            call.Return(std::find(dead.begin(), dead.end(), call.self) == dead.end());
        });
        Put({});
    }
    // The game's own set of the groups that are loaded.
    void Register(const std::vector<Obj*>& groups) {
        game.StaticField<Obj*>("Sons.Cutscenes.PlayerDeathCutsceneBase", "_registeredMarkerGroups") = game.HashSet(groups);
    }
    Obj* NewMarker(Vec3 at, int32_t kind) {
        Obj* object = game.NewGameObject("marker", {kMarker});
        sc::unity::SetPosition(sc::unity::TransformOf(object), at);
        Obj* marker = game.Component(object, kMarker);
        game.Field<int32_t>(marker, "_deathCutsceneType") = kind;
        return marker;
    }
    struct Who {
        int32_t type;
        Vec3 at;
    };
    void Put(const std::vector<Who>& list) {
        actors.clear();
        for (const Who& who : list) {
            Obj* actor = game.New("Sons.Ai.Vail.WorldSimActor");
            game.Field<int32_t>(actor, "_typeId") = who.type;
            game.Field<Vec3>(actor, "_position") = who.at;
            actors.push_back(actor);
        }
        game.Field<Obj*>(simulation, "_actors") = game.List(actors);
    }
    void Pass() { game.Ticks(60, 0.1f); }
    bool Taken(Obj* marker) { return game.Field<bool>(marker, "_isOccupied"); }
};

}  // namespace

TEST(FairRespawn_ACrowdedPlaceIsPassedOver) {
    Island w;
    w.Put({{12, {5, 0, 0}}, {18, {0, 0, 9}}});
    w.Pass();
    CHECK(w.Taken(w.here));
    CHECK(!w.Taken(w.there));
    w.Put({{12, {90, 0, 0}}, {18, {95, 0, 9}}});  // they went on
    w.Pass();
    CHECK(!w.Taken(w.here));
}

TEST(FairRespawn_OneEnemyDeerAndTheDeadDoNotCount) {
    Island w;
    w.Put({{12, {5, 0, 0}}, {33, {3, 0, 0}}, {33, {4, 0, 0}}, {12, {6, 0, 0}}});
    w.dead = {w.actors[3]};
    w.Pass();
    CHECK(!w.Taken(w.here));
}

TEST(FairRespawn_ThereIsAlwaysAPlaceLeft) {
    {
        Island w;
        w.Put({{12, {5, 0, 0}}, {12, {6, 0, 0}}, {12, {201, 0, 0}}, {12, {202, 0, 0}}});
        w.Pass();
        w.Pass();
        CHECK(!w.Taken(w.here));
        CHECK(!w.Taken(w.there));
    }
    // The other one is of another kind: it would not be chosen instead.
    {
        Island kinds;
        kinds.game.Field<int32_t>(kinds.there, "_deathCutsceneType") = 4;
        kinds.Put({{12, {5, 0, 0}}, {12, {6, 0, 0}}});
        kinds.Pass();
        CHECK(!kinds.Taken(kinds.here));
    }
}

TEST(FairRespawn_TheGamesOwnMarksStay) {
    Island w;
    w.game.Field<bool>(w.here, "_isOccupied") = true;  // somebody wakes up there
    w.Put({{12, {5, 0, 0}}, {12, {6, 0, 0}}});
    w.Pass();
    w.Put({});
    w.Pass();
    CHECK(w.Taken(w.here));
}

TEST(FairRespawn_NotOnAGuest) {
    Island w;
    w.game.frame.role = sc::Role::kClient;
    w.Put({{12, {5, 0, 0}}, {12, {6, 0, 0}}});
    w.Pass();
    CHECK(!w.Taken(w.here));
}

TEST(FairRespawn_LeavesNothingBehind) {
    Island w;
    const int handles = Fake()->handles();
    w.Put({{12, {5, 0, 0}}, {12, {6, 0, 0}}});
    for (int i = 0; i < 10; ++i) {
        sc::settings::SetMode(*sc::Feature::Find("fair_respawn"), sc::Mode::kOn);
        sc::runner::SettingsChanged();
        w.Pass();
        CHECK(w.Taken(w.here));
        sc::settings::SetMode(*sc::Feature::Find("fair_respawn"), sc::Mode::kOff);
        sc::runner::SettingsChanged();
        w.game.Ticks(1);
        CHECK(!w.Taken(w.here));
    }
    CHECK_EQ(Fake()->handles(), handles);
}

TEST(FairRespawn_ACaveGoesAway) {
    {
        Island w;
        w.Put({{12, {5, 0, 0}}, {12, {6, 0, 0}}});
        w.Pass();
        w.game.Kill(sc::unity::GameObjectOf(w.here));
        w.game.Kill(sc::unity::GameObjectOf(w.there));
        w.Pass();
        CHECK(sc::runner::StatusOf(*sc::Feature::Find("fair_respawn")).state == sc::runner::State::kRunning);
    }

    {
        Island missing({"Sons.Cutscenes.PlayerDeathCutsceneMarker::_isOccupied"});
        missing.Pass();
        CHECK(sc::runner::StatusOf(*sc::Feature::Find("fair_respawn")).state != sc::runner::State::kRunning);
    }
}

TEST(FairRespawn_ACaveThatIsLoadedLaterCounts) {
    Island w;
    w.Pass();
    Obj* cave = w.game.Component(w.game.NewGameObject("cave", {kGroup}), kGroup);
    Obj *entrance = w.NewMarker({500, 0, 0}, 3), *deep = w.NewMarker({700, 0, 0}, 3);
    w.game.Field<Obj*>(cave, "_markers") = w.game.List({entrance, deep});
    w.Register({w.group, cave});
    w.Put({{12, {505, 0, 0}}, {12, {500, 0, 9}}});
    w.game.Ticks(100, 0.1f);
    CHECK(w.Taken(entrance));
    CHECK(!w.Taken(deep));
}

TEST(FairRespawn_NeverSearchesForScriptsDuringPlay) {
    Island w;
    w.Put({{12, {5, 0, 0}}, {18, {0, 0, 9}}});
    w.game.CheckPlaysWithoutSearching();
    CHECK(w.Taken(w.here));
}
