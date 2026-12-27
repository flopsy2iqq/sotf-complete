// While the repair tool is in the hand, the damaged pieces of buildings nearby
// have an outline: amber, or red for those that are about to break.
//
// The game keeps a list of the structures that need repair, and takes a
// structure off it when it is whole again. On somebody else's server only the
// list of the visibly bent ones is known; they are amber then.
#include <algorithm>
#include <vector>

#include "feature.h"
#include "ui_outline.h"

namespace sc {
namespace {

SC_BINDINGS("damaged_structures");
SC_CLASS(Manager, "Construction", "StructureDestructionManager");
SC_FIELD(ManagerInstance, Manager, "static Construction.StructureDestructionManager _instance", Obj*);
SC_FIELD(Damaged, Manager,
         "System.Collections.Generic.Dictionary<Construction.Structure, Construction.StructureInfo> _structureHealth",
         Obj*);
SC_FIELD(Bent, Manager, "System.Collections.Generic.HashSet<Construction.Structure> _distortedStructures", Obj*);
SC_CLASS(StructureInfo, "Construction", "StructureInfo");
SC_FIELD(Health, StructureInfo, "System.Single <Health>k__BackingField", float);
SC_FIELD(MaxHealth, StructureInfo, "System.Single <MaxHealth>k__BackingField", float);
SC_CLASS(RepairTool, "Sons.Weapon", "RepairToolWeaponController");
SC_CLASS(LocalPlayer, "TheForest.Utils", "LocalPlayer");
SC_FIELD(PlayerItems, LocalPlayer, "static TheForest.Items.Inventory.PlayerInventory <Inventory>k__BackingField", Obj*);
SC_CLASS(Inventory, "TheForest.Items.Inventory", "PlayerInventory");
SC_METHOD(RightHandItem, Inventory, "Sons.Inventory.ItemInstance get_RightHandItem()", Obj*(Obj*));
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

constexpr float kBreaking = 0.34f;  // of its health
constexpr size_t kMost = 24;

class DamagedStructures final : public Feature {
public:
    DamagedStructures()
        : Feature({.id = "damaged_structures",
                   .section = "interface",
                   .title = {"Damaged pieces stand out", "Повреждённое видно"},
                   .help = {"With the repair tool in hand, damaged pieces of buildings have an outline; red ones are close to breaking",
                            "С ремонтным инструментом в руках у повреждённых частей построек есть контур; красный: вот-вот сломается"},
                   .interval = 0.1f,
                   .bindings = &sc_bindings,
                   .needs = {ui::OutlineReady}}) {}

    Option<int> range{this, "range_m", 25, 5, 60, {"How far, metres", "Как далеко, метров"}, 5};

    void Tick(const Frame& frame) override {
        if (!Held()) {
            worn_.Clear();
            breaking_.Clear();
            next_ = 0;
            return;
        }
        if (frame.now < next_) return;
        next_ = frame.now + 0.5;
        Obj* manager = ManagerInstance.Get();
        if (!unity::Alive(manager)) return;

        near_.clear();
        for (const DictionaryEntry& e : Entries<DictionaryEntry>(Damaged.Get(manager), "_entries", "_count", &inDictionary_)) {
            if (!e.key || !e.value) continue;
            const float whole = MaxHealth.Get(e.value), left = Health.Get(e.value);
            if (whole > 0 && left < whole) Consider(e.key, frame.playerPos, left < whole * kBreaking);
        }
        for (const SetEntry& e : Entries<SetEntry>(Bent.Get(manager), "_slots", "_lastIndex", &inSet_))
            if (e.key && std::none_of(near_.begin(), near_.end(), [&](const Found& f) { return f.what == e.key; }))
                Consider(e.key, frame.playerPos, false);
        std::sort(near_.begin(), near_.end(), [](const Found& a, const Found& b) { return a.distance < b.distance; });
        if (near_.size() > kMost) near_.resize(kMost);

        std::vector<Obj*> worn, breaking;
        for (const Found& f : near_) (f.breaking ? breaking : worn).push_back(f.what);
        breaking_.Only(breaking, 4);
        worn_.Only(worn, 4);
        if (!said_ && !near_.empty()) {
            said_ = true;
            LOGI("damaged_structures: %zu damaged within %d m, %zu close to breaking; %zu meshes outlined",
                 near_.size(), static_cast<int>(range), breaking.size(), worn_.Meshes() + breaking_.Meshes());
        }
    }

    void Reset() override {
        worn_.Clear();
        breaking_.Clear();
        next_ = 0;
        object_ = nullptr;
        isTool_ = said_ = false;
    }

private:
    struct Found {
        Obj* what;
        float distance;
        bool breaking;
    };

    // The way the game itself goes from the hand to what is in it.
    bool Held() {
        Obj* items = PlayerItems.Get();
        Obj* item = unity::Alive(items) ? RightHandItem(items) : nullptr;
        Obj* object = item ? ItemObject.Get(item) : nullptr;  // comes later than the item: it is loaded
        if (!unity::Alive(object)) object = nullptr;
        if (object != object_) {
            object_ = object;
            isTool_ = object && unity::GetComponentInChildren(object, RepairTool, true);
        }
        return isTool_;
    }

    void Consider(Obj* structure, Vec3 from, bool breaking) {
        if (!unity::Alive(structure)) return;
        const float d = Length(unity::Position(unity::TransformOf(structure)) - from);
        if (d <= static_cast<float>(range)) near_.push_back({structure, d, breaking});
    }

    ui::Outlines worn_{{10, 4, 0.4f, 1}};
    ui::Outlines breaking_{{16, 0.6f, 0.2f, 1}, 2};
    std::vector<Found> near_;
    Places inDictionary_, inSet_;
    double next_ = 0;
    Obj* object_ = nullptr;  // only compared
    bool isTool_ = false, said_ = false;
};

SC_FEATURE(DamagedStructures);

}  // namespace
}  // namespace sc
