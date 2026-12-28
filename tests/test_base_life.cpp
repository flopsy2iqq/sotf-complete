// What the features for living in a base have in common.
#include <set>

#include "../src/features/build_text.h"
#include "base_life.h"

using namespace sc_test;

namespace {
SC_BINDINGS("test: base life lines");
SC_CLASS(GameObject, "UnityEngine", "GameObject");
}  // namespace

// Two features with something to say at the same time: never one over the other.
TEST(BaseLife_TwoLinesUnderTheCrosshair) {
    BaseLife b;
    REQUIRE(sc::build::TextReady(nullptr) && sc_bindings.Resolve(nullptr));
    const auto rows = [&] {
        std::multiset<float> found;
        for (Obj* go : sc::unity::FindAll(GameObject, true)) {
            if (sc::unity::Name(go) == "sotf-complete reason" && sc::unity::IsActive(go))
                found.insert(b.game.Get<sc::Vec2>(b.game.Component(go, "UnityEngine.RectTransform"), "anchoredPosition").y);
        }
        return found;
    };
    sc::build::CrosshairText first, second, third(1);
    CHECK(first.Show("one", 1, 5010));
    CHECK(second.Show("two", 1, 5010));
    CHECK(third.Show("three", 1, 5010));
    CHECK(rows() == (std::multiset<float>{-90, -124, -158}));
    first.Show("one", 0, 5010.1);
    second.Show("two", 1, 5010.1);  // it stays where it is read
    third.Show("three", 1, 5010.1);
    CHECK(rows() == (std::multiset<float>{-124, -158}));
    second.Show("two", 0, 5010.2);
    second.Show("two", 1, 5010.3);
    third.Show("three", 1, 5010.3);
    CHECK(rows() == (std::multiset<float>{-90, -158}));
    third.Destroy();
    first.Show("one", 1, 5012);  // the second has not been heard of for a while
    CHECK(rows() == (std::multiset<float>{-90, -90}));
    first.Destroy();
    second.Destroy();
}

// A version of the game that calls something they need by another name: they
// stay off and say so.
TEST(BaseLife_AGameWithoutTheNames) {
    const std::pair<const char*, const char*> gone[] = {
        {"hold_store", "Sons.Inventory.InWorldLayoutItemGroup::RemoveItem"},
        {"storage_look", "Sons.Inventory.InWorldLayoutItemGroup::_uiIsActive"},
        {"last_plan", "TheForest.Player.Actions.PlayerStructurePlaceAction::EnterPlacementMode"},
        {"fine_turn", "TheForest.Player.Actions.PlayerStructurePlaceAction.SinglePlaceOperation::_rotationSpeed"},
        {"plan_needs", "Sons.Crafting.Structures.StructureCraftingNode::_craftingIngredientLinks"},
        {"repair_info", "Construction.StructureDestructionManager::_structureHealth"},
        {"home_fires", "Construction.CookingFireNew.FuelController::get_DrainRate"},
        {"open_gate", "Construction.DefensiveWallGateControl::get_IsOpen"},
    };
    for (const auto& [id, name] : gone) {
        HandyPlayer p({name});
        p.feature = &p.game.Only(id);
        p.game.Ticks(130);
        CHECK_EQ(std::string(id) + (p.State() == sc::runner::State::kUnavailable ? " is off" : " runs"),
                 std::string(id) + " is off");
        CHECK(p.told.empty());
    }
}
