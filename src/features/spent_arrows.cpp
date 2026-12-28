// Where did the arrow go? With a bow or a crossbow in the hands, the arrows of
// its kind that lie around or stick in something nearby have a thin outline.
//
// The weapon itself says what it shoots, so nothing here knows the number of
// any arrow. Those of every kind loaded since the world began are looked for.
#include <algorithm>
#include <vector>

#include "feature.h"
#include "ui_outline.h"

namespace sc {
namespace {

SC_BINDINGS("spent_arrows");
SC_CLASS(LocalPlayer, "TheForest.Utils", "LocalPlayer");
SC_FIELD(PlayerItems, LocalPlayer, "static TheForest.Items.Inventory.PlayerInventory <Inventory>k__BackingField", Obj*);
SC_CLASS(InventoryClass, "TheForest.Items.Inventory", "PlayerInventory");
SC_METHOD(RightHandItem, InventoryClass, "Sons.Inventory.ItemInstance get_RightHandItem()", Obj*(Obj*));
SC_CLASS(ItemInstance, "Sons.Inventory", "ItemInstance");
SC_FIELD(ItemObject, ItemInstance, "UnityEngine.GameObject <ItemObject>k__BackingField", Obj*);
SC_CLASS(Bow, "Sons.Weapon", "BowWeaponController");
SC_CLASS(Crossbow, "Sons.Weapon", "CrossbowWeaponController");
SC_CLASS(Shooter, "Sons.Weapon", "RangedWeaponController");
SC_FIELD(WeaponOf, Shooter, "Sons.Weapon.RangedWeapon _rangedWeapon", Obj*);
SC_CLASS(Weapon, "Sons.Weapon", "RangedWeapon");
SC_FIELD(AmmoOf, Weapon, "Sons.Weapon.RangedWeapon.Ammo _ammo", Obj*);
SC_CLASS(Ammo, "Sons.Weapon", "RangedWeapon.Ammo");
SC_FIELD(AmmoItem, Ammo, "System.Int32 _type", int32_t);
SC_CLASS(PickUp, "Sons.Gameplay", "PickUp");
SC_FIELD(ItemId, PickUp, "System.Int32 _itemId", int32_t);
SC_FIELD(Collected, PickUp, "System.Boolean _isCollected", bool);

constexpr int kMostColliders = 192;
constexpr size_t kPerTick = 24;  // colliders looked at
constexpr size_t kMost = 24;     // arrows outlined
constexpr double kEvery = 0.7;   // s between two looks around

class SpentArrows final : public Feature {
public:
    SpentArrows()
        : Feature({.id = "spent_arrows",
                   .section = "interface",
                   .title = {"Find your arrows", "Найти свои стрелы"},
                   .help = {"With a bow or a crossbow in your hands, arrows that lie around or stick in something nearby "
                            "have a thin outline",
                            "С луком или арбалетом в руках у стрел, которые лежат или торчат поблизости, есть тонкий контур"},
                   .interval = 0.05f,
                   .bindings = &sc_bindings,
                   .needs = {ui::OutlineReady}}) {}

    Option<int> range{this, "range_m", 25, 5, 50, {"How far, metres", "Как далеко, метров"}, 5};

    void Tick(const Frame& frame) override {
        Obj* shooter = InHand();
        if (!shooter) {
            if (busy_ || outlines_.Things()) Stop();
            return;
        }
        Obj* weapon = unity::OrNull(WeaponOf.Get(shooter));
        Obj* ammo = weapon ? AmmoOf.Get(weapon) : nullptr;
        const int32_t kind = ammo ? AmmoItem.Get(ammo) : 0;
        if (kind > 0 && std::find(kinds_.begin(), kinds_.end(), kind) == kinds_.end()) kinds_.push_back(kind);
        if (kinds_.empty()) return;
        if (!busy_) {
            outlines_.Follow();  // one may stick in somebody who runs
            if (frame.now < next_) return;
            next_ = frame.now + kEvery;
            if (!mask_) mask_ = unity::LayerMaskOf({"PickUp"});
            list_ = around_.Sphere(frame.playerPos, static_cast<float>(range), mask_, true);
            at_ = 0;
            found_.clear();
            busy_ = true;
        }
        for (size_t end = std::min(list_.size(), at_ + kPerTick); at_ < end; ++at_) Consider(list_[at_]);
        if (at_ < list_.size()) return;
        busy_ = false;
        outlines_.Only(found_, 4);
        if (!said_ && !found_.empty()) {
            said_ = true;
            LOGI("spent_arrows: %zu of item %d among %zu things within %d m", found_.size(), kinds_.back(), list_.size(),
                 static_cast<int>(range));
        }
    }

    void Reset() override {
        Stop();
        around_ = unity::Overlap(kMostColliders);
        kinds_.clear();
        shooter_.Reset();
        object_ = nullptr;
        said_ = false;
    }

private:
    void Stop() {
        outlines_.Clear();
        found_.clear();
        list_ = {};
        busy_ = false;
        next_ = 0;
    }

    // The way the game itself goes from the hand to what is in it.
    Obj* InHand() {
        Obj* items = PlayerItems.Get();
        Obj* item = unity::Alive(items) ? RightHandItem(items) : nullptr;
        Obj* object = item ? ItemObject.Get(item) : nullptr;  // comes later than the item: it is loaded
        if (!unity::Alive(object)) object = nullptr;
        if (object != object_) {
            object_ = object;
            Obj* found = object ? unity::GetComponentInChildren(object, Bow, true) : nullptr;
            if (object && !found) found = unity::GetComponentInChildren(object, Crossbow, true);
            shooter_.Set(found);
        }
        return unity::OrNull(shooter_.Get());
    }

    void Consider(Obj* collider) {
        if (found_.size() >= kMost || !unity::Alive(collider)) return;
        Obj* pickup = unity::GetComponentInParent(collider, PickUp);
        if (!pickup || Collected.Get(pickup)) return;
        if (std::find(kinds_.begin(), kinds_.end(), ItemId.Get(pickup)) == kinds_.end()) return;
        Obj* object = unity::GameObjectOf(pickup);
        if (std::find(found_.begin(), found_.end(), object) == found_.end()) found_.push_back(object);
    }

    ui::Outlines outlines_{Color{1, 0.86f, 0.5f, 1}, 1.5f};
    unity::Overlap around_{kMostColliders};
    std::span<Obj* const> list_;  // of around_
    size_t at_ = 0;
    std::vector<Obj*> found_;     // for one look around, which takes a few ticks
    std::vector<int32_t> kinds_;
    ManagedRef shooter_;
    Obj* object_ = nullptr;       // only compared
    int32_t mask_ = 0;
    double next_ = 0;
    bool busy_ = false, said_ = false;
};
SC_FEATURE(SpentArrows);

}  // namespace
}  // namespace sc
