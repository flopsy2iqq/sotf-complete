// last_plan: the key brings the last plan back, where the book could have.
#include <cmath>

#include "base_life.h"

using namespace sc_test;
using sc::Vec3;

namespace {

bool Near(float a, float b, float by) { return std::fabs(a - b) < by; }

SC_BINDINGS("test: last_plan");
SC_CLASS(Bag, "TheForest.Items.Inventory", "PlayerInventory");
SC_METHOD(RightHand, Bag, "Sons.Inventory.ItemInstance get_RightHandItem()", Obj*(Obj*));
SC_METHOD(LeftHand, Bag, "Sons.Inventory.ItemInstance get_LeftHandItem()", Obj*(Obj*));
SC_CLASS(Instance, "Sons.Inventory", "ItemInstance");
SC_METHOD(DataOf, Instance, "Sons.Items.Core.ItemData get_Data()", Obj*(Obj*));
SC_CLASS(ItemData, "Sons.Items.Core", "ItemData");
SC_FIELD(ItemId, ItemData, "System.Int32 _id", int32_t);
SC_FIELD(NeverStored, ItemData, "System.Boolean _canNotBeStored", bool);
SC_FIELD(DropsAlways, ItemData, "System.Boolean _alwaysDropOnUnequip", bool);

const std::string kSingle = std::string(BaseLife::kActions) + ".SinglePlaceOperation";
const std::string kBag = "TheForest.Items.Inventory.PlayerInventory";

struct Builder : BaseLife {
    static constexpr int32_t kK = 25;
    Obj *action = nullptr, *operation = nullptr, *rack = nullptr, *bench = nullptr, *preview = nullptr, *character = nullptr;
    bool mayTake = true;
    int stashed = 0, entered = 0, left = 0;
    Obj* given = nullptr;
    Vec3 facing{9, 9, 9};
    bool finished = true, several = false;

    Builder() {
        action = game.Component(actions, kActions);
        operation = game.New(kSingle);
        rack = game.New("Sons.Crafting.Structures.StructureRecipe");
        bench = game.New("Sons.Crafting.Structures.StructureRecipe");
        preview = game.NewGameObject("plan", {"Sons.Crafting.Structures.StructureCraftingNode"});
        game.Field<Obj*>(operation, "<PreviewStructureNode>k__BackingField") =
            game.Component(preview, "Sons.Crafting.Structures.StructureCraftingNode");
        character = game.New("FirstPersonCharacter");
        game.Field<bool>(character, "_isGrounded") = true;
        game.SetStatic("TheForest.Utils.LocalPlayer", "FpCharacter", character);
        game.Field<int32_t>(inventory, "_currentEquipState") = 2;
        game.On(kBag + "::CanEquipItemInLeftHand", [this](Call& c) { c.Return(c.Arg<int32_t>(0) == 552 && mayTake); });
        game.On(kBag + "::StashHeldItems", [this](Call& c) { stashed += c.Arg<bool>(0) && c.Arg<bool>(1); });
        game.On(std::string(kActions) + "::EnterPlacementMode", [this](Call& c) {
            ++entered;
            given = c.Arg<Obj*>(0);
            finished = c.Arg<bool>(1);
            several = c.Arg<bool>(2);
            facing = c.Arg<Vec3>(3);
            Hold_(given);
        });
        Start("last_plan");
    }
    void Hold_(Obj* recipe, bool more = true) {
        game.Field<Obj*>(operation, "_recipe") = recipe;
        game.Field<Obj*>(action, "_activePlaceOperation") = operation;
        game.Field<bool>(action, "<InPlacementMode>k__BackingField") = true;
        game.Field<bool>(action, "<AllowBatchPlace>k__BackingField") = more;
    }
    void PutUp() {
        game.Field<bool>(action, "<InPlacementMode>k__BackingField") = false;
        game.Field<Obj*>(action, "_activePlaceOperation") = nullptr;
        game.Ticks(5);
    }
    // Out of the book, turned, and put up.
    void Build(Obj* recipe, sc::Quat turned = sc::kIdentity) {
        Hold_(recipe);
        game.Set(game.Component(preview, "UnityEngine.Transform"), "rotation", turned);
        game.Ticks(20);
        PutUp();
    }
};

}  // namespace

TEST(LastPlan_ComesBackTurnedAsBefore) {
    Builder b;
    b.Build(b.rack, {0, 0.7071068f, 0, 0.7071068f});  // to the right
    b.Press(Builder::kK);
    CHECK_EQ(b.entered, 1);
    CHECK_EQ(b.stashed, 1);
    CHECK(b.given == b.rack);
    CHECK(!b.finished);  // a plan, not a finished thing
    CHECK(b.several);
    CHECK(Near(b.facing.x, 1, 0.01f));
    CHECK(Near(b.facing.z, 0, 0.01f));
    b.Press(Builder::kK);  // it is in the hand
    CHECK_EQ(b.entered, 1);
    b.PutUp();
    b.Build(b.bench);
    b.Press(Builder::kK);
    CHECK(b.given == b.bench);
}

TEST(LastPlan_NothingBeforeTheFirst) {
    Builder b;
    b.Press(Builder::kK);
    CHECK_EQ(b.entered, 0);
    CHECK_EQ(b.told.size(), 1u);
}

// Moving a finished rack, and putting down a radio, go through the same function.
TEST(LastPlan_OnlyWhatTheBookGives) {
    Builder b;
    b.Build(b.rack);
    b.Hold_(b.bench, false);
    b.game.Ticks(20);
    b.PutUp();
    b.Press(Builder::kK);
    CHECK(b.given == b.rack);
    b.PutUp();
    b.game.Field<bool>(b.operation, "_placeBuilt") = true;
    b.Hold_(b.bench);
    b.game.Ticks(20);
    b.PutUp();
    b.game.Field<bool>(b.operation, "_placeBuilt") = false;
    b.game.Field<Obj*>(b.action, "_onPlaceCustomAction") = b.game.New("Construction.PlayerRelocateScrewStructureAction");
    b.Hold_(b.bench);
    b.game.Ticks(20);
    b.PutUp();
    b.Press(Builder::kK);
    CHECK_EQ(b.entered, 2);
    CHECK(b.given == b.rack);
}

TEST(LastPlan_NotWhereTheBookWouldNotOpen) {
    Builder b;
    b.Build(b.rack);
    const auto refuses = [&] {
        b.Press(Builder::kK);
        return b.entered == 0 && b.stashed == 0;
    };
    b.mayTake = false;  // in the middle of something, or the weapon is busy
    CHECK(refuses());
    b.mayTake = true;
    b.game.Field<int32_t>(b.inventory, "_currentEquipState") = 0;  // the hands change what they hold
    CHECK(refuses());
    b.game.Field<int32_t>(b.inventory, "_currentEquipState") = 2;
    b.game.Field<bool>(b.character, "_isGrounded") = false;
    CHECK(refuses());
    b.game.Field<bool>(b.character, "_isGrounded") = true;
    b.game.frame.inInventory = true;
    CHECK(refuses());
    b.game.frame.inInventory = false;
    b.states = {18};  // knocked out
    CHECK(refuses());
    b.states.clear();
    b.game.frame.constructing = true;
    CHECK(refuses());
    b.game.frame.constructing = false;
    b.Press(Builder::kK);
    CHECK_EQ(b.entered, 1);
}

TEST(LastPlan_LogsInTheArmsAreNotDropped) {
    Builder b;
    b.Build(b.rack);
    Obj* manager = b.game.Component(b.game.NewGameObject("m", {"Construction.ConstructionManager"}), "Construction.ConstructionManager");
    b.game.SetParent("Construction.CollectPlacedElementModule", "Construction.ConstructionModule");
    Obj* module = b.game.New("Construction.CollectPlacedElementModule");
    b.game.Field<Obj*>(module, "<Manager>k__BackingField") = manager;
    b.game.Field<Obj*>(manager, "<Items>k__BackingField") = b.game.New("Construction.ConstructionManager.ItemManager");
    b.game.On("Construction.ConstructionSystem::GetModule", [&](Call& c) { c.Return(c.Arg<int32_t>(0) == 0 ? module : nullptr); });
    b.inArms = 2;
    b.game.Ticks(200);
    b.Press(Builder::kK);
    CHECK_EQ(b.entered, 0);
    CHECK_EQ(b.stashed, 0);
    CHECK_EQ(b.told.size(), 1u);
    b.inArms = 0;
    b.Press(Builder::kK);
    CHECK_EQ(b.entered, 1);
}

// The game lets fall what cannot be put away.
TEST(LastPlan_WhatWouldFallIsKept) {
    Builder b;
    b.Build(b.rack);
    Obj* held = b.game.New("Sons.Inventory.ItemInstance");
    Obj* item = b.game.New("Sons.Items.Core.ItemData");
    bool left = false;
    b.game.Field<int32_t>(item, "_id") = 626;
    b.game.On("Sons.Inventory.ItemInstance::get_Data", [&](Call& c) { c.Return(item); });
    b.game.On(kBag + "::get_RightHandItem", [&](Call& c) { c.Return(left ? nullptr : held); });
    b.game.On(kBag + "::get_LeftHandItem", [&](Call& c) { c.Return(left ? held : nullptr); });
    int told = 0;
    const auto refused = [&] {
        b.Press(Builder::kK);
        CHECK_EQ(b.entered, 0);
        CHECK_EQ(b.stashed, 0);
        CHECK_EQ(b.told.size(), static_cast<size_t>(++told));
        CHECK_EQ(b.told.back(), "Your arms are full");
    };
    b.game.Field<bool>(item, "_alwaysDropOnUnequip") = true;  // a hang glider
    refused();
    b.game.Field<bool>(item, "_alwaysDropOnUnequip") = false;
    b.game.Field<bool>(item, "_canNotBeStored") = true;
    left = true;
    refused();
    b.game.Field<bool>(item, "_canNotBeStored") = false;
    b.bag[402] = 0;  // no backpack: an axe would fall, too
    refused();
    b.game.Field<int32_t>(item, "_id") = 380;
    b.Press(Builder::kK);
    CHECK_EQ(b.entered, 1);
}
TEST(LastPlan_ThingsThatCanBePutAwayAre) {
    Builder b;
    b.Build(b.rack);
    Obj* held = b.game.New("Sons.Inventory.ItemInstance");
    Obj* item = b.game.New("Sons.Items.Core.ItemData");
    b.game.On("Sons.Inventory.ItemInstance::get_Data", [&](Call& c) { c.Return(item); });
    b.game.On(kBag + "::get_RightHandItem", [&](Call& c) { c.Return(held); });
    b.Press(Builder::kK);
    CHECK_EQ(b.entered, 1);
    CHECK_EQ(b.stashed, 1);
}

TEST(LastPlan_LeavesThePlanOneStandsAt) {
    Builder b;
    const std::string kWork = "TheForest.Player.Actions.PlayerStructureCraftingAction";
    b.actions = b.game.NewGameObject("SpecialActions", {Builder::kActions, kWork});
    b.game.SetStatic("TheForest.Utils.LocalPlayer", "SpecialActions", b.actions);
    b.game.On(kWork + "::ExitBuildMode", [&](Call&) { ++b.left; });
    b.Build(b.rack);
    b.game.Field<bool>(b.game.Component(b.actions, kWork), "<InBuildMode>k__BackingField") = true;
    b.Press(Builder::kK);
    CHECK_EQ(b.left, 1);
    CHECK_EQ(b.entered, 1);
}

TEST(LastPlan_OffAndDeadRecipes) {
    Builder b;
    b.Build(b.rack);
    b.game.Kill(b.rack);
    b.Press(Builder::kK);
    CHECK_EQ(b.entered, 0);
    b.Build(b.bench);
    b.Switch(false);
    b.Press(Builder::kK);
    CHECK_EQ(b.entered, 0);
    b.Switch(true);  // and nothing is kept over it
    b.Press(Builder::kK);
    CHECK_EQ(b.entered, 0);
}

TEST(LastPlan_PlaysWithoutSearching) {
    Builder b;
    b.game.CheckPlaysWithoutSearching();
}
