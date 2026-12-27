// auto_run: on without a key held, and off as soon as the player wants something else.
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

struct Runner : HandyPlayer {
    Obj* body = nullptr;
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
        game.On("FirstPersonCharacter::SetRunning", [this](Call& c) { runs = c.Arg<bool>(0); });
        feature = &game.Only("auto_run");
        game.Ticks(3);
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
    r.game.Ticks(200);  // however long it takes: standing there is no wall
    r.game.Set(r.body, "MovementLocked", false);
    CHECK(r.Goes());
    CHECK(r.runs);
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
