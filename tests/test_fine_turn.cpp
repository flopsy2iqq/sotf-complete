// fine_turn: slow at first, then faster than the game, and the game's again.
#include <cmath>

#include "base_life.h"

using namespace sc_test;

namespace {

bool Near(float a, float b, float by) { return std::fabs(a - b) < by; }

struct Turner : BaseLife {
    Obj *action = nullptr, *operation = nullptr, *key = nullptr;
    explicit Turner(const char* kind = "SinglePlaceOperation") {
        action = game.Component(actions, kActions);
        operation = game.New(std::string(kActions) + "." + kind);
        key = game.New("UnityEngine.InputSystem.InputAction");
        game.Field<Obj*>(operation, "_rotateAction") = key;
        Speed() = 75;
        game.Field<Obj*>(action, "_activePlaceOperation") = operation;
        Start("fine_turn");
    }
    float& Speed() { return game.Field<float>(operation, "_rotationSpeed"); }
    void Plan(bool on) {
        game.Field<bool>(action, "<InPlacementMode>k__BackingField") = on;
        game.Ticks(1);
    }
};

}  // namespace

TEST(FineTurn_GathersWay) {
    for (const char* kind : {"SinglePlaceOperation", "TreeStructurePlaceOperation"}) {
        Turner t(kind);
        CHECK_EQ(t.Speed(), 75.0f);
        t.Plan(true);
        CHECK(Near(t.Speed(), 13.5f, 0.1f));  // ready for the first frame of a tap
        t.down = {t.key};
        t.game.Ticks(10, 0.02f);
        CHECK(Near(t.Speed(), 13.5f, 0.1f));
        t.game.Ticks(28, 0.02f);
        CHECK(Near(t.Speed(), 75, 2));
        t.game.Ticks(100, 0.02f);
        CHECK(Near(t.Speed(), 135, 0.1f));
        t.down.clear();
        t.game.Ticks(1);
        CHECK(Near(t.Speed(), 13.5f, 0.1f));
        t.Plan(false);
        CHECK_EQ(t.Speed(), 75.0f);
    }
}

TEST(FineTurn_AnotherSpeedIsKept) {
    Turner t;
    t.Plan(true);
    t.Speed() = 150;  // another mod
    t.game.Ticks(1);
    CHECK(Near(t.Speed(), 27, 0.1f));
    t.Plan(false);
    CHECK_EQ(t.Speed(), 150.0f);
}

TEST(FineTurn_OffInTheMiddleOfIt) {
    Turner t;
    t.Plan(true);
    for (int i = 0; i < 10; ++i) {
        t.Switch(false);
        CHECK_EQ(t.Speed(), 75.0f);
        t.Switch(true);
        CHECK(t.Speed() < 20);
    }
    // Several pieces in a row are another kind of work, which does not turn.
    t.game.Field<Obj*>(t.action, "_activePlaceOperation") =
        t.game.New(std::string(Turner::kActions) + ".MultiplePlaceOperation");
    t.game.Ticks(1);
    CHECK_EQ(t.Speed(), 75.0f);
    CHECK(t.State() == sc::runner::State::kRunning);
}

TEST(FineTurn_PlaysWithoutSearching) {
    Turner t;
    t.game.CheckPlaysWithoutSearching();
}
