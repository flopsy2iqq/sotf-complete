// The features for living in a base, in a version of the game that calls
// something they need by another name: they stay off and say so.
#include "handy_hands.h"

using namespace sc_test;

TEST(BaseLife_AGameWithoutTheNames) {
    const std::pair<const char*, const char*> gone[] = {
        {"hold_store", "Sons.Inventory.InWorldLayoutItemGroup::RemoveItem"},
        {"storage_look", "Sons.Inventory.InWorldLayoutItemGroup::_uiIsActive"},
        {"last_plan", "TheForest.Player.Actions.PlayerStructurePlaceAction::EnterPlacementMode"},
        {"fine_turn", "TheForest.Player.Actions.PlayerStructurePlaceAction.SinglePlaceOperation::_rotationSpeed"},
        {"plan_needs", "Sons.Crafting.Structures.StructureCraftingNode::_craftingIngredientLinks"},
        {"repair_info", "Construction.StructureDestructionManager::_structureHealth"},
        {"home_fires", "Construction.CookingFireNew.FuelController::get_DrainRate"},
        {"open_gate", "Construction.DefensiveWallGateInteraction::OnToggleGateAction"},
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
