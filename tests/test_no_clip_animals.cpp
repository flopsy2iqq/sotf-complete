// no_clip_animals: a wall of a building stops a step, and only that.
#include "fake_game.h"
#include "runner.h"
#include "test_framework.h"

using namespace sc_test;
using sc::Obj;
using sc::Vec3;

namespace {

const char* kActor = "Sons.Ai.Vail.VailActor";
const char* kElement = "Construction.StructureElement";

// A base from -10 to 10 with a wall of logs at x = 2, seen from the left.
struct Base {
    FakeGame game;
    Obj *manager, *structures, *structure, *actor, *move, *wall;
    Vec3 normal{-1, 0, 0};
    bool inRoom = false;
    int rays = 0;
    explicit Base(int32_t type = 33, std::vector<std::string> omit = {}) : game(std::move(omit)) {
        game.EnterWorld();
        game.Only("no_clip_animals");
        manager = game.New("Sons.Ai.Vail.VailActorManager");
        game.StaticField<Obj*>("Sons.Ai.Vail.VailActorManager", "_instance") = manager;
        structures = game.New("Construction.SuperStructureManager");
        game.StaticField<Obj*>("Construction.SuperStructureManager", "_instance") = structures;
        structure = game.New("Construction.SuperStructure");
        game.Field<sc::Bounds>(structure, "<AABBBounds>k__BackingField") = {{0, 0, 0}, {10, 5, 10}};
        game.Field<Obj*>(structures, "_allSuperStructures") = game.List({structure});
        actor = game.Component(game.NewGameObject("animal", {kActor}), kActor);
        move = game.New("Sons.Ai.Vail.VailActor.MoveState");
        game.Field<int32_t>(actor, "_id") = type;
        game.Field<Obj*>(actor, "_moveState") = move;
        game.Field<bool>(actor, "_useNavMesh") = true;
        game.Field<int32_t>(move, "_moveMode") = 1;
        game.Field<Obj*>(manager, "_activeActors") = game.List({actor});
        game.On("Sons.Ai.Vail.VailTypes::GetActorClass",
                [](Call& call) { call.Return<int32_t>(call.Arg<int32_t>(0) == 12 ? 1 : 3); });
        game.On("Construction.SuperStructure::IsWithinAnyRoom", [this](Call& call) { call.Return(inRoom); });
        wall = game.NewGameObject("log", {kElement});
        game.ray = [this](Vec3 origin, Vec3 direction, float distance, sc::RaycastHit* hit) {
            ++rays;
            const float away = (2 - origin.x) / direction.x;
            if (direction.x == 0 || origin.x >= 2 || away < 0 || away > distance) return false;
            hit->normal = normal;
            hit->distance = away;
            hit->collider = sc::unity::InstanceId(wall);
            return true;
        };
    }
    Vec3& At() { return game.Field<Vec3>(move, "_position"); }
    bool Blocked() { return game.Field<bool>(move, "_sideCollision"); }
    // The game adds the step in LateUpdate, the mod looks at it on the next frame.
    void Run(Vec3 step, int frames) {
        for (int i = 0; i < frames; ++i) {
            At() = At() + step;
            game.Ticks(1);
        }
    }
};

}  // namespace

TEST(NoClipAnimals_AWallStopsADeer) {
    Base w;
    w.Run({0.1f, 0, 0}, 60);
    CHECK(w.At().x > 1.0f);
    CHECK(w.At().x < 1.3f);  // its nose is at the wall
    CHECK(w.Blocked());
    // It turns round: the flag goes, as it would for one with a controller.
    w.Run({-0.1f, 0, 0}, 60);
    CHECK(w.At().x < -2);
    CHECK(!w.Blocked());
}

TEST(NoClipAnimals_AlongTheWall) {
    Base w;
    w.Run({0.1f, 0, 0.1f}, 60);
    CHECK(w.At().x < 1.5f);  // the nose points along the wall now
    CHECK(w.At().z > 5);
}

TEST(NoClipAnimals_FloorsAndOtherThingsLetItPass) {
    {
        Base ramp;
        ramp.normal = {-0.5f, 0.86f, 0};
        ramp.Run({0.1f, 0, 0}, 60);
        CHECK(ramp.At().x > 5);
    }
    {
        Base tree;
        tree.wall = tree.game.NewGameObject("tree");
        tree.Run({0.1f, 0, 0}, 60);
        CHECK(tree.At().x > 5);
        CHECK(!tree.Blocked());
    }
}

TEST(NoClipAnimals_WhoIsNotStopped) {
    {
        Base cannibal(12);  // has a controller; not our business
        cannibal.Run({0.1f, 0, 0}, 60);
        CHECK(cannibal.At().x > 5);
        CHECK_EQ(cannibal.rays, 0);
    }
    {
        Base inside;  // appeared in a closed room: it has to get out again
        inside.inRoom = true;
        inside.Run({0.1f, 0, 0}, 60);
        CHECK(inside.At().x > 5);
    }
    {
        Base flies;
        flies.game.Field<int32_t>(flies.move, "_moveMode") = 3;
        flies.Run({0.1f, 0, 0}, 60);
        CHECK_EQ(flies.rays, 0);
    }
    {
        Base guest;
        guest.game.frame.role = sc::Role::kClient;
        guest.Run({0.1f, 0, 0}, 60);
        CHECK_EQ(guest.rays, 0);
        CHECK(guest.At().x > 5);
    }
    {
        Base away;  // no building there: not one ray
        away.At() = {500, 0, 0};
        away.Run({0.1f, 0, 0}, 60);
        CHECK_EQ(away.rays, 0);
    }
}

TEST(NoClipAnimals_TheGameMayPutItAnywhere) {
    Base w;
    w.Run({0.1f, 0, 0}, 5);
    w.At() = {6, 0, 0};
    w.game.Ticks(1);
    CHECK_EQ(w.At().x, 6.0f);
}

TEST(NoClipAnimals_LeavesNothingBehind) {
    Base w;
    const int handles = Fake()->handles();
    for (int i = 0; i < 10; ++i) {
        sc::settings::SetMode(*sc::Feature::Find("no_clip_animals"), sc::Mode::kOn);
        sc::runner::SettingsChanged();
        w.At() = {0, 0, 0};
        w.Run({0.1f, 0, 0}, 40);
        CHECK(w.Blocked());
        sc::settings::SetMode(*sc::Feature::Find("no_clip_animals"), sc::Mode::kOff);
        sc::runner::SettingsChanged();
        w.game.Ticks(1);
        CHECK(!w.Blocked());
    }
    CHECK_EQ(Fake()->handles(), handles);
}

TEST(NoClipAnimals_DeadObjectsAndMissingNames) {
    {
        Base w;
        w.Run({0.1f, 0, 0}, 40);
        w.game.Kill(sc::unity::GameObjectOf(w.actor));
        w.game.Field<Obj*>(w.manager, "_activeActors") = w.game.List({});
        w.game.Ticks(3);
        w.game.Kill(w.manager);
        w.game.Ticks(3);
        CHECK(sc::runner::StatusOf(*sc::Feature::Find("no_clip_animals")).state == sc::runner::State::kRunning);
    }
    {
        Base old(33, {"Sons.Ai.Vail.VailActor.MoveState::_sideCollision"});
        old.Run({0.1f, 0, 0}, 60);
        CHECK(old.At().x > 5);
        CHECK(sc::runner::StatusOf(*sc::Feature::Find("no_clip_animals")).state != sc::runner::State::kRunning);
    }
}
