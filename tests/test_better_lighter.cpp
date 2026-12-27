#include "light_world.h"

using namespace sc_test;

namespace {

struct HandWorld : LightWorld {
    Obj *lighterLight = nullptr, *flashLight = nullptr, *torchLight = nullptr;
    Obj* inventory = nullptr;
    std::vector<Obj*> items;
    explicit HandWorld(std::vector<std::string> omit = {}) : LightWorld("better_lighter", std::move(omit)) {
        const std::string cls = "TheForest.Items.Inventory.PlayerInventory";
        inventory = game.Component(game.NewGameObject("inventory", {cls}), cls);
        game.SetStatic("TheForest.Utils.LocalPlayer", "Inventory", inventory);
    }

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
        const std::string flicker = "Sons.Lighting.LightFlicker";
        torchLight = NewLight("FireLight", 300, 12, {flicker});
        game.Field<Obj*>(game.Component(torchLight, flicker), "_light") = torchLight;
        sc::unity::SetParent(sc::unity::TransformOf(torchLight), sc::unity::TransformOf(c));
    }
    // An item in one of the hands.
    Obj* Held(const char* cls) {
        Obj* object = game.NewGameObject(cls, {cls});
        items.push_back(game.New("Sons.Inventory.ItemInstance"));
        game.Field<Obj*>(items.back(), "<ItemObject>k__BackingField") = object;
        // T[]: what a List<T> keeps its items in.
        game.Field<Obj*>(inventory, "_equipmentSlots") =
            *reinterpret_cast<Obj**>(reinterpret_cast<uint8_t*>(game.List(items)) + 0x10);
        return game.Component(object, cls);
    }
    // On the body of a friend.
    Obj* OfAFriend(const char* cls, Obj* light) {
        Obj* object = game.NewGameObject(cls, {cls});
        sc::unity::SetParent(sc::unity::TransformOf(light), sc::unity::TransformOf(object));
        return game.Component(object, cls);
    }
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

TEST(BetterLighter_ALightIsChangedAsSoonAsItIsInTheHand) {
    HandWorld w;
    w.game.Ticks(50, 0.1f);
    w.Flashlight();
    w.game.Ticks(3, 0.1f);
    CHECK(About(w.Range(w.flashLight), 75));
}

TEST(BetterLighter_TheLightsOfFriendsToo) {
    HandWorld w;
    w.game.frame.role = sc::Role::kClient;
    w.flashLight = w.NewLight("SpotLight", 11585, 50);
    w.game.Field<Obj*>(w.OfAFriend("Sons.Weapon.FlashlightController", w.flashLight), "_light") = w.DataOf(w.flashLight);
    const std::string flicker = "Sons.Lighting.LightFlicker";
    w.torchLight = w.NewLight("FireLight", 300, 12, {flicker});
    w.OfAFriend("Sons.Weapon.TorchWeaponController", w.torchLight);
    Obj* lamp = w.NewLight("Lamp", 300, 12);
    w.game.Ticks(80, 0.1f);
    CHECK(About(w.Range(w.flashLight), 75));
    CHECK(About(w.Range(w.torchLight), 18));
    CHECK_EQ(w.Range(lamp), 12.0f);
}

TEST(BetterLighter_NeverSearchesForScriptsDuringPlay) {
    HandWorld w;
    w.Lighter(), w.Flashlight(), w.Torch();
    w.game.frame.role = sc::Role::kServer;
    w.game.CheckPlaysWithoutSearching();
}
