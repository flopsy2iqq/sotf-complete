// zoom: closer while the key is held, never while another has the view, and
// nothing left of it afterwards.
#include <algorithm>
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
            Take(c.Arg<Obj*>(0), c.Arg<float>(1), c.Arg<float>(2));
            c.Return(true);
        });
        game.On(std::string(kView) + "::Unregister", [this](Call& c) {
            if (game.Field<Obj*>(c.self, "_activeSource") != c.Arg<Obj*>(0)) return;
            game.Field<Obj*>(c.self, "_activeSource") = nullptr;
            target_ = 60;
            speed_ = c.Arg<float>(1);
        });
        head = game.New("SimpleMouseRotator");
        body = game.New("SimpleMouseRotator");
        Speed(head) = 5;
        Speed(body) = 4;
        game.StaticField<Obj*>(kPlayer, "<CamRotator>k__BackingField") = head;
        game.StaticField<Obj*>(kPlayer, "<MainRotator>k__BackingField") = body;
        feature = &game.Only("zoom");
        Frames(3);
    }
    float seen = 75;  // the camera's field of view, the player's own 15 degrees included

    void Take(Obj* source, float fov, float speed) {
        game.Field<Obj*>(view, "_activeSource") = source;
        target_ = fov;
        speed_ = speed;
        full_ = fov - 60;
    }
    // Frames of the game: the mod, then FovManager.Update as it is in the game.
    // It counts the time twice when it is given a speed, so 1000 is a crawl and
    // not at once; without a speed it does 1000 degrees per second.
    void Frames(int count, float dt = 0.016f) {
        for (int i = 0; i < count; ++i) {
            game.Ticks(1, dt);
            const float left = target_ + 15 - seen;
            if (left == 0) continue;
            const float step = speed_ <= 0 ? 1000 : std::max(0.01f, dt * speed_);
            const float done = 1 - std::clamp(std::fabs(left / full_), 0.0f, 1.0f);
            const float by = dt * step * (done > 0 ? done : 1);
            seen = by > std::fabs(left) ? target_ + 15 : seen + std::copysign(by, left);
        }
    }
    float& Speed(Obj* rotator) { return game.Field<float>(rotator, "rotationSpeed"); }
    Obj* Source() { return game.Field<Obj*>(view, "_activeSource"); }

private:
    float target_ = 60, speed_ = 0, full_ = 0;
};

bool Near(float a, float b, float by = 0.02f) { return std::fabs(a - b) < by; }

}  // namespace

TEST(Zoom_CloserWhileHeldAndBackAfterwards) {
    Looker w;
    CHECK(!w.Source());
    w.Hold(w.kF);
    w.Frames(3);
    CHECK(w.seen < 75 && w.seen > 42);  // on its way
    w.Frames(12);
    // 75 degrees, twice closer: 2 atan(tan(37.5) / 2) = 41.99
    CHECK(Near(w.seen, 41.99f, 0.1f));
    CHECK(Near(w.Speed(w.head), 2.5f));
    CHECK(Near(w.Speed(w.body), 2));
    w.Hold(w.kF, false);
    w.Frames(15);
    CHECK_EQ(w.seen, 75.0f);
    CHECK(!w.Source());
    CHECK_EQ(w.Speed(w.head), 5.0f);
    CHECK_EQ(w.Speed(w.body), 4.0f);
}

TEST(Zoom_AsQuickAtAnyFrameRate) {
    for (const int fps : {25, 60, 240}) {
        Looker w;
        w.Hold(w.kF);
        w.Frames(fps / 4, 1.0f / static_cast<float>(fps));
        CHECK(Near(w.seen, 41.99f, 0.1f));
        w.Hold(w.kF, false);
        w.Frames(fps / 4, 1.0f / static_cast<float>(fps));
        CHECK_EQ(w.seen, 75.0f);
    }
}

// Knocked out, dying, a cutscene, asleep: the key is still down.
TEST(Zoom_AnEndOfActingIsAnEndOfZooming) {
    Looker w;
    w.Hold(w.kF);
    for (const int32_t state : {0, 14, 15, 18}) {
        w.states.clear();
        w.Frames(20);
        CHECK(w.Source());
        w.states = {state};
        w.Frames(20);
        CHECK(!w.Source());
        CHECK_EQ(w.seen, 75.0f);
        CHECK_EQ(w.Speed(w.head), 5.0f);
    }
}

TEST(Zoom_NeverTakesTheViewFromAnother) {
    Looker w;
    Obj* scope = w.game.NewGameObject("Scope");
    w.Take(scope, 5, 0);
    w.Hold(w.kF);
    w.Frames(30);
    CHECK_EQ(w.seen, 20.0f);
    CHECK(w.Source() == scope);
    CHECK_EQ(w.Speed(w.head), 5.0f);

    // And lets go when somebody comes while it has it.
    w.game.Field<Obj*>(w.view, "_activeSource") = nullptr;
    w.Frames(30);
    CHECK(w.Source() && w.Source() != scope);
    w.Take(scope, 5, 0);
    w.Frames(10);
    CHECK(w.Source() == scope);
    CHECK_EQ(w.seen, 20.0f);
    CHECK_EQ(w.Speed(w.head), 5.0f);
    // The key is still down when the scope goes: closer again.
    w.game.Field<Obj*>(w.view, "_activeSource") = nullptr;
    w.Frames(30);
    CHECK(w.Source());
}

TEST(Zoom_TheKeyBelongsToTheChatAndTheMenusFirst) {
    Looker w;
    for (const int32_t state : {1, 3, 4, 5, 9, 18}) {
        w.states = {state};
        w.Hold(w.kF);
        w.Frames(10);
        CHECK(!w.Source());
        w.Hold(w.kF, false);
        w.Frames(1);
    }
    w.states = {10};  // building does not take the view
    w.Hold(w.kF);
    w.Frames(10);
    CHECK(w.Source());
    w.game.frame.paused = true;
    w.Frames(20);
    CHECK(!w.Source());
}

TEST(Zoom_AnotherKeyOrNone) {
    Looker w;
    for (sc::OptionBase* o : w.feature->Options())
        if (std::string(o->Key()) == "key") {
            CHECK(o->Set("mouse_5"));
            w.Frames(1);
            w.Hold(w.kF);
            w.Frames(5);
            CHECK(!w.Source());
            w.game.Set(w.forward, "isPressed", true);
            w.Frames(5);
            CHECK(w.Source());
            CHECK(o->Set("none"));
            w.Frames(30);
            CHECK(!w.Source());
            CHECK(!o->Set("W"));  // a key of the game
        }
}

TEST(Zoom_SwitchedOffInTheMiddleLeavesNothing) {
    Looker w;
    const int before = w.game.Living("UnityEngine.GameObject");
    for (int i = 0; i < 3; ++i) {
        w.Hold(w.kF);
        w.Frames(8);
        CHECK(w.Source());
        w.Switch(false);
        CHECK(!w.Source());
        w.Frames(10);
        CHECK_EQ(w.seen, 75.0f);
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
    w.Frames(10);
    w.game.Kill(w.head);
    w.Frames(5);
    w.game.Kill(w.view);
    w.Frames(5);
    CHECK_EQ(w.Speed(w.body), 2.0f);
    w.Switch(false);
    CHECK(w.State() == sc::runner::State::kOff);
    CHECK_EQ(w.Speed(w.body), 4.0f);
}

TEST(Zoom_AGameWithoutTheName) {
    Looker w({"Sons.FieldOfView.FovManager::RegisterAbsolute"});
    CHECK(w.State() == sc::runner::State::kUnavailable);
}
