// The last plan out of the book, back in the hand with one key.
//
// Three racks in a row mean three times the book, the page, the picture. The
// game lets one put up the same plan again while Shift is held, but only right
// away. Here a key brings the last plan back whenever the book could be opened,
// turned the way it was turned before.
//
// It is the book's own way (BlueprintBookController.OnInteractWithLayout): the
// hands are emptied, and PlayerStructurePlaceAction.EnterPlacementMode gets the
// recipe, "not finished, more than one if wanted" and a direction. The direction
// is the one its front has to look; the game gives it one when it moves a
// finished thing. Before all that the game is asked what it asks when the key of
// the book is pressed: whether the player stands, whether the left hand may take
// the book now. Everything from there on, where the plan may stand and what it
// costs, is the game's.
//
// Emptying the hands is not always putting away: a hang glider falls to the
// ground, as does everything else the game marks so, and nearly everything when
// there is no backpack (PlayerInventory.UnequipItemAtSlot). Then the key only
// says that the arms are full.
//
// Which plan was the last is seen while it is in the hand. Moving a finished
// thing and putting down a radio or a target use the same function, but say "not
// more than one": those are nothing the book would give.
#include <cmath>

#include "build_items.h"
#include "build_state.h"
#include "feature.h"
#include "handy_keys.h"

namespace sc {
namespace {

SC_BINDINGS("last_plan");
SC_CLASS(Place, "TheForest.Player.Actions", "PlayerStructurePlaceAction");
SC_FIELD(InPlacementMode, Place, "System.Boolean <InPlacementMode>k__BackingField", bool);
SC_FIELD(MoreThanOne, Place, "System.Boolean <AllowBatchPlace>k__BackingField", bool);
SC_FIELD(Operation, Place, "TheForest.Player.Actions.PlayerStructurePlaceAction.IPlaceOperation _activePlaceOperation", Obj*);
SC_FIELD(PlacedFor, Place, "TheForest.Player.Actions.IOnPlaceStructureReceiver _onPlaceCustomAction", Obj*);
SC_METHOD(Enter, Place,
          "System.Void EnterPlacementMode(Sons.Crafting.Structures.StructureRecipe, System.Boolean, System.Boolean, "
          "UnityEngine.Vector3)",
          void(Obj*, Obj*, bool, bool, Vec3));
SC_CLASS(Single, "TheForest.Player.Actions", "PlayerStructurePlaceAction.SinglePlaceOperation");
SC_FIELD(SingleRecipe, Single, "Sons.Crafting.Structures.StructureRecipe _recipe", Obj*);
SC_FIELD(SingleFinished, Single, "System.Boolean _placeBuilt", bool);
SC_FIELD(SinglePreview, Single, "Sons.Crafting.Structures.StructureCraftingNode <PreviewStructureNode>k__BackingField", Obj*);
SC_CLASS(OnTree, "TheForest.Player.Actions", "PlayerStructurePlaceAction.TreeStructurePlaceOperation");
SC_FIELD(TreeRecipe, OnTree, "Sons.Crafting.Structures.StructureRecipe <Recipe>k__BackingField", Obj*);
SC_FIELD(TreePreview, OnTree, "Sons.Crafting.Structures.StructureCraftingNode <PreviewStructureNode>k__BackingField", Obj*);
SC_CLASS(Several, "TheForest.Player.Actions", "PlayerStructurePlaceAction.MultiplePlaceOperation");
SC_FIELD(SeveralRecipe, Several, "Sons.Crafting.Structures.StructureRecipe <Recipe>k__BackingField", Obj*);

SC_CLASS(LocalPlayer, "TheForest.Utils", "LocalPlayer");
SC_METHOD(Character, LocalPlayer, "static FirstPersonCharacter get_FpCharacter()", Obj*());
SC_METHOD(SpecialActions, LocalPlayer, "static UnityEngine.GameObject get_SpecialActions()", Obj*());
SC_CLASS(CharacterClass, "", "FirstPersonCharacter");
SC_FIELD(OnGround, CharacterClass, "System.Boolean _isGrounded", bool);
SC_CLASS(InventoryClass, "TheForest.Items.Inventory", "PlayerInventory");
SC_FIELD(HandState, InventoryClass, "TheForest.Items.Inventory.PlayerInventory.HandEquipState _currentEquipState", int32_t);
SC_ENUM(kIdle, "TheForest.Items.Inventory.PlayerInventory.HandEquipState.Idle", 2);
SC_METHOD(Owns, InventoryClass, "System.Boolean Owns(System.Int32)", bool(Obj*, int32_t));
SC_METHOD(MayTakeInLeft, InventoryClass, "System.Boolean CanEquipItemInLeftHand(System.Int32)", bool(Obj*, int32_t));
SC_METHOD(EmptyHands, InventoryClass, "System.Void StashHeldItems(System.Boolean, System.Boolean)", void(Obj*, bool, bool));
SC_METHOD(RightHand, InventoryClass, "Sons.Inventory.ItemInstance get_RightHandItem()", Obj*(Obj*));
SC_METHOD(LeftHand, InventoryClass, "Sons.Inventory.ItemInstance get_LeftHandItem()", Obj*(Obj*));
SC_CLASS(Instance, "Sons.Inventory", "ItemInstance");
SC_METHOD(DataOf, Instance, "Sons.Items.Core.ItemData get_Data()", Obj*(Obj*));
SC_CLASS(ItemData, "Sons.Items.Core", "ItemData");
SC_FIELD(ItemId, ItemData, "System.Int32 _id", int32_t);
SC_FIELD(NeverStored, ItemData, "System.Boolean _canNotBeStored", bool);
SC_FIELD(DropsAlways, ItemData, "System.Boolean _alwaysDropOnUnequip", bool);
SC_CLASS(Building, "TheForest.Player.Actions", "PlayerStructureCraftingAction");
SC_FIELD(AtAPlan, Building, "System.Boolean <InBuildMode>k__BackingField", bool);
SC_METHOD(LeavePlan, Building, "System.Void ExitBuildMode()", void(Obj*));

constexpr int32_t kBook = 552;  // the building book: PlayerInventory.ToggleBook asks for this one
constexpr int32_t kBackpack = 402;
constexpr int32_t kStaysWithout = 380;  // the one thing the game puts away without a backpack, too
constexpr float kLook = 0.1f;   // s between two looks at the plan in the hand

class LastPlan final : public Feature {
public:
    LastPlan()
        : Feature({.id = "last_plan",
                   .section = "building",
                   .kind = Kind::kSelf,
                   .mode = Mode::kOn,
                   .title = {"The last plan again", "Прошлый чертёж снова"},
                   .help = {"Press the key, and the plan you last took from the book is back in your hand, turned the "
                            "way you had turned it",
                            "Нажмите клавишу, и чертёж, который вы в последний раз взяли из книги, снова в руке и "
                            "повёрнут так же, как прежде"},
                   .everyFrame = true,
                   .bindings = &sc_bindings,
                   .needs = {handy::KeysReady, build::StateReady, build::ItemsReady}}) {}

    Choice key{this, "key", handy::FreeKey("K"), handy::FreeKeys(), {"The key", "Клавиша"}};
    Option<bool> turn{this, "keep_turn", true, {"Turned as it was before", "Повёрнут как прежде"}};

    void Tick(const Frame& frame) override {
        key_.Read(key);
        Obj* action = build::PlaceAction(frame.now);
        if (!action) return;
        if (InPlacementMode.Get(action)) {
            if (frame.now < look_) return;
            look_ = frame.now + kLook;
            Remember(action);
            return;
        }
        look_ = 0;
        if (key_.Pressed()) TakeAgain(frame, action);
    }

    void Reset() override {
        key_.Forget();
        plan_.Reset();
        facing_ = {};
        look_ = 0;
        build::ForgetState();
    }

private:
    void Remember(Obj* action) {
        Obj* operation = Operation.Get(action);
        if (!operation || PlacedFor.Get(action)) return;
        Obj *recipe = nullptr, *preview = nullptr;
        if (Several.Is(operation)) {
            recipe = SeveralRecipe.Get(operation);
        } else if (!MoreThanOne.Get(action)) {
            return;
        } else if (Single.Is(operation)) {
            if (SingleFinished.Get(operation)) return;
            recipe = SingleRecipe.Get(operation);
            preview = SinglePreview.Get(operation);
        } else if (OnTree.Is(operation)) {
            recipe = TreeRecipe.Get(operation);
            preview = TreePreview.Get(operation);
        }
        if (!unity::Alive(recipe)) return;
        if (plan_.Get() != recipe) {
            plan_.Set(recipe);
            facing_ = {};
        }
        if (!unity::Alive(preview)) return;
        // What the game makes of the direction it is given: it lays it flat and
        // turns the front of the thing there (SinglePlaceOperation.InitPreviewStructure).
        Vec3 ahead = Forward(unity::Rotation(unity::TransformOf(preview)));
        ahead.y = 0;
        if (Length(ahead) > 0.1f) facing_ = Normalized(ahead);
    }

    // Whether something in the hands would end on the ground.
    static bool WouldFall(Obj* inventory) {
        const bool backpack = Owns(inventory, kBackpack);
        for (Obj* held : {RightHand(inventory), LeftHand(inventory)}) {
            Obj* item = held ? unity::OrNull(DataOf(held)) : nullptr;
            if (!item) continue;
            if (DropsAlways.Get(item) || NeverStored.Get(item) || (!backpack && ItemId.Get(item) != kStaysWithout)) return true;
        }
        return false;
    }

    void TakeAgain(const Frame& frame, Obj* action) {
        if (frame.unseen || frame.constructing || !handy::PlayerActs(frame)) return;
        Obj* plan = unity::OrNull(plan_.Get());
        if (!plan) {
            handy::Tell(frame, {"Take a plan from the book first", "Сначала возьмите чертёж из книги"}, 3);
            return;
        }
        Obj* inventory = build::Inventory();
        if (build::ArmsFull(frame.now) || (inventory && WouldFall(inventory))) {
            handy::Tell(frame, {"Your arms are full", "Руки заняты"}, 2);
            return;
        }
        Obj* character = unity::OrNull(Character());
        if (!inventory || !character || !OnGround.Get(character) || HandState.Get(inventory) != kIdle ||
            !Owns(inventory, kBook) || !MayTakeInLeft(inventory, kBook))
            return;
        // The book ends the work on a plan that stands in front of the player, too.
        Obj* actions = unity::OrNull(SpecialActions());
        Obj* building = actions ? unity::GetComponentInChildren(actions, Building, true) : nullptr;
        if (building && AtAPlan.Get(building)) LeavePlan(building);
        // At once, and remembered: so the game does it before a finished thing is
        // moved (EnterRelocateOrDismantleStructureState). It puts back what was in
        // the hands when the plan is gone.
        EmptyHands(inventory, true, true);
        Enter(action, plan, false, true, turn ? facing_ : Vec3{});
        if (!said_) {
            said_ = true;
            LOGI("last_plan: the last plan was taken again, turned to %.2f %.2f; in the hand: %s", facing_.x, facing_.z,
                 InPlacementMode.Get(action) ? "yes" : "no");
        }
    }

    handy::Hotkey key_;
    ManagedRef plan_;
    Vec3 facing_{};
    double look_ = 0;
    bool said_ = false;
};
SC_FEATURE(LastPlan);

}  // namespace
}  // namespace sc
