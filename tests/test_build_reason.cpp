// The words under the crosshair, and when there are none.
#include "../src/features/build_checks.h"
#include "build_world.h"
#include "clock.h"
#include "runner.h"

using namespace sc_test;

namespace {

SC_BINDINGS("test: build_reason");
SC_CLASS(Place, "TheForest.Player.Actions", "PlayerStructurePlaceAction.SinglePlaceOperation");
SC_METHOD(MayIgnore, Place,
          "System.Boolean <CheckIfPlacementSpaceIsValid>g__TryPassOverlappingCollidersFilter|75_0(UnityEngine.Collider, "
          "System.Boolean, System.Collections.Generic.IReadOnlyList<System.Int32>)",
          bool(sc::Obj*, sc::Obj*, bool, sc::Obj*));
SC_CLASS(OnGround, "Construction", "PlaceOnGroundModule");
SC_METHOD(TooClose, OnGround,
          "System.Boolean <CheckForInvalidPlacement>g__CheckForStructureProximity|23_1(Construction.TargetInfo, "
          "UnityEngine.Vector3, UnityEngine.Quaternion, UnityEngine.Vector3)",
          bool(sc::Obj*, sc::Obj*, sc::Vec3, sc::Quat, sc::Vec3));
SC_CLASS(GameObject, "UnityEngine", "GameObject");

const std::string kActions = "TheForest.Player.Actions.PlayerStructurePlaceAction";
const std::string kSingle = kActions + ".SinglePlaceOperation";
const std::string kGround = "Construction.PlaceOnGroundModule";
const std::string kCrafting = "Sons.Crafting.Structures.";

struct World : BuildWorld {
    sc::Obj *action, *operation, *recipe, *root, *preview, *primary, *addKey, *system, *stagedModule;
    bool keyDown = false, addDown = false, placeDown = false;
    int carried = 0;

    explicit World(std::vector<std::string> omit = {}) : BuildWorld(std::move(omit)) {
        REQUIRE(sc_bindings.Resolve(nullptr));
        game.SetParent("Construction.PlaceBeamOnGroundModule", kGround);
        game.SetParent("Construction.PlaceFencePostOnGroundModule", kGround);
        // The interface with a text to copy.
        game.SetParent("TMPro.TextMeshProUGUI", "TMPro.TMP_Text");
        sc::Obj* hud = game.NewGameObject("PlayerUI", {"HudGui", "UnityEngine.Canvas"});
        sc::Obj* view = Under(hud, game.NewGameObject("message", {"TMPro.TextMeshProUGUI"}));
        game.SetStatic("HudGui", "Instance", game.Component(hud, "HudGui"));
        game.Field<sc::Obj*>(game.Component(hud, "HudGui"), "_generalMessageView") = view;

        sc::Obj* actions = game.NewGameObject("SpecialActions", {kRelocate, kActions});
        game.SetStatic("TheForest.Utils.LocalPlayer", "SpecialActions", actions);
        action = game.Component(actions, kActions);
        operation = game.New(kSingle);
        recipe = game.New(kCrafting + "StructureRecipe");
        root = game.Component(game.NewGameObject("root"), "UnityEngine.Transform");
        preview = game.New(kCrafting + "StructureCraftingNode");
        primary = game.New("UnityEngine.InputSystem.InputAction");
        addKey = game.New("UnityEngine.InputSystem.InputAction");
        sc::Obj* map = game.New("Sons.Input.SonsInputMapping");
        system = game.New(kCrafting + "StructureCraftingSystem");
        game.Field<sc::Obj*>(map, "m_StructureCrafting_AddIngredient") = addKey;
        game.Field<sc::Obj*>(action, "_inputMapping") = map;
        game.Field<sc::Obj*>(action, "_structureCraftingSystem") = system;
        game.Field<sc::Obj*>(action, "_activePlaceOperation") = operation;
        game.Field<sc::Obj*>(operation, "_recipe") = recipe;
        game.Field<sc::Obj*>(operation, "_placementTargetRoot") = root;
        game.Field<sc::Obj*>(operation, "_placementTargetRotation") = root;
        game.Field<sc::Obj*>(operation, "<PreviewStructureNode>k__BackingField") = preview;
        game.Field<sc::Obj*>(operation, "_primaryAction") = primary;
        game.Field<float>(operation, "_maxPlacementRange") = 6;
        game.Set(root, "position", sc::Vec3{0, 0, 2});
        game.On("UnityEngine.InputSystem.InputAction::WasPressedThisFrame", [this](Call& c) {
            c.Return(c.self == primary ? keyDown : c.self == addKey && addDown);
        });
        game.On("Construction.ConstructionInput::PlaceDown", [this](Call& c) { c.Return(placeDown); });
        game.On("Construction.ConstructionManager.ItemManager::AmountOfHeldOnly", [this](Call& c) { c.Return(carried); });
        game.Field<sc::Obj*>(manager, "<Items>k__BackingField") = game.New("Construction.ConstructionManager.ItemManager");
        stagedModule = game.New(kGround);
        sc::settings::Get().language.Set("en");
        game.Only("build_reason");
        game.Ticks(30);
    }
    void RedPlan() { game.Field<bool>(action, "<InPlacementMode>k__BackingField") = true; }
    void RedLog(sc::Obj* which) {
        game.Field<sc::Obj*>(staged, "<Module>k__BackingField") = which;
        game.Field<bool>(target, "<IsInvalid>k__BackingField") = true;
    }
    sc::Obj* Label() {
        for (sc::Obj* go : sc::unity::FindAll(GameObject, true))
            if (sc::unity::Name(go) == "sotf-complete reason" && sc::unity::IsActive(go)) return go;
        return nullptr;
    }
    std::string Says() {
        sc::Obj* go = Label();
        return go ? sc::Il2CppApi::Get().StringText(game.Get<sc::Obj*>(game.Component(go, "TMPro.TextMeshProUGUI"), "text")) : "";
    }
    // The dark copies behind the words that can be seen now.
    std::vector<sc::Obj*> Shadows() {
        std::vector<sc::Obj*> all;
        for (sc::Obj* go : sc::unity::FindAll(GameObject, true))
            if (sc::unity::Name(go) == "sotf-complete reason shadow" && sc::unity::IsActive(go))
                all.push_back(game.Component(go, "TMPro.TextMeshProUGUI"));
        return all;
    }
    sc::Obj* Ground() {
        for (sc::Obj* go : sc::unity::FindAll(GameObject, true))
            if (sc::unity::Name(go) == "sotf-complete reason ground" && sc::unity::IsActive(go)) return go;
        return nullptr;
    }
    size_t Lines() {
        size_t n = 0;
        for (sc::Obj* go : sc::unity::FindAll(GameObject, true))
            n += sc::unity::Name(go) == "sotf-complete outline" && sc::unity::IsActive(go);
        return n;
    }
    // The game's check meets this on every frame.
    void Meets(sc::Obj* thing, int frames) {
        for (int i = 0; i < frames; ++i) {
            game.Ticks(1);
            MayIgnore(operation, game.Component(thing, "UnityEngine.Collider"), false, nullptr);
        }
    }
};

}  // namespace

TEST(BuildReason_QuietWhenThereIsNothingToSay) {
    World w;
    w.game.Ticks(100);
    CHECK_EQ(w.Says(), "");
    w.game.Field<bool>(w.operation, "<HasValidPlacementTarget>k__BackingField") = true;
    w.RedPlan();
    w.game.Ticks(100);
    CHECK_EQ(w.Says(), "");
}

TEST(BuildReason_NamesAndMarksTheThingInTheWay) {
    World w;
    sc::Obj* rock = w.Solid("rock", nullptr, {}, "Default");
    w.RedPlan();
    w.Meets(rock, 15);
    CHECK_EQ(w.Says(), "");  // a red flicker while one looks for a place
    w.Meets(rock, 40);
    CHECK_EQ(w.Says(), "Something is in the way");
    CHECK_EQ(w.Lines(), 1u);
    w.game.Field<bool>(w.operation, "<HasValidPlacementTarget>k__BackingField") = true;
    w.game.Ticks(20);
    CHECK_EQ(w.Says(), "");
    CHECK_EQ(w.Lines(), 0u);
}

// The words stand on grass, leaves and snow.
TEST(BuildReason_TheWordsStandOnADarkGround) {
    World w;
    Obj* white = w.game.New("UnityEngine.Texture2D");
    w.game.On("UnityEngine.Texture2D::get_whiteTexture", [=](Call& c) { c.Return(white); });
    w.game.On("TMPro.TMP_Text::get_preferredWidth", [](Call& c) { c.Return(300.0f); });
    w.game.On("TMPro.TMP_Text::get_preferredHeight", [](Call& c) { c.Return(34.0f); });
    sc::Obj* rock = w.Solid("rock", nullptr, {}, "Default");
    w.RedPlan();
    w.Meets(rock, 55);
    CHECK_EQ(w.Shadows().size(), 1u);
    for (sc::Obj* shadow : w.Shadows()) {
        CHECK_EQ(sc::Il2CppApi::Get().StringText(w.game.Get<sc::Obj*>(shadow, "text")), w.Says());
        const auto c = w.game.Get<sc::Color>(shadow, "color");
        CHECK(c.r == 0 && c.g == 0 && c.b == 0 && c.a > 0.5f);
    }
    // And on a dark ground, as wide as they are: a shadow alone is lost on snow.
    sc::Obj* ground = w.Ground();
    REQUIRE(ground);
    const auto c = w.game.Get<sc::Color>(w.game.Component(ground, "UnityEngine.UI.RawImage"), "color");
    CHECK(c.r == 0 && c.g == 0 && c.b == 0 && c.a > 0.45f && c.a < 0.7f);
    sc::Obj* rect = sc::unity::TransformOf(ground);
    const auto size = w.game.Get<sc::Vec2>(rect, "sizeDelta");
    CHECK(size.x > 310 && size.x < 350);
    CHECK(size.y > 34 && size.y < 50);
    w.game.Field<bool>(w.operation, "<HasValidPlacementTarget>k__BackingField") = true;
    w.game.Ticks(20);
    CHECK_EQ(w.Shadows().size(), 0u);
    CHECK(!w.Ground());
}

TEST(BuildReason_AtOnceWhenTheKeyIsPressed) {
    World w;
    sc::Obj* tree = w.Solid("tree", nullptr, {}, "TreeWS");
    w.RedPlan();
    w.Meets(tree, 2);
    w.keyDown = true;
    w.Meets(tree, 1);
    w.keyDown = false;
    w.Meets(tree, 3);
    CHECK_EQ(w.Says(), "A tree is in the way");
}

TEST(BuildReason_NotWhileWalking) {
    World w;
    sc::Obj* rock = w.Solid("rock", nullptr, {}, "Default");
    w.RedPlan();
    for (int i = 0; i < 80; ++i) {
        w.game.frame.cameraPos.x += 0.05f;
        w.Meets(rock, 1);
        CHECK_EQ(w.Says(), "");
    }
}

TEST(BuildReason_ACliffIsNamedButNotDrawn) {
    World w;
    sc::Obj* cliff = w.Solid("cliff", nullptr, {}, "Default");
    w.game.Set(w.game.Component(cliff, "UnityEngine.Collider"), "bounds", sc::Bounds{{0, 0, 0}, {20, 20, 20}});
    w.RedPlan();
    w.Meets(cliff, 60);
    CHECK_EQ(w.Says(), "Something is in the way");
    CHECK_EQ(w.Lines(), 0u);
}

TEST(BuildReason_TheOtherReasonsOfACraftedThing) {
    World w;
    w.RedPlan();
    const auto now = [&] {
        w.game.Ticks(60);
        return w.Says();
    };
    CHECK_EQ(now(), "It does not go here");
    w.game.Set(w.root, "position", sc::Vec3{0, 1.7f, 6});
    CHECK_EQ(now(), "Too far away");
    w.game.Set(w.root, "position", sc::Vec3{0, 0, 2});
    // Tilted by 60 degrees where 30 are allowed.
    w.game.Field<bool>(w.recipe, "_forceUp") = true;
    w.game.Field<float>(w.recipe, "_forceUpAngleThreshold") = 30;
    w.game.Set(w.root, "rotation", sc::Quat{0.5f, 0, 0, 0.8660254f});
    CHECK_EQ(now(), "The ground is too steep");
    w.game.Field<sc::Obj*>(w.preview, "<GroundPresenceProvider>k__BackingField") =
        w.game.New(kCrafting + "GroundOffsetProvider");
    CHECK_EQ(now(), "No ground under a corner");
    w.game.On("Sons.Atmosphere.AmbientManager::IsBasement", [](Call& c) { c.Return(true); });
    CHECK_EQ(now(), "Building is not possible here");
}

TEST(BuildReason_LogsOnTheGround) {
    World w;
    w.RedLog(w.stagedModule);
    w.game.Ticks(60);
    CHECK_EQ(w.Says(), "The ground is too steep");
    w.RedLog(w.game.New("Construction.PlaceBeamOnGroundModule"));
    w.game.Ticks(60);
    CHECK_EQ(w.Says(), "The ground is too uneven");
    // Another building, but not the one it stands on.
    std::vector<sc::Obj*> own, other;
    sc::Obj* mine = w.Building("mine", 1, &own);
    w.Building("other", 1, &other);
    sc::Obj* support = w.game.New("Construction.TargetInfo.Structures");
    w.game.Field<sc::Obj*>(support, "<Structure>k__BackingField") = w.StructureOf(mine);
    w.game.On("Construction.TargetInfo::GetSupport",
              [&](Call& c) { c.Return(c.Arg<int32_t>(0) == 1 ? support : nullptr); });
    w.game.On(kGround + "::<CheckForInvalidPlacement>g__CheckForStructureProximity|23_1", [](Call& c) { c.Return(true); });
    w.game.On("UnityEngine.Physics::OverlapBoxNonAlloc", [&](Call& c) {
        auto* out = reinterpret_cast<sc::Obj**>(sc::Il2CppApi::Get().ArrayData(c.Arg<sc::Obj*>(2)));
        out[0] = w.game.Component(own[0], "UnityEngine.Collider");
        out[1] = w.game.Component(other[0], "UnityEngine.Collider");
        c.Return(2);
    });
    for (int i = 0; i < 60; ++i) {
        w.game.Ticks(1);
        CHECK(TooClose(w.stagedModule, w.target, {}, sc::kIdentity, {1, 1, 1}));
    }
    CHECK_EQ(w.Says(), "Too close to another building");
    CHECK(sc::build::LastRefusal().collider == w.game.Component(other[0], "UnityEngine.Collider"));
    CHECK_EQ(w.Lines(), 1u);
}

// When it is run less often, ticks of the game pass between two of its own.
TEST(BuildReason_KnowsWhatWasInTheWayAlsoWhenItTicksRarely) {
    World w;
    w.RedLog(w.stagedModule);
    std::vector<sc::Obj*> other;
    w.Building("other", 1, &other);
    w.game.On(kGround + "::<CheckForInvalidPlacement>g__CheckForStructureProximity|23_1", [](Call& c) { c.Return(true); });
    w.game.On("UnityEngine.Physics::OverlapBoxNonAlloc", [&](Call& c) {
        reinterpret_cast<sc::Obj**>(sc::Il2CppApi::Get().ArrayData(c.Arg<sc::Obj*>(2)))[0] =
            w.game.Component(other[0], "UnityEngine.Collider");
        c.Return(1);
    });
    for (int i = 0; i < 20; ++i) {
        w.game.Ticks(1, 0.1f);
        w.game.frame.number += 5;
        CHECK(TooClose(w.stagedModule, w.target, {}, sc::kIdentity, {1, 1, 1}));
    }
    w.game.Ticks(1, 0.1f);
    CHECK_EQ(w.Says(), "Too close to another building");
}

// Three frames a second: an old computer, or a film being recorded.
TEST(BuildReason_KnowsWhatWasInTheWayAlsoWhenTheGameIsSlow) {
    static double now = 0;
    now = 500;
    World w;
    sc::SetRealSecondsForTest([] { return now; });
    w.RedLog(w.stagedModule);
    std::vector<sc::Obj*> other;
    w.Building("other", 1, &other);
    w.game.On(kGround + "::<CheckForInvalidPlacement>g__CheckForStructureProximity|23_1", [](Call& c) { c.Return(true); });
    w.game.On("UnityEngine.Physics::OverlapBoxNonAlloc", [&](Call& c) {
        reinterpret_cast<sc::Obj**>(sc::Il2CppApi::Get().ArrayData(c.Arg<sc::Obj*>(2)))[0] =
            w.game.Component(other[0], "UnityEngine.Collider");
        c.Return(1);
    });
    for (int i = 0; i < 10; ++i) {
        CHECK(TooClose(w.stagedModule, w.target, {}, sc::kIdentity, {1, 1, 1}));
        now += 0.35;
        w.game.Ticks(1, 0.35f);
    }
    CHECK_EQ(w.Says(), "Too close to another building");
}

TEST(BuildReason_ForgetsARefusalOfLongAgo) {
    static double now = 0;
    now = 500;
    World w;
    sc::SetRealSecondsForTest([] { return now; });
    w.RedLog(w.stagedModule);
    std::vector<sc::Obj*> other;
    w.Building("other", 1, &other);
    w.game.On(kGround + "::<CheckForInvalidPlacement>g__CheckForStructureProximity|23_1", [](Call& c) { c.Return(true); });
    w.game.On("UnityEngine.Physics::OverlapBoxNonAlloc", [&](Call& c) {
        reinterpret_cast<sc::Obj**>(sc::Il2CppApi::Get().ArrayData(c.Arg<sc::Obj*>(2)))[0] =
            w.game.Component(other[0], "UnityEngine.Collider");
        c.Return(1);
    });
    w.game.Ticks(1);
    CHECK(TooClose(w.stagedModule, w.target, {}, sc::kIdentity, {1, 1, 1}));
    now += 0.1;  // ten frames per second
    CHECK(sc::build::LastRefusal().what == sc::build::InTheWay::kBuilding);
    now += 0.4;
    w.game.Ticks(2);  // nothing was in the way on these
    CHECK(sc::build::LastRefusal().what == sc::build::InTheWay::kNothing);
}

TEST(BuildReason_IsNeverRunLessOften) { CHECK(sc::Feature::Find("build_reason")->Info().everyFrame); }

TEST(BuildReason_ALogWithNothingToHoldIt) {
    World w;
    w.placeDown = true;
    w.game.Ticks(1);
    w.placeDown = false;
    w.game.Ticks(20);
    CHECK_EQ(w.Says(), "");  // an axe
    w.carried = 1;
    w.placeDown = true;
    w.game.Ticks(1);
    w.placeDown = false;
    w.game.Ticks(20);
    CHECK_EQ(w.Says(), "Too far away");
    w.game.Ticks(200);
    CHECK_EQ(w.Says(), "");
    w.line = {{w.Solid("rock", nullptr, {}, "Default"), 2}};
    w.placeDown = true;
    w.game.Ticks(1);
    w.placeDown = false;
    w.game.Ticks(20);
    CHECK_EQ(w.Says(), "Nothing here to hold it");
}

TEST(BuildReason_WhatIsMissingAndHowMuch) {
    World w;
    const std::string kItems = "Sons.Items.Core.";
    w.game.Field<sc::Obj*>(w.system, "<ActiveStructureNode>k__BackingField") = w.preview;
    w.game.SetStatic("TheForest.Utils.LocalPlayer", "Inventory", w.game.New("TheForest.Items.Inventory.PlayerInventory"));
    sc::Obj* item = w.game.New(kItems + "ItemData");
    w.game.Field<sc::Obj*>(item, "_uiData") = w.game.New("ItemUiData");
    bool owns = true;
    w.game.On(kCrafting + "StructureCraftingNode::GetNextRequiredIngredientId", [](Call& c) { c.Return(392); });
    w.game.On(kCrafting + "StructureCraftingNode::TryGetRemainingAmountOfItem", [](Call& c) {
        *c.Arg<int32_t*>(1) = 4;
        c.Return(true);
    });
    w.game.On("TheForest.Items.Inventory.PlayerInventory::Owns", [&](Call& c) { c.Return(owns); });
    w.game.On(kItems + "ItemDatabaseManager::ItemById", [&](Call& c) { c.Return(item); });
    w.game.On("ItemUiData::GetTitleLocalized", [&](Call& c) { c.Return(w.game.String("Stick")); });
    const auto press = [&] {
        w.addDown = true;
        w.game.Ticks(1);
        w.addDown = false;
        w.game.Ticks(20);
        return w.Says();
    };
    CHECK_EQ(press(), "");  // it goes in
    owns = false;
    CHECK_EQ(press(), "Missing: Stick x4");
}

TEST(BuildReason_InThePlayersLanguage) {
    World w;
    sc::settings::Get().language.Set("ru");
    w.RedPlan();
    w.game.Ticks(60);
    CHECK(!w.Says().empty());  // the fake game's strings are Latin only, so no comparison
    CHECK(w.Says() != "It does not go here");
}

TEST(BuildReason_LeavesNothingBehind) {
    World w;
    sc::Feature& f = *sc::Feature::Find("build_reason");
    sc::Obj* rock = w.Solid("rock", nullptr, {}, "Default");
    w.RedPlan();
    const auto off = [&] {
        sc::settings::SetMode(f, sc::Mode::kOff);
        sc::runner::SettingsChanged();
        w.game.Ticks(1);
    };
    off();
    const int handles = Fake()->handles(), objects = w.game.Living("UnityEngine.GameObject"),
              materials = w.game.Living("UnityEngine.Material");
    for (int i = 0; i < 10; ++i) {
        w.game.Only("build_reason");
        w.Meets(rock, 60);
        CHECK_EQ(w.Says(), "Something is in the way");
        off();
        CHECK_EQ(w.Says(), "");
    }
    CHECK_EQ(Fake()->handles(), handles);
    CHECK_EQ(w.game.Living("UnityEngine.GameObject"), objects);
    CHECK_EQ(w.game.Living("UnityEngine.Material"), materials);
}

TEST(BuildReason_WithoutTheInterfaceItGoesOn) {
    World w;
    w.game.SetStatic<sc::Obj*>("HudGui", "Instance", nullptr);
    sc::Obj* rock = w.Solid("rock", nullptr, {}, "Default");
    w.RedPlan();
    w.Meets(rock, 60);
    CHECK_EQ(w.Says(), "");
    CHECK_EQ(w.Lines(), 1u);
    CHECK(sc::runner::StatusOf(*sc::Feature::Find("build_reason")).state == sc::runner::State::kRunning);
}
