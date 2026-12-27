#include "light_world.h"

using namespace sc_test;

namespace {

struct HandWorld : LightWorld {
    Obj *lighterLight = nullptr, *flashLight = nullptr, *torchLight = nullptr;
    explicit HandWorld(std::vector<std::string> omit = {}) : LightWorld("better_lighter", std::move(omit)) {}

    void Lighter() {
        lighterLight = NewLight("LocalPlayerPlasmaLight", 4096, 15);
        game.Set(lighterLight, "color", sc::Color{0.68f, 0, 1, 1});
        Obj* c = Held("Sons.Item.PlasmaLighterController");
        game.Field<Obj*>(c, "_localPlayerLight") = lighterLight;
    }
    void Flashlight() {
        flashLight = NewLight("SpotLight", 11585, 50);
        Obj* c = Held("Sons.Weapon.FlashlightController");
        game.Field<Obj*>(c, "_light") = DataOf(flashLight);
    }
    void Torch() {
        Obj* c = Held("Sons.Weapon.TorchWeaponController");
        torchLight = NewLight("FireLight", 300, 12);
        const std::string flicker = "Sons.Lighting.LightFlicker";
        Obj* go = game.NewGameObject("Flicker", {flicker});
        game.Field<Obj*>(game.Component(go, flicker), "_light") = torchLight;
        sc::unity::SetParent(sc::unity::TransformOf(go), sc::unity::TransformOf(c));
    }
    Obj* Held(const char* cls) { return game.Component(game.NewGameObject(cls, {cls}), cls); }
    float Range(Obj* light) { return game.Get<float>(light, "range"); }
    float Dimmer(Obj* light) { return game.Get<float>(DataOf(light), "lightDimmer"); }
    sc::Color ColorOf(Obj* light) { return game.Get<sc::Color>(light, "color"); }
};

}  // namespace

TEST(BetterLighter_AllThreeReachFurther) {
    HandWorld w;
    w.Lighter(), w.Flashlight(), w.Torch();
    w.game.Ticks(10, 0.1f);
    CHECK(About(w.Range(w.lighterLight), 22.5f));
    CHECK(About(w.Range(w.flashLight), 75));
    CHECK(About(w.Range(w.torchLight), 18));
    CHECK(About(w.Dimmer(w.flashLight), 1.15f));
    // The flashlight's intensity is its battery, and stays the game's.
    CHECK_EQ(w.game.Get<float>(w.flashLight, "intensity"), 11585.0f);
}

TEST(BetterLighter_OnlyTheLighterGetsWhiter) {
    HandWorld w;
    w.Lighter(), w.Torch();
    w.game.Ticks(10, 0.1f);
    CHECK(About(w.ColorOf(w.lighterLight).g, 0.35f));
    CHECK(About(w.ColorOf(w.lighterLight).b, 1));
    CHECK_EQ(w.ColorOf(w.torchLight).g, 1.0f);
}

TEST(BetterLighter_AnItemPutAwayIsForgotten) {
    HandWorld w;
    w.Lighter();
    w.game.Ticks(10, 0.1f);
    w.game.Kill(sc::unity::GameObjectOf(w.lighterLight));
    w.game.Ticks(30, 0.1f);
    CHECK(w.Runs());
    w.Flashlight();  // another one is taken out
    w.game.Ticks(30, 0.1f);
    CHECK(About(w.Range(w.flashLight), 75));
}

TEST(BetterLighter_PutsEverythingBack) {
    HandWorld w;
    w.Lighter(), w.Flashlight(), w.Torch();
    w.LeavesNothing();
    CHECK(About(w.Range(w.lighterLight), 15));
    CHECK(About(w.Range(w.flashLight), 50));
    CHECK(About(w.Dimmer(w.torchLight), 1));
    CHECK_EQ(w.ColorOf(w.lighterLight).g, 0.0f);
}

TEST(BetterLighter_StaysOffWithoutTheLighter) {
    HandWorld w({"Sons.Item.PlasmaLighterController::_localPlayerLight"});
    w.game.Ticks(5, 0.1f);
    CHECK(w.State() == sc::runner::State::kUnavailable);
}
