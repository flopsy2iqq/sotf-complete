#include "build_items.h"

#include "bind.h"
#include "build_state.h"

namespace sc::build {
namespace {

SC_BINDINGS("building: things");
SC_CLASS(Items, "Sons.Items.Core", "ItemDatabaseManager");
SC_METHOD(ItemById, Items, "static Sons.Items.Core.ItemData ItemById(System.Int32)", Obj*(int32_t));
SC_CLASS(ItemData, "Sons.Items.Core", "ItemData");
SC_FIELD(UiData, ItemData, "ItemUiData _uiData", Obj*);
SC_CLASS(ItemUiData, "", "ItemUiData");
SC_METHOD(ItemTitle, ItemUiData, "System.String GetTitleLocalized()", Obj*(Obj*));
SC_CLASS(LocalPlayer, "TheForest.Utils", "LocalPlayer");
SC_METHOD(PlayersInventory, LocalPlayer, "static TheForest.Items.Inventory.PlayerInventory get_Inventory()", Obj*());
SC_CLASS(InventoryClass, "TheForest.Items.Inventory", "PlayerInventory");
SC_METHOD(AmountOf, InventoryClass, "System.Int32 AmountOf(System.Int32, System.Boolean, System.Boolean)",
          int32_t(Obj*, int32_t, bool, bool));
SC_CLASS(ManagerClass, "Construction", "ConstructionManager");
SC_FIELD(HeldItems, ManagerClass, "Construction.ConstructionManager.ItemManager <Items>k__BackingField", Obj*);
SC_CLASS(ItemManager, "Construction", "ConstructionManager.ItemManager");
SC_METHOD(CarriedInArms, ItemManager, "System.Int32 AmountOfHeldOnly()", int32_t(Obj*));

SC_CLASS(Crafted, "Sons.Crafting.Structures", "ScrewStructureManager");
SC_FIELD(CraftedInstance, Crafted, "static Sons.Crafting.Structures.ScrewStructureManager _instance", Obj*);
SC_FIELD(AllCrafted, Crafted, "System.Collections.Generic.List<Sons.Crafting.Structures.IScrewStructure> _structures",
         Obj*);

SC_CLASS(Holder, "Sons.Inventory", "InWorldLayoutItemGroup");
SC_FIELD(HolderItem, Holder, "System.Int32 _itemId", int32_t);
SC_FIELD(HolderMost, Holder, "System.Int32 _maxAmount", int32_t);
SC_FIELD(HolderStore, Holder, "Sons.Inventory.StructureStorage _storage", Obj*);
SC_CLASS(Store, "Sons.Inventory", "StructureStorage");
SC_FIELD(StoreItems, Store, "Sons.Inventory.ItemInstanceManager _itemInstanceManager", Obj*);
SC_CLASS(Instances, "Sons.Inventory", "ItemInstanceManager");
SC_METHOD(ItemCount, Instances, "System.Int32 GetItemCount(System.Int32)", int32_t(Obj*, int32_t));

}  // namespace

bool ItemsReady(std::string* error) { return StateReady(error) && sc_bindings.Resolve(error); }

std::string ItemName(int32_t id) {
    Obj* item = id > 0 ? unity::OrNull(ItemById(id)) : nullptr;
    Obj* ui = item ? UiData.Get(item) : nullptr;
    return ui ? Il2CppApi::Get().StringText(ItemTitle(ui)) : "";
}

Obj* Inventory() { return unity::OrNull(PlayersInventory()); }

int32_t InBag(Obj* inventory, int32_t id) { return AmountOf(inventory, id, false, false); }
int32_t Carried(Obj* inventory, int32_t id) { return AmountOf(inventory, id, true, false); }

bool ArmsFull(double now) {
    Obj* manager = Manager(now);
    Obj* items = manager ? HeldItems.Get(manager) : nullptr;
    return items && CarriedInArms(items) > 0;
}

std::span<Obj* const> CraftedThings() {
    Obj* manager = unity::OrNull(CraftedInstance.Get());
    Obj* list = manager ? AllCrafted.Get(manager) : nullptr;
    return list ? unity::ListItems(list) : std::span<Obj*>{};
}

const ClassRef& HolderClass() { return Holder; }

int32_t ItemOf(Obj* holder) { return HolderItem.Get(holder); }

bool Read(Obj* holder, Holding* out) {
    Obj* store = unity::OrNull(HolderStore.Get(holder));
    Obj* items = store ? unity::OrNull(StoreItems.Get(store)) : nullptr;
    out->item = HolderItem.Get(holder);
    out->most = HolderMost.Get(holder);
    out->store = store;
    if (!items || out->item <= 0) return false;
    out->count = ItemCount(items, out->item);
    return true;
}

}  // namespace sc::build
