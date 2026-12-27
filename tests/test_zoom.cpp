// zoom: closer while the key is held, never while another has the view, and
// nothing left of it afterwards.
#include <cmath>

#include "handy_hands.h"

using namespace sc_test;

namespace {

constexpr const char* kView = "Sons.FieldOfView.FovManager";
constexpr const char* kPlayer = "TheForest.Utils.LocalPlayer";

struct Looker : HandyPlayer {
    Obj *view = nullptr, *head = nullptr, *body = nullptr;

    explicit Looker(std::vector<std::string> omit = {}) : HandyPlayer(std::move(omit)) {
        Obj* eyes = game.NewGameObject("Eyes", {kView});
        game.Set(game.Component(eyes, "UnityEngine.Transform"), "parent", game.frame.player);
        view = game.Component(eyes, kView);
        game.Field<float>(view, "_defaultFov") = 60;
        game.StaticField<int32_t>(kView, "_globalOffset") = 15;  // the player likes a wide view
        game.On(std::string(kView) + "::RegisterAbsolute", [this](Call& c) {
            game.Field<Obj*>(c.self, "_activeSource") = c.Arg<Obj*>(0);
            Fov() = c.Arg<float>(1);
            c.Return(true);
        });
        game.On(std::string(kView) + "::Unregister", [this](Call& c) {
            if (game.Field<Obj*>(c.self, "_activeSource") != c.Arg<Obj*>(0)) return;
            game.Field<Obj*>(c.self, "_activeSource") = nullptr;
            Fov() = 60;
        });
        head = game.New("SimpleMouseRotator");
        body = game.New("SimpleMouseRotator");
        Speed(head) = 5;
        Speed(body) = 4;
        game.StaticField<Obj*>(kPlayer, "<CamRotator>k__BackingField") = head;
        game.StaticField<Obj*>(kPlayer, "<MainRotator>k__BackingField") = body;
        feature = &game.Only("zoom");
        game.Ticks(3);
    }
    float fov_ = 60;
    float& Fov() { return fov_; }  // what the game is told, without the player's own 15 degrees
    float& Speed(Obj* rotator) { return game.Field<float>(rotator, "rotationSpeed"); }
    Obj* Source() { return game.Field<Obj*>(view, "_activeSource"); }
};

bool Near(float a, float b, float by = 0.02f) { return std::fabs(a - b) < by; }

}  // namespace

TEST(Zoom_CloserWhileHeldAndBackAfterwards) {
    Looker w;
    CHECK(!w.Source());
    w.Hold(w.kF);
    w.game.Ticks(3);
    CHECK(w.Fov() < 60 && w.Fov() > 27);  // on its way
    w.game.Ticks(30);
    // 75 degrees, twice closer: 2 atan(tan(37.5) / 2) = 41.99
    CHECK(Near(w.Fov() + 15, 41.99f, 0.1f));
    CHECK(Near(w.Speed(w.head), 2.5f));
    CHECK(Near(w.Speed(w.body), 2));
    w.Hold(w.kF, false);
    w.game.Ticks(30);
    CHECK_EQ(w.Fov(), 60.0f);
    CHECK(!w.Source());
    CHECK_EQ(w.Speed(w.head), 5.0f);
    CHECK_EQ(w.Speed(w.body), 4.0f);
}

TEST(Zoom_NeverTakesTheViewFromAnother) {
    Looker w;
    Obj* scope = w.game.NewGameObject("Scope");
    w.game.Field<Obj*>(w.view, "_activeSource") = scope;
    w.Fov() = 20;
    w.Hold(w.kF);
    w.game.Ticks(30);
    CHECK_EQ(w.Fov(), 20.0f);
    CHECK(w.Source() == scope);
    CHECK_EQ(w.Speed(w.head), 5.0f);

    // And lets go when somebody comes while it has it.
    w.game.Field<Obj*>(w.view, "_activeSource") = nullptr;
    w.game.Ticks(30);
    CHECK(w.Source() && w.Source() != scope);
    w.game.Field<Obj*>(w.view, "_activeSource") = scope;
    w.Fov() = 20;
    w.game.Ticks(5);
    CHECK(w.Source() == scope);
    CHECK_EQ(w.Fov(), 20.0f);
    CHECK_EQ(w.Speed(w.head), 5.0f);
    // The key is still down when the scope goes: closer again.
    w.game.Field<Obj*>(w.view, "_activeSource") = nullptr;
    w.game.Ticks(30);
    CHECK(w.Source());
}

TEST(Zoom_TheKeyBelongsToTheChatAndTheMenusFirst) {
    Looker w;
    for (const int32_t state : {1, 3, 4, 5, 9, 18}) {
        w.states = {state};
        w.Hold(w.kF);
        w.game.Ticks(10);
        CHECK(!w.Source());
        w.Hold(w.kF, false);
        w.game.Ticks(1);
    }
    w.states = {10};  // building does not take the view
    w.Hold(w.kF);
    w.game.Ticks(10);
    CHECK(w.Source());
    w.game.frame.paused = true;
    w.game.Ticks(20);
    CHECK(!w.Source());
}

TEST(Zoom_AnotherKeyOrNone) {
    Looker w;
    for (sc::OptionBase* o : w.feature->Options())
        if (std::string(o->Key()) == "key") {
            CHECK(o->Set("mouse_5"));
            w.game.Ticks(1);
            w.Hold(w.kF);
            w.game.Ticks(5);
            CHECK(!w.Source());
            w.game.Set(w.forward, "isPressed", true);
            w.game.Ticks(5);
            CHECK(w.Source());
            CHECK(o->Set("none"));
            w.game.Ticks(30);
            CHECK(!w.Source());
            CHECK(!o->Set("W"));  // a key of the game
        }
}

TEST(Zoom_SwitchedOffInTheMiddleLeavesNothing) {
    Looker w;
    const int before = w.game.Living("UnityEngine.GameObject");
    for (int i = 0; i < 3; ++i) {
        w.Hold(w.kF);
        w.game.Ticks(8);
        CHECK(w.Source());
        w.Switch(false);
        CHECK(!w.Source());
        CHECK_EQ(w.Fov(), 60.0f);
        CHECK_EQ(w.Speed(w.head), 5.0f);
        CHECK_EQ(w.Speed(w.body), 4.0f);
        CHECK_EQ(w.game.Living("UnityEngine.GameObject"), before);
        w.Hold(w.kF, false);
        w.Switch(true);
    }
}

TEST(Zoom_TheObjectsMayDie) {
    Looker w;
    w.Hold(w.kF);
    w.game.Ticks(10);
    w.game.Kill(w.head);
    w.game.Ticks(5);
    w.game.Kill(w.view);
    w.game.Ticks(5);
    CHECK_EQ(w.Speed(w.body), 2.0f);
    w.Switch(false);
    CHECK(w.State() == sc::runner::State::kOff);
    CHECK_EQ(w.Speed(w.body), 4.0f);
}

TEST(Zoom_AGameWithoutTheName) {
    Looker w({"Sons.FieldOfView.FovManager::RegisterAbsolute"});
    CHECK(w.State() == sc::runner::State::kUnavailable);
}
