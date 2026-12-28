// open_gate: a gate the player opened and left behind.
#include <map>

#include "handy_hands.h"

using namespace sc_test;

namespace {

struct Palisade : HandyPlayer {
    static constexpr const char* kGate = "Construction.DefensiveWallGateControl";
    std::map<Obj*, bool> open;
    Obj *gate = nullptr, *handle = nullptr, *focus = nullptr;
    Palisade() {
        game.On(std::string(kGate) + "::get_IsOpen", [this](Call& c) { c.Return(open[c.self]); });
        game.On("Sons.Gameplay.Grabber.Grabber::get_IsFocused", [this](Call& c) { c.Return(focus != nullptr); });
        game.On("Sons.Gameplay.Grabber.Grabber::get_FocusedCollider", [this](Call& c) { c.Return(focus); });
        Obj* go = game.NewGameObject("gate", {kGate, "UnityEngine.Collider"});
        gate = game.Component(go, kGate);
        handle = game.Component(go, "UnityEngine.Collider");
        feature = &game.Only("open_gate");
        game.Ticks(130);
    }
    // The player takes the handle, and the key moves the gate.
    void Press(int ticksAtIt = 5) {
        focus = handle;
        game.Ticks(ticksAtIt, 0.1f);
        open[gate] = !open[gate];
        focus = nullptr;  // the handle is hidden while the gate moves
        game.Ticks(5, 0.1f);
    }
    void Go(float x) {
        game.frame.playerPos.x = x;
        game.Ticks(20, 0.1f);
    }
};

}  // namespace

TEST(OpenGate_ToldOnceWhenOneWalksAway) {
    Palisade p;
    p.Press();
    p.Go(10);
    CHECK(p.told.empty());
    p.Go(40);
    CHECK_EQ(p.told.size(), 1u);
    CHECK_EQ(p.told.back(), "You left a gate open");
    p.Go(0);
    p.Go(40);
    CHECK_EQ(p.told.size(), 1u);
    p.Go(0);
    p.Press();  // shut, and opened again after a long look at it
    p.Press(100);
    p.Go(40);
    CHECK_EQ(p.told.size(), 2u);
}

TEST(OpenGate_NotWhenItIsClosed) {
    Palisade p;
    p.Press();
    p.Press();
    p.Go(40);
    CHECK(p.told.empty());
    p.Go(0);
    p.Press();
    p.open[p.gate] = false;  // a friend closed it
    p.Go(40);
    CHECK(p.told.empty());
}

TEST(OpenGate_NotOnesOthersHaveOpened) {
    Palisade p;
    p.open[p.gate] = true;  // it was open when the player came, who only looks at it
    p.focus = p.handle;
    p.game.Ticks(10, 0.1f);
    p.focus = nullptr;
    p.Go(40);
    CHECK(p.told.empty());
    p.open[p.gate] = false;
    p.Go(0);
    p.focus = p.handle;
    p.game.Ticks(10, 0.1f);
    p.focus = nullptr;
    p.game.Ticks(40, 0.1f);
    p.open[p.gate] = true;  // long after they turned away
    p.Go(40);
    CHECK(p.told.empty());
}

TEST(OpenGate_OffDestroyedAndBusy) {
    Palisade p;
    p.Switch(false);
    p.Press();
    p.Switch(true);
    p.Go(40);
    CHECK(p.told.empty());
    p.Go(0);
    p.open[p.gate] = false;
    p.Press();
    p.states = {18};  // a cutscene: later
    p.Go(40);
    CHECK(p.told.empty());
    p.states.clear();
    p.game.Ticks(20, 0.1f);
    CHECK_EQ(p.told.size(), 1u);
    p.Go(0);
    p.open[p.gate] = false;
    p.Press();
    p.game.Kill(p.gate);
    p.Go(40);
    CHECK_EQ(p.told.size(), 1u);
    CHECK(p.State() == sc::runner::State::kRunning);
}

TEST(OpenGate_PlaysWithoutSearching) {
    Palisade p;
    p.Press();
    p.game.CheckPlaysWithoutSearching();
}
