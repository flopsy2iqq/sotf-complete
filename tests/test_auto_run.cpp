// auto_run: on without a key held, and off as soon as the player wants something else.
#include <limits>

#include "handy_hands.h"

namespace sc {
// As auto_run.cpp declares it.
struct GameAction {
    Obj* name;
    int32_t id, hash;
};
}  // namespace sc

using namespace sc_test;
using sc::Vec2;
using sc::Vec3;

namespace {

constexpr const char* kPlayer = "TheForest.Utils.LocalPlayer";

SC_BINDINGS("test: auto_run");
SC_CLASS(LocalPlayer, "TheForest.Utils", "LocalPlayer");
SC_FIELD(Limbs, LocalPlayer, "static PlayerAnimatorControl <AnimControl>k__BackingField", Obj*);
SC_CLASS(Body, "", "FirstPersonCharacter");
SC_FIELD(RunInput, Body, "System.Boolean _runInputActive", bool);
SC_CLASS(LimbsClass, "", "PlayerAnimatorControl");
SC_METHOD(IsSwimming, LimbsClass, "System.Boolean get_IsSwimming()", bool(Obj*));
SC_METHOD(Down, LimbsClass, "System.Boolean IsMidKnockdown()", bool(Obj*));

struct Runner : HandyPlayer {
    Obj *body = nullptr, *limbs = nullptr;
    bool knocked = false;
    // The ground is flat up to `edge`, and `drop` lower behind it; -1 is a wall
    // there, with nothing behind it.
    float edge = std::numeric_limits<float>::infinity(), drop = 0;
    float forward = 0, sideways = 0;  // the player's own keys
    float breath = 1, most = 1;
    bool wall = false;
    Vec2 moved{0, 0};
    int moves = 0;
    bool runs = false;

    explicit Runner(std::vector<std::string> omit = {}) : HandyPlayer(std::move(omit)) {
        game.StaticField<sc::GameAction>("Sons.Input.InputSystem.Actions", "Vertical") = {nullptr, 1, 0};
        game.StaticField<sc::GameAction>("Sons.Input.InputSystem.Actions", "Horizontal") = {nullptr, 2, 0};
        game.On("Sons.Input.InputSystem::GetAxis",
                [this](Call& c) { c.Return(c.Arg<sc::GameAction>(0).id == 1 ? forward : sideways); });
        body = game.New("FirstPersonCharacter");
        game.StaticField<Obj*>(kPlayer, "<FpCharacter>k__BackingField") = body;
        game.StaticField<Obj*>(kPlayer, "<Vitals>k__BackingField") = game.New("Vitals");
        game.On("Vitals::GetStaminaToMaxVitalityFactor", [this](Call& c) { c.Return(breath); });
        game.On("Vitals::GetVitalityFactor", [this](Call& c) { c.Return(most); });
        game.On("FirstPersonCharacter::SetOverrideMovement", [this](Call& c) {
            moved = c.Arg<Vec2>(0);
            ++moves;
            if (!wall) game.frame.playerPos.z += 0.05f;
        });
        // The game's own reading of the keys, with sprinting set to a toggle: what
        // SetRunning switches on, only a press of the sprint key switches off.
        game.On("FirstPersonCharacter::SetRunning", [this](Call& c) {
            runs = c.Arg<bool>(0);
            if (runs) RunInput() = true;
        });
        limbs = game.New("PlayerAnimatorControl");
        game.StaticField<Obj*>(kPlayer, "<AnimControl>k__BackingField") = limbs;
        game.On("PlayerAnimatorControl::IsMidKnockdown", [this](Call& c) { c.Return(knocked); });
        game.ray = [this](Vec3 from, Vec3 way, float length, sc::RaycastHit*) {
            const Vec3 to = from + way * length;
            if (way.y > -0.5f) return drop < 0 && to.z >= edge;
            return from.z < edge ? to.y <= 0 : drop >= 0 && to.y <= -drop;
        };
        feature = &game.Only("auto_run");
        game.Ticks(3);
    }
    bool& RunInput() { return game.Field<bool>(body, "_runInputActive"); }
    void Swim(bool on) {
        game.frame.inWater = on;
        game.Set(limbs, "IsSwimming", on);
    }
    // Whether it runs on by itself now.
    bool Goes() {
        const int before = moves;
        game.Ticks(3);
        return moves > before;
    }
    void Start() {
        Press(kH);
        REQUIRE(Goes());
    }
};

}  // namespace

TEST(AutoRun_TheKeyStartsAndStopsIt) {
    Runner r;
    CHECK(!r.Goes());
    r.Start();
    CHECK_EQ(r.moved.y, 1.0f);
    CHECK(r.runs);
    r.sideways = -0.5f;
    r.game.Ticks(2);
    CHECK_EQ(r.moved.x, -0.5f);
    CHECK_EQ(r.told.size(), 1u);  // how to stop, once
    r.Press(r.kH);
    CHECK(!r.Goes());
    CHECK(!r.runs);
    r.Start();
    CHECK_EQ(r.told.size(), 1u);
}

TEST(AutoRun_ThePlayersOwnKeysStopIt) {
    Runner r;
    r.Start();
    r.forward = -1;
    CHECK((r.game.Ticks(1), !r.Goes()));
    CHECK(!r.runs);
    // Started with forward still held: that is no wish to stop. A new press is.
    r.forward = 1;
    r.Start();
    r.game.Ticks(20);
    CHECK(r.Goes());
    r.forward = 0;
    r.game.Ticks(5);
    CHECK(r.Goes());
    r.forward = 1;
    CHECK((r.game.Ticks(1), !r.Goes()));
}

TEST(AutoRun_OtherThingsToDoStopIt) {
    Runner r;
    r.Start();
    r.states = {5};  // the book
    CHECK((r.game.Ticks(1), !r.Goes()));
    r.states.clear();
    CHECK(!r.Goes());
    r.Start();
    r.states = {4};  // one can write while running, and the key is a letter then
    CHECK(r.Goes());
    r.Press(r.kH);
    CHECK(r.Goes());
    r.states.clear();
    r.game.Set(r.body, "Sitting", true);
    CHECK((r.game.Ticks(1), !r.Goes()));
    r.Press(r.kH);
    CHECK(!r.Goes());
    r.game.Set(r.body, "Sitting", false);
    r.Start();
    r.game.frame.inInventory = true;
    CHECK((r.game.Ticks(1), !r.Goes()));
    CHECK(!r.runs);
}

TEST(AutoRun_PicksThingsUpOnTheWay) {
    Runner r;
    r.Start();
    r.game.Set(r.body, "MovementLocked", true);
    CHECK(!r.Goes());
    CHECK(!r.runs);
    r.game.Ticks(140);  // longer than one may stand at a wall
    r.game.Set(r.body, "MovementLocked", false);
    CHECK(r.Goes());
    CHECK(r.runs);
}

TEST(AutoRun_WhoeverIsHeldForLongDoesNotRunOn) {
    Runner r;
    r.Start();
    r.game.Set(r.body, "MovementLocked", true);
    r.game.Ticks(220);  // asleep, in a trap, in a scene
    r.game.Set(r.body, "MovementLocked", false);
    CHECK(!r.Goes());
    CHECK(!r.runs);
    // And two short stops are not one long one.
    r.Start();
    for (int i = 0; i < 2; ++i) {
        r.game.Set(r.body, "MovementLocked", true);
        r.game.Ticks(110);
        r.game.Set(r.body, "MovementLocked", false);
        CHECK(r.Goes());
    }
}

TEST(AutoRun_AKnockDownEndsIt) {
    Runner r;
    r.Start();
    r.knocked = true;
    r.game.Set(r.body, "MovementLocked", true);
    r.game.Ticks(30);
    r.knocked = false;
    r.game.Set(r.body, "MovementLocked", false);
    CHECK(!r.Goes());
}

TEST(AutoRun_TheGamesSprintToggleIsLeftOff) {
    Runner r;
    r.Start();
    CHECK(r.RunInput());
    r.breath = 0.1f;  // walks to recover
    r.game.Ticks(2);
    CHECK(!r.RunInput());
    r.breath = 1;
    r.game.Ticks(2);
    CHECK(r.RunInput());
    r.Press(r.kH);
    CHECK(!r.RunInput());
    // What the player switched on is not the mod's to switch off.
    r.RunInput() = true;
    r.game.Ticks(5);
    r.Switch(false);
    CHECK(r.RunInput());
}

TEST(AutoRun_EndsWhereOneHasToSwim) {
    Runner r;
    r.Start();
    r.game.frame.inWater = true;  // a brook
    CHECK(r.Goes());
    r.Swim(true);
    CHECK((r.game.Ticks(1), !r.Goes()));
    // Whoever asks for it in the water swims on, up to the next shore and over it.
    r.Start();
    r.game.Ticks(50);
    CHECK(r.Goes());
    r.Swim(false);
    CHECK(r.Goes());
    r.Swim(true);
    CHECK((r.game.Ticks(1), !r.Goes()));
}

TEST(AutoRun_EndsBeforeADeepDrop) {
    Runner r;
    r.edge = 12;
    r.drop = 25;
    r.Start();
    r.game.Ticks(300);
    CHECK(!r.Goes());
    CHECK(!r.runs);
    const float at = r.game.frame.playerPos.z;
    CHECK(at > 7 && at < 11);
    // One can jump down there oneself, and turn round.
    r.game.frame.cameraForward = {0, 0, -1};
    r.Start();
}

TEST(AutoRun_AStepDownIsNoDrop) {
    Runner r;
    r.edge = 6;
    r.drop = 3;
    r.Start();
    r.game.Ticks(300);
    CHECK(r.Goes());
    CHECK(r.game.frame.playerPos.z > 10);
}

TEST(AutoRun_AWallIsNoDropEither) {
    Runner r;
    r.edge = 6;
    r.drop = -1;  // the wall of a cave: nothing behind it
    r.Start();
    while (r.game.frame.playerPos.z < 5) {
        r.game.Ticks(1);
        REQUIRE(r.moves < 1000);
    }
    CHECK(r.Goes());
}

TEST(AutoRun_StopsAtAWall) {
    Runner r;
    r.Start();
    r.wall = true;
    r.game.Ticks(60);
    CHECK(r.Goes());
    r.game.Ticks(120);
    CHECK(!r.Goes());
}

TEST(AutoRun_WalksWhileOutOfBreath) {
    Runner r;
    r.most = 0.5f;  // tired and hungry: it does not come back further
    r.Start();
    r.breath = 0.1f;
    CHECK(r.Goes());
    CHECK(!r.runs);
    r.breath = 0.25f;
    CHECK(r.Goes());
    CHECK(!r.runs);
    r.breath = 0.35f;
    CHECK(r.Goes());
    CHECK(r.runs);
}

TEST(AutoRun_OffLeavesNothing) {
    Runner r;
    for (int i = 0; i < 3; ++i) {
        r.Start();
        r.Switch(false);
        CHECK(!r.runs);
        CHECK(!r.Goes());
        r.Switch(true);
        CHECK(!r.Goes());
    }
}

TEST(AutoRun_TheBodyMayDie) {
    Runner r;
    r.Start();
    r.game.Kill(r.body);
    r.game.Ticks(10);
    r.Switch(false);
    CHECK(r.State() == sc::runner::State::kOff);
}

TEST(AutoRun_AGameWithoutTheName) {
    Runner r({"FirstPersonCharacter::SetOverrideMovement"});
    CHECK(r.State() == sc::runner::State::kUnavailable);
}
