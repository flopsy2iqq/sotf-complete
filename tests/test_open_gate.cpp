// open_gate: a gate the player opened and left behind.
#include <map>

#include "handy_hands.h"
#include "../src/features/build_keys.h"

using namespace sc_test;

namespace {

SC_BINDINGS("test: open_gate");
SC_CLASS(Handle, "Construction", "DefensiveWallGateInteraction");
SC_METHOD(OnKey, Handle, "System.Void OnToggleGateAction(UnityEngine.InputSystem.InputAction.CallbackContext)",
          void(Obj*, sc::KeyPress));

struct Palisade : HandyPlayer {
    static constexpr const char* kGate = "Construction.DefensiveWallGateControl";
    static constexpr const char* kHandle = "Construction.DefensiveWallGateInteraction";
    std::map<Obj*, bool> open;
    Obj *gate = nullptr, *handle = nullptr;
    Palisade() {
        REQUIRE(sc_bindings.Resolve(nullptr));
        game.On(std::string(kGate) + "::get_IsOpen", [this](Call& c) { c.Return(open[c.self]); });
        game.On(std::string(kHandle) + "::OnToggleGateAction", [this](Call& c) {
            Obj* of = game.Component(sc::unity::GameObjectOf(c.self), kGate);
            open[of] = !open[of];
        });
        Obj* go = game.NewGameObject("gate", {kGate, kHandle});
        gate = game.Component(go, kGate);
        handle = game.Component(go, kHandle);
        feature = &game.Only("open_gate");
        game.Ticks(130);
    }
    void Press() { OnKey(handle, {}); }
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

TEST(OpenGate_OffDestroyedAndBusy) {
    Palisade p;
    p.Switch(false);
    p.Press();  // opens it, unseen by the feature
    CHECK(p.open[p.gate]);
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
