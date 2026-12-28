// plan_needs: what a started building still needs beyond what one carries.
#include "base_life.h"

using namespace sc_test;

namespace {

SC_BINDINGS("test: plan_needs");
SC_CLASS(RectTransform, "UnityEngine", "RectTransform");

const std::string kCrafting = "Sons.Crafting.Structures.";

struct Yard : BaseLife {
    Obj *action = nullptr, *system = nullptr, *node = nullptr;
    std::vector<Obj*> links;
    Yard() {
        action = game.Component(actions, kActions);
        system = game.New(kCrafting + "StructureCraftingSystem");
        game.Field<Obj*>(action, "_structureCraftingSystem") = system;
        node = game.New(kCrafting + "StructureCraftingNode");
        Start("plan_needs");
    }
    // An ingredient of the building, and how much of it is done.
    Obj* Needs(int32_t item, int count, int done = 0) {
        Obj* what = game.New(kCrafting + "StructureCraftingRecipeIngredient");
        game.Field<int32_t>(what, "ItemId") = item;
        game.Field<int32_t>(what, "Count") = count;
        Obj* link = game.New(kCrafting + "StructureCraftingNode.CraftingIngredientLink");
        game.Field<Obj*>(link, "<Ingredient>k__BackingField") = what;
        game.Field<int32_t>(link, "<AppliedCount>k__BackingField") = done;
        links.push_back(link);
        game.Field<Obj*>(node, "_craftingIngredientLinks") = game.List(links);
        return link;
    }
    std::string StandAt(Obj* which) {
        game.Field<Obj*>(system, "<ActiveStructureNode>k__BackingField") = which;
        game.Ticks(80);
        return Says();
    }
    Obj* Lies(int32_t item) {
        Obj* go = game.NewGameObject("thing", {"Sons.Gameplay.PickUp", "UnityEngine.Collider"});
        game.Field<int32_t>(game.Component(go, "Sons.Gameplay.PickUp"), "_itemId") = item;
        about.push_back(go);
        return go;
    }
};

}  // namespace

TEST(PlanNeeds_WithoutWhatOneCarriesAndWithWhatIsNear) {
    Yard y;
    y.Needs(Yard::kLog, 14, 0);
    y.Needs(Yard::kRope, 2, 2);
    y.bag[Yard::kLog] = 2;
    CHECK_EQ(y.Says(), "");
    CHECK_EQ(y.StandAt(y.node), "Still to get: Log 12");
    for (int i = 0; i < 3; ++i) y.Lies(Yard::kLog);
    y.Lies(Yard::kStick);
    y.game.Field<bool>(y.game.Component(y.Lies(Yard::kLog), "Sons.Gameplay.PickUp"), "_isCollected") = true;
    Obj* rack = y.Furniture("Log rack", {4, 0, 0});
    y.Holder(rack, Yard::kLog, 4, 10);
    y.Holder(y.Furniture("Far rack", {60, 0, 0}), Yard::kLog, 9, 10);
    y.game.Ticks(200);
    CHECK_EQ(y.Says(), "Still to get: Log 12 (7 nearby)");
    CHECK_EQ(y.StandAt(nullptr), "");
}

TEST(PlanNeeds_SeveralThingsAndNothingAtAll) {
    Yard y;
    y.Needs(Yard::kLog, 2);
    Obj* rope = y.Needs(Yard::kRope, 3, 1);
    y.Needs(Yard::kLog, 3);  // a second place for the same thing
    CHECK_EQ(y.StandAt(y.node), "Still to get: Log 5, Rope 2");
    y.game.Field<int32_t>(y.game.Field<Obj*>(rope, "<Ingredient>k__BackingField"), "<DisabledCount>k__BackingField") = 2;
    y.bag[Yard::kLog] = 5;
    y.game.Ticks(60);
    CHECK_EQ(y.Says(), "You have all it needs");  // the last of it has just been found
    y.game.Ticks(120);
    CHECK_EQ(y.Says(), "");  // and is no news for long
    y.bag[Yard::kLog] = 4;
    y.game.Ticks(80);
    CHECK_EQ(y.Says(), "Still to get: Log 1");
    y.bag[Yard::kLog] = 5;
    for (Obj* link : y.links) y.game.Field<int32_t>(link, "<AppliedCount>k__BackingField") = 3;
    y.game.Ticks(80);
    CHECK_EQ(y.Says(), "");
}

// Whoever comes with everything in the bag needs no words.
TEST(PlanNeeds_NothingMissingIsNoNews) {
    Yard y;
    y.Needs(Yard::kLog, 2);
    y.bag[Yard::kLog] = 2;
    for (int i = 0; i < 4; ++i) {
        CHECK_EQ(y.StandAt(y.node), "");
        CHECK_EQ(y.StandAt(nullptr), "");
    }
    y.bag[Yard::kLog] = 0;
    CHECK_EQ(y.StandAt(y.node), "Still to get: Log 2");
    y.bag[Yard::kLog] = 2;  // found, but one has turned away from the plan
    CHECK_EQ(y.StandAt(nullptr), "");
    CHECK_EQ(y.StandAt(y.node), "");
}

// Under the crosshair stand the arrow, the thing, its key, the bin and its key.
// The last ends 157 units below the middle of the screen.
TEST(PlanNeeds_StandsClearOfTheGamesIcons) {
    Yard y;
    y.Needs(Yard::kLog, 2);
    CHECK(!y.StandAt(y.node).empty());
    Obj* rect = y.game.Component(y.Label(), "UnityEngine.RectTransform");
    CHECK(y.game.Get<sc::Vec2>(rect, "anchoredPosition").y < -165);
}

// A base has hundreds of finished things, and most of them hold nothing.
TEST(PlanNeeds_ALargeBaseIsLookedThroughSlowly) {
    Yard y;
    y.Needs(Yard::kLog, 9);
    for (int i = 0; i < 400; ++i) (void)y.Furniture("Chair", {static_cast<float>(i % 9), 0, 0});
    y.Holder(y.Furniture("Log rack", {4, 0, 0}), Yard::kLog, 4, 10);
    y.game.Field<Obj*>(y.system, "<ActiveStructureNode>k__BackingField") = y.node;
    const auto looks = [&] {
        return y.game.Calls("UnityEngine.GameObject::GetComponentInChildren") +
               y.game.Calls("UnityEngine.GameObject::GetComponentsInChildren");
    };
    int most = 0;
    for (int i = 0; i < 400; ++i) {
        const int before = looks();
        y.game.Ticks(1);
        most = std::max(most, looks() - before);
    }
    CHECK(most <= 8);
    CHECK_EQ(y.Says(), "Still to get: Log 9 (4 nearby)");
    const int before = looks();
    y.game.Ticks(400);  // more than two rounds
    CHECK(looks() - before < 20);
}

TEST(PlanNeeds_QuietWhereItDoesNotMatter) {
    Yard y;
    y.Needs(Yard::kLog, 2);
    y.game.Field<bool>(y.system, "<InstantBuild>k__BackingField") = true;  // a creative game
    CHECK_EQ(y.StandAt(y.node), "");
    y.game.Field<bool>(y.system, "<InstantBuild>k__BackingField") = false;
    y.game.Ticks(80);
    CHECK(!y.Says().empty());
    y.game.Field<bool>(y.action, "<InPlacementMode>k__BackingField") = true;
    y.game.Ticks(80);
    CHECK_EQ(y.Says(), "");
    y.game.Field<bool>(y.action, "<InPlacementMode>k__BackingField") = false;
    y.game.frame.inInventory = true;
    y.game.Ticks(80);
    CHECK_EQ(y.Says(), "");
}

TEST(PlanNeeds_ThePlanIsTornDown) {
    Yard y;
    y.Needs(Yard::kLog, 2);
    Obj* rack = y.Furniture("Log rack", {4, 0, 0});
    Obj* holder = y.Holder(rack, Yard::kLog, 4, 10);
    CHECK_EQ(y.StandAt(y.node), "Still to get: Log 2 (4 nearby)");
    y.game.Kill(holder);
    y.game.Kill(y.game.Component(rack, Yard::kThing));
    y.game.Ticks(200);
    CHECK_EQ(y.Says(), "Still to get: Log 2");
    y.game.Kill(y.node);
    y.game.Ticks(80);
    CHECK_EQ(y.Says(), "");
    CHECK(y.State() == sc::runner::State::kRunning);
}

TEST(PlanNeeds_OffLeavesNothing) {
    Yard y;
    y.Needs(Yard::kLog, 2);
    CHECK(!y.StandAt(y.node).empty());
    y.Switch(false);
    const int handles = Fake()->handles(), objects = y.game.Living("UnityEngine.GameObject");
    for (int i = 0; i < 10; ++i) {
        y.Switch(true);
        CHECK(!y.StandAt(y.node).empty());
        y.Switch(false);
        CHECK_EQ(y.Says(), "");
    }
    CHECK_EQ(Fake()->handles(), handles);
    CHECK_EQ(y.game.Living("UnityEngine.GameObject"), objects);
}

TEST(PlanNeeds_PlaysWithoutSearching) {
    Yard y;
    y.Needs(Yard::kLog, 2);
    y.StandAt(y.node);
    y.game.CheckPlaysWithoutSearching();
}
