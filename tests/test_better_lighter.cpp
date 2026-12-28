#include "light_world.h"

using namespace sc_test;

namespace {

// The game's own numbers.
constexpr sc::Color kViolet{0.6784f, 0, 1, 1}, kFilter{0.684f, 0.773f, 1, 1};
constexpr sc::Color kArcGlow{3059377, 0, 4194307.5f, 4096}, kArcPlain{0.872f, 0, 1, 1};

float Luminance(sc::Color c) { return 0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b; }
bool IsFire(sc::Color c) { return c.r > 2 * c.g && c.g > 2 * c.b; }

struct HandWorld : LightWorld {
    Obj *lighterLight = nullptr, *flashLight = nullptr, *torchLight = nullptr;
    Obj* inventory = nullptr;
    Obj *friendsLight = nullptr, *arc = nullptr, *lighterItem = nullptr, *holder = nullptr;
    std::vector<Obj*> items;
    // fire: the player has asked for the flame instead of the violet arc.
    explicit HandWorld(std::vector<std::string> omit = {}, bool fire = true) : LightWorld("better_lighter", std::move(omit)) {
        if (fire) Option("lighter_flame", "1");
        const std::string cls = "TheForest.Items.Inventory.PlayerInventory";
        inventory = game.Component(game.NewGameObject("inventory", {cls}), cls);
        game.SetStatic("TheForest.Utils.LocalPlayer", "Inventory", inventory);
        // 8832 K, what the lighter's lights have; linear, as the engine gives it.
        game.On("UnityEngine.Mathf::CorrelatedColorTemperatureToRGB",
                [](Call& c) { c.Return(c.Arg<float>(0) > 6600 ? kFilter : sc::Color{1, 1, 1, 1}); });
    }

    // PlasmaLighterHeld, which knows nothing of a lighter, with a Renderable, which
    // loads PlasmaLighterAnimated and puts it beside itself; that one has the controller.
    void Lighter() {
        LighterWithoutItsPicture();
        LoadThePicture();
    }
    void LighterWithoutItsPicture() {
        holder = InHand(game.NewGameObject("PlasmaLighterHeld"));
        Obj* renderable = game.NewGameObject("Renderable");
        sc::unity::SetParent(sc::unity::TransformOf(renderable), sc::unity::TransformOf(holder));
    }
    void LoadThePicture() {
        Obj* c = NewLighter();
        sc::unity::SetParent(sc::unity::TransformOf(c), sc::unity::TransformOf(holder));
    }
    Obj* NewLighter() {
        const char* cls = "Sons.Item.PlasmaLighterController";
        Obj* c = game.Component(game.NewGameObject("PlasmaLighterAnimated", {cls}), cls);
        Fill(c);
        return c;
    }
    // Both of its lights and the arc, as in the game's own prefab.
    void Fill(Obj* c) {
        lighterItem = c;
        Obj* group = game.NewGameObject("LightSource");
        sc::unity::SetParent(sc::unity::TransformOf(group), sc::unity::TransformOf(c));
        for (Obj** light : {&lighterLight, &friendsLight}) {
            *light = NewLight(light == &lighterLight ? "LocalPlayerPlasmaLight" : "RemotePlayerPlasmaLight", 4096, 15);
            game.Set(*light, "color", kViolet);
            game.Set(*light, "useColorTemperature", true);
            game.Set(*light, "colorTemperature", 8832.0f);
            sc::unity::SetEnabled(*light, light == &lighterLight);
            sc::unity::SetParent(sc::unity::TransformOf(*light), sc::unity::TransformOf(group));
        }
        if (!arc) {
            arc = game.New("UnityEngine.Material");
            sc::unity::SetColor(arc, Glow(), kArcGlow);
            sc::unity::SetColor(arc, Plain(), kArcPlain);
        }
        for (const char* name : {"PlasmaA", "PlasmaB"}) {
            Obj* part = game.NewGameObject(name, {"UnityEngine.MeshRenderer"});
            game.Set(game.Component(part, "UnityEngine.MeshRenderer"), "sharedMaterial", arc);
            sc::unity::SetParent(sc::unity::TransformOf(part), sc::unity::TransformOf(group));
        }
        game.Field<Obj*>(c, "_localPlayerLight") = lighterLight;
        game.Field<Obj*>(c, "_remotePlayerLight") = friendsLight;
        game.Field<Obj*>(c, "_lightGroup") = group;
    }
    static int32_t Glow() { return sc::unity::PropertyId("_EmissiveColor"); }
    static int32_t Plain() { return sc::unity::PropertyId("_UnlitColor"); }
    // What the light sends out, linear: its colour through its temperature.
    sc::Color Sent(Obj* light) {
        const auto lin = [](float v) { return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f); };
        const sc::Color c = ColorOf(light);
        return {lin(c.r) * kFilter.r, lin(c.g) * kFilter.g, lin(c.b) * kFilter.b, 1};
    }
    bool ArcIsTheGames() {
        const sc::Color a = sc::unity::GetColor(arc, Glow()), b = sc::unity::GetColor(arc, Plain());
        return a.r == kArcGlow.r && a.g == 0 && a.b == kArcGlow.b && b.r == kArcPlain.r && b.g == 0 && b.b == 1;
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
    // An item in one of the hands: the flashlight and the torch have their
    // controllers on the object itself.
    Obj* Held(const char* cls) { return game.Component(InHand(game.NewGameObject(cls, {cls})), cls); }
    Obj* InHand(Obj* object) {
        items.push_back(game.New("Sons.Inventory.ItemInstance"));
        game.Field<Obj*>(items.back(), "<ItemObject>k__BackingField") = object;
        // T[]: what a List<T> keeps its items in.
        game.Field<Obj*>(inventory, "_equipmentSlots") =
            *reinterpret_cast<Obj**>(reinterpret_cast<uint8_t*>(game.List(items)) + 0x10);
        return object;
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

TEST(BetterLighter_TheLighterBurnsLikeFire) {
    HandWorld w;
    w.Lighter(), w.Torch();
    CHECK(!IsFire(w.Sent(w.lighterLight)));
    w.game.Ticks(10, 0.1f);
    const sc::Color light = w.Sent(w.lighterLight);
    CHECK(IsFire(light));
    // As bright to the eye as the violet was with its third of white, not brighter.
    CHECK(About(Luminance(light), 0.212f, 0.004f));
    // What the game's night makes of a dim light, by the colour it gives to shadows
    // (linear): paler, but as warm as the torch, whose 2500 K look right at night.
    const sc::Color night{light.r * 0.307f, light.g * 0.428f, light.b * 0.768f, 1};
    CHECK(night.r > 1.9f * night.g && night.g > 2 * night.b);
    CHECK(light.g / light.r < 0.365f);  // the torch: 0.358
    const sc::Color glow = sc::unity::GetColor(w.arc, w.Glow());
    CHECK(IsFire(glow));
    CHECK(Luminance(glow) < Luminance(kArcGlow));
    CHECK_EQ(glow.a, kArcGlow.a);
    CHECK(IsFire(sc::unity::GetColor(w.arc, w.Plain())) || sc::unity::GetColor(w.arc, w.Plain()).b < 0.2f);
    CHECK_EQ(w.ColorOf(w.torchLight).g, 1.0f);  // the torch is fire already
}

// The violet arc is the game's own design: it stays until the player asks for fire.
TEST(BetterLighter_TheVioletOfTheGameStays) {
    HandWorld w({}, false);
    w.Lighter();
    w.game.Ticks(10, 0.1f);
    CHECK(w.ArcIsTheGames());
    w.Option("lighter_flame", "1");
    w.game.Ticks(10, 0.1f);
    CHECK(IsFire(w.ColorOf(w.lighterLight)));
    w.Option("lighter_flame", "0");
    w.game.Ticks(10, 0.1f);
    CHECK(About(w.ColorOf(w.lighterLight).r, kViolet.r, 0.001f));
    CHECK(About(w.ColorOf(w.lighterLight).g, 0, 0.001f));
    CHECK(w.ArcIsTheGames());
    CHECK(About(w.Range(w.lighterLight), 22.5f));
}

// The night itself: what the moon lights is a matter of the moon, of the game's
// volumes and of the shaders' globals, and none of them may change.
TEST(BetterLighter_GroundInTheMoonlightStaysAsItIs) {
    HandWorld w;
    w.Look({w.NewComponent("ColorAdjustments"), w.NewComponent("ShadowsMidtonesHighlights")});
    Obj* moon = w.NewLight("MoonLight", 0.5f, 10);
    Obj* fire = w.NewLight("FireLight", 128, 30);
    Obj* lamp = w.NewLight("SkullLight", 2048, 6);
    w.game.Set(moon, "color", sc::Color{0.6f, 0.75f, 1, 1});
    w.game.Set(fire, "color", sc::Color{0.877f, 0.532f, 0.095f, 1});
    w.Sky(w.sun, moon);
    const size_t volumes = sc::unity::SlowFindAll(light_test::Volume).size();
    w.Lighter(), w.Torch();
    w.game.Ticks(50, 0.1f);
    CHECK(IsFire(w.Sent(w.lighterLight)));
    CHECK_EQ(sc::unity::SlowFindAll(light_test::Volume).size(), volumes);
    CHECK(w.globals.empty());
    for (const char* cls : {"ColorAdjustments", "ShadowsMidtonesHighlights", "Exposure", "WhiteBalance", "Tonemapping"})
        CHECK(!w.Own(cls));
    const sc::Color c = w.ColorOf(moon);
    CHECK(c.r == 0.6f && c.g == 0.75f && c.b == 1.0f);
    CHECK_EQ(w.game.Get<float>(moon, "intensity"), 0.5f);
    for (Obj* light : {moon, w.sun, fire, lamp}) CHECK(w.Dimmer(light) == 1.0f);
    CHECK_EQ(w.ColorOf(fire).g, 0.532f);
    CHECK_EQ(w.ColorOf(lamp).b, 1.0f);
}

TEST(BetterLighter_TheArcMayGoWithItsBundle) {
    HandWorld w;
    w.Lighter();
    w.game.Ticks(10, 0.1f);
    w.game.Kill(sc::unity::GameObjectOf(w.lighterItem));
    w.game.Kill(w.arc);
    w.game.Ticks(10, 0.1f);
    CHECK(w.Runs());
    w.arc = nullptr;
    w.items.clear();
    w.Lighter();  // loaded anew, with a material of its own
    w.game.Ticks(10, 0.1f);
    CHECK(IsFire(sc::unity::GetColor(w.arc, w.Glow())));
    w.Switch(false);
    w.game.Ticks(1);
    CHECK(w.ArcIsTheGames());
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
    CHECK_EQ(w.ColorOf(w.lighterLight).r, kViolet.r);
    CHECK_EQ(w.ColorOf(w.lighterLight).g, 0.0f);
    CHECK(w.ArcIsTheGames());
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
    w.NewLighter();
    // Of the two lights of a lighter the game lights the second one for a friend.
    sc::unity::SetEnabled(w.lighterLight, false);
    sc::unity::SetEnabled(w.friendsLight, true);
    w.game.Ticks(80, 0.1f);
    CHECK(IsFire(w.Sent(w.friendsLight)));
    CHECK(About(w.Range(w.friendsLight), 22.5f));
    CHECK(!IsFire(w.Sent(w.lighterLight)));
    CHECK(About(w.Range(w.flashLight), 75));
    CHECK(About(w.Range(w.torchLight), 18));
    CHECK_EQ(w.Range(lamp), 12.0f);
}

// The hand has it at once, its lights only when the game has loaded them.
TEST(BetterLighter_TheLighterIsLoadedLater) {
    HandWorld w;
    w.LighterWithoutItsPicture();
    w.game.Ticks(20, 0.1f);
    w.LoadThePicture();
    CHECK_EQ(w.Range(w.lighterLight), 15.0f);
    w.game.Ticks(3, 0.1f);
    CHECK(About(w.Range(w.lighterLight), 22.5f));
    CHECK(IsFire(w.Sent(w.lighterLight)));
    CHECK(!IsFire(w.Sent(w.friendsLight)));
}

// Wherever the game keeps it: a lighter whose light burns for this player is theirs.
TEST(BetterLighter_ALighterThatIsInNoSlot) {
    for (const auto role : {sc::Role::kSingle, sc::Role::kClient}) {
        HandWorld w;
        w.game.frame.role = role;
        Obj* lamp = w.NewLight("Lamp", 300, 12);
        w.NewLighter();
        w.game.Ticks(80, 0.1f);
        CHECK(About(w.Range(w.lighterLight), 22.5f));
        CHECK(IsFire(w.Sent(w.lighterLight)));
        CHECK(IsFire(sc::unity::GetColor(w.arc, w.Glow())));
        CHECK_EQ(w.Range(w.friendsLight), 15.0f);
        CHECK_EQ(w.Range(lamp), 12.0f);
        w.Switch(false);
        w.game.Ticks(1);
        CHECK_EQ(w.Range(w.lighterLight), 15.0f);
        CHECK(w.ArcIsTheGames());
    }
}

TEST(BetterLighter_NeverSearchesForScriptsDuringPlay) {
    HandWorld w;
    w.Lighter(), w.Flashlight(), w.Torch();
    w.game.frame.role = sc::Role::kServer;
    w.game.CheckPlaysWithoutSearching();
}
