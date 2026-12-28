#include "build_damage.h"

#include <algorithm>
#include <span>
#include <stdexcept>

#include "bind.h"

namespace sc::build {
namespace {

SC_BINDINGS("building: damage");
SC_CLASS(Manager, "Construction", "StructureDestructionManager");
SC_FIELD(ManagerInstance, Manager, "static Construction.StructureDestructionManager _instance", Obj*);
SC_FIELD(DamagedOnes, Manager,
         "System.Collections.Generic.Dictionary<Construction.Structure, Construction.StructureInfo> _structureHealth",
         Obj*);
SC_FIELD(BentOnes, Manager, "System.Collections.Generic.HashSet<Construction.Structure> _distortedStructures", Obj*);
SC_CLASS(StructureInfo, "Construction", "StructureInfo");
SC_FIELD(HealthLeft, StructureInfo, "System.Single <Health>k__BackingField", float);
SC_FIELD(MaxHealth, StructureInfo, "System.Single <MaxHealth>k__BackingField", float);
SC_CLASS(ToolClass, "Sons.Weapon", "RepairToolWeaponController");
SC_CLASS(LocalPlayer, "TheForest.Utils", "LocalPlayer");
SC_FIELD(PlayerItems, LocalPlayer, "static TheForest.Items.Inventory.PlayerInventory <Inventory>k__BackingField", Obj*);
SC_CLASS(InventoryClass, "TheForest.Items.Inventory", "PlayerInventory");
SC_METHOD(RightHandItem, InventoryClass, "Sons.Inventory.ItemInstance get_RightHandItem()", Obj*(Obj*));
SC_CLASS(ItemInstance, "Sons.Inventory", "ItemInstance");
SC_FIELD(ItemObject, ItemInstance, "UnityEngine.GameObject <ItemObject>k__BackingField", Obj*);

// Dictionary<class, class> and HashSet<class> keep their items in an array of
// these; a free place has no key.
struct DictionaryEntry {
    int32_t hash, next;
    Obj *key, *value;
};
struct SetEntry {
    int32_t hash, next;
    Obj* key;
};
struct Places {
    int items = -1, count = -1;
};
Places inDictionary, inSet;

template <class Entry>
std::span<Entry> Entries(Obj* collection, const char* items, const char* count, Places* at) {
    if (!collection) return {};
    const Il2CppApi& api = Il2CppApi::Get();
    if (at->items < 0) {
        std::string why;
        Il2CppClass* cls = api.ClassOf(collection);
        const int i = api.FieldOffset(cls, items, nullptr, &why);
        const int n = api.FieldOffset(cls, count, "System.Int32", &why);
        if (i < 0 || n < 0) throw std::runtime_error("another kind of collection: " + why);
        *at = {i, n};
    }
    const auto* raw = reinterpret_cast<const uint8_t*>(collection);
    Obj* array = *reinterpret_cast<Obj* const*>(raw + at->items);
    const auto n = static_cast<size_t>(std::max(0, *reinterpret_cast<const int32_t*>(raw + at->count)));
    return {reinterpret_cast<Entry*>(api.ArrayData(array)), std::min(n, api.ArrayLength(array))};
}

std::span<DictionaryEntry> Known() {
    Obj* manager = unity::OrNull(ManagerInstance.Get());
    if (!manager) return {};
    return Entries<DictionaryEntry>(DamagedOnes.Get(manager), "_entries", "_count", &inDictionary);
}
Health Of(const DictionaryEntry& e) { return {HealthLeft.Get(e.value), MaxHealth.Get(e.value)}; }

}  // namespace

bool DamageReady(std::string* error) {
    inDictionary = inSet = {};  // the tests make a new game each time
    return unity::Ready(error) && sc_bindings.Resolve(error);
}

// The way the game itself goes from the hand to what is in it.
bool RepairTool::Held() {
    Obj* items = PlayerItems.Get();
    Obj* item = unity::Alive(items) ? RightHandItem(items) : nullptr;
    Obj* object = item ? ItemObject.Get(item) : nullptr;  // comes later than the item: it is loaded
    if (!unity::Alive(object)) object = nullptr;
    if (object != object_) {
        object_ = object;
        is_ = object && unity::GetComponentInChildren(object, ToolClass, true);
    }
    return is_;
}

void EachDamaged(const std::function<void(Obj*, Health)>& visit) {
    for (const DictionaryEntry& e : Known())
        if (e.key && e.value)
            if (const Health h = Of(e); h.Damaged()) visit(e.key, h);
}

void EachBent(const std::function<void(Obj*)>& visit) {
    Obj* manager = unity::OrNull(ManagerInstance.Get());
    if (!manager) return;
    for (const SetEntry& e : Entries<SetEntry>(BentOnes.Get(manager), "_slots", "_lastIndex", &inSet))
        if (e.key) visit(e.key);
}

Health HealthOf(Obj* structure) {
    for (const DictionaryEntry& e : Known())
        if (e.key == structure && e.value) return Of(e);
    return {};
}

}  // namespace sc::build
