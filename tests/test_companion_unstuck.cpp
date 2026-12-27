// companion_unstuck: when the game's own rescue is called, and when not.
#include "fake_game.h"
#include "runner.h"
#include "test_framework.h"

using namespace sc_test;
using sc::Obj;
using sc::Vec3;

namespace {

const char* kActor = "Sons.Ai.Vail.VailActor";
const char* kRescue = "Sons.Ai.Vail.VailActor::CheckSnapToNavMesh";

struct Camp {
    FakeGame game;
    Obj *manager, *actor, *move;
    bool walkable = true, living = true, seen = false;
    Vec3 ground{43, 0, 0};
    explicit Camp(int32_t type = 10, std::vector<std::string> omit = {}) : game(std::move(omit)) {
        game.EnterWorld();
        game.Only("companion_unstuck");
        manager = game.New("Sons.Ai.Vail.VailActorManager");
        game.StaticField<Obj*>("Sons.Ai.Vail.VailActorManager", "_instance") = manager;
        actor = game.Component(game.NewGameObject("companion", {kActor}), kActor);
        move = game.New("Sons.Ai.Vail.VailActor.MoveState");
        game.Field<int32_t>(actor, "_id") = type;
        game.Field<Obj*>(actor, "_moveState") = move;
        game.Field<Obj*>(actor, "_worldSimActor") = game.New("Sons.Ai.Vail.WorldSimActor");
        game.Field<bool>(actor, "_useNavMesh") = true;
        game.Field<int32_t>(move, "_moveMode") = 1;
        game.Field<Vec3>(move, "_position") = {40, 0, 0};
        game.Field<Obj*>(manager, "_activeActors") = game.List({actor});
        game.On("Sons.Ai.AiUtilities::IsNearNavMesh", [this](Call& call) { call.Return(walkable); });
        game.On("Sons.Ai.Vail.WorldSimActor::IsLiving", [this](Call& call) { call.Return(living); });
        game.On("Sons.Ai.AiUtilities::GetClosestNavMeshPoint", [this](Call& call) {
            *call.Arg<bool*>(3) = true;
            call.Return(ground);
        });
        game.On("Endnight.Utilities.PlayerLocation::IsInPlayerView", [this](Call& call) { call.Return(seen); });
        game.frame.gameDt = 0.5f;
    }
    void Wait(float seconds) { game.Ticks(static_cast<int>(seconds * 2), 0.5f); }
    int Rescues() { return game.Calls(kRescue); }
};

}  // namespace

TEST(CompanionUnstuck_OffTheWalkableGround) {
    Camp w;
    w.walkable = false;
    w.Wait(10);
    CHECK_EQ(w.Rescues(), 0);
    w.Wait(60);
    CHECK(w.Rescues() >= 3);  // somebody was looking: it goes on trying
    CHECK(w.Rescues() <= 13);
    // The rescue worked: nothing more to do.
    w.walkable = true;
    w.game.Field<Vec3>(w.move, "_position") = {44, 0, 0};
    w.game.ForgetCalls();
    w.Wait(60);
    CHECK_EQ(w.Rescues(), 0);
}

TEST(CompanionUnstuck_WalkingInPlace) {
    {
        Camp w(9);
        w.game.Field<bool>(w.actor, "_hasPath") = true;
        w.game.Field<float>(w.actor, "_currentAnimatorSpeed") = 1;
        w.Wait(30);
        CHECK(w.Rescues() >= 1);
    }
    // One that gets on is left alone.
    {
        Camp walks(9);
        walks.game.Field<bool>(walks.actor, "_hasPath") = true;
        walks.game.Field<float>(walks.actor, "_currentAnimatorSpeed") = 1;
        for (int i = 0; i < 60; ++i) {
            walks.game.Field<Vec3>(walks.move, "_position").x += 0.7f;
            walks.game.Ticks(1, 0.5f);
        }
        CHECK_EQ(walks.Rescues(), 0);
    }
}

TEST(CompanionUnstuck_NeverInViewAndNeverFar) {
    {
        Camp watched;
        watched.walkable = false;
        watched.seen = true;  // somebody would see them appear
        watched.Wait(60);
        CHECK_EQ(watched.Rescues(), 0);
        watched.seen = false;
        watched.Wait(10);
        CHECK(watched.Rescues() >= 1);
    }
    {
        Camp distant;
        distant.walkable = false;
        distant.ground = {140, 0, 0};
        distant.Wait(60);
        CHECK_EQ(distant.Rescues(), 0);
    }
}

TEST(CompanionUnstuck_RestingRidingOrHurtIsNotStuck) {
    {
        Camp rests;
        rests.Wait(60);
        CHECK_EQ(rests.Rescues(), 0);
    }
    for (const char* field : {"_isOnRaft", "_robbyInjured", "_noRootMotion", "_snapToTargetActive"}) {
        Camp w;
        w.walkable = false;
        w.game.Field<bool>(w.actor, field) = true;
        w.Wait(60);
        CHECK_EQ(w.Rescues(), 0);
    }
    {
        Camp cart;
        cart.walkable = false;
        cart.game.Field<Obj*>(cart.actor, "_golfCartStimuli") = cart.game.New("Sons.Ai.Vail.StimuliTypes.GolfCartStimuli");
        cart.Wait(60);
        CHECK_EQ(cart.Rescues(), 0);
    }
    {
        Camp dead;
        dead.walkable = false;
        dead.living = false;
        dead.Wait(60);
        CHECK_EQ(dead.Rescues(), 0);
    }
}

TEST(CompanionUnstuck_OthersGuestsAndMissingOnes) {
    {
        Camp cannibal(12);
        cannibal.walkable = false;
        cannibal.Wait(60);
        CHECK_EQ(cannibal.Rescues(), 0);
    }
    {
        Camp guest;
        guest.walkable = false;
        guest.game.frame.role = sc::Role::kClient;
        guest.Wait(60);
        CHECK_EQ(guest.Rescues(), 0);
    }
    {
        Camp gone;
        gone.walkable = false;
        gone.Wait(10);
        gone.game.Kill(sc::unity::GameObjectOf(gone.actor));
        gone.Wait(60);
        CHECK_EQ(gone.Rescues(), 0);
        CHECK(sc::runner::StatusOf(*sc::Feature::Find("companion_unstuck")).state == sc::runner::State::kRunning);
    }
    {
        Camp old(10, {"Sons.Ai.AiUtilities::IsNearNavMesh"});
        old.Wait(60);
        CHECK_EQ(old.Rescues(), 0);
        CHECK(sc::runner::StatusOf(*sc::Feature::Find("companion_unstuck")).state != sc::runner::State::kRunning);
    }
}
