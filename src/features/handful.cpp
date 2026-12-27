// A handful at once.
//
// The game takes sticks, stones, leaves and arrows one by one, with a key press
// for each. After the player has taken one, this feature takes the others of
// the same kind that lie within reach of it, one after the other, with the
// game's own function for the key. Whatever that function does in co-op for one
// thing it does here for each, so nobody else needs the mod.
//
// Nothing tells that a thing was taken. But the game names the thing the key
// would take, and the inventory says how many of it the player has: when the
// one is gone and the other has grown, it was the key.
#include "feature.h"
#include "unity.h"

#include <vector>

namespace sc {
namespace {

SC_BINDINGS("handful");
SC_CLASS(LocalPlayer, "TheForest.Utils", "LocalPlayer");
SC_METHOD(PlayersInventory, LocalPlayer, "static TheForest.Items.Inventory.PlayerInventory get_Inventory()", Obj*());
SC_CLASS(Inventory, "TheForest.Items.Inventory", "PlayerInventory");
SC_METHOD(AmountOf, Inventory, "System.Int32 AmountOf(System.Int32, System.Boolean, System.Boolean)",
          int32_t(Obj*, int32_t, bool, bool));
SC_METHOD(HasRoomFor, Inventory, "System.Boolean HasRoomFor(System.Int32, System.Int32)", bool(Obj*, int32_t, int32_t));

SC_CLASS(Grabber, "Sons.Gameplay.Grabber", "Grabber");
SC_METHOD(FocusedItem, Grabber, "static UnityEngine.GameObject get_FocusedItemGO()", Obj*());

SC_CLASS(PickUp, "Sons.Gameplay", "PickUp");
SC_FIELD(ItemId, PickUp, "System.Int32 _itemId", int32_t);
SC_FIELD(Collected, PickUp, "System.Boolean _isCollected", bool);
SC_FIELD(Disabled, PickUp, "System.Boolean _forceDisabled", bool);
SC_FIELD(Infinite, PickUp, "System.Boolean _infinite", bool);
SC_FIELD(FullBody, PickUp, "System.Boolean _needsFullBodyInteraction", bool);
SC_FIELD(EquipsItself, PickUp, "System.Boolean _forceAutoEquip", bool);
SC_FIELD(HasSpiders, PickUp, "System.Boolean _spawnSpiders", bool);
SC_FIELD(BeingDestroyed, PickUp, "System.Boolean _isBeingDestroyed", bool);
SC_METHOD(Take, PickUp, "System.Void Take()", void(Obj*));

constexpr float kBetween = 0.09f;     // seconds from one thing to the next: each keeps its sound
constexpr float kFromPlayer = 2.6f;   // metres; nothing jumps over from farther away
constexpr double kPatience = 0.5;     // seconds the inventory may take to show the first one
constexpr int kMostColliders = 64;

class Handful final : public Feature {
public:
    Handful()
        : Feature({.id = "handful",
                   .section = "world",
                   .kind = Kind::kSelf,
                   .mode = Mode::kOn,
                   .title = {"Take a handful", "Брать горстью"},
                   .help = {"Take one stick, stone or arrow, and the others of its kind lying beside it follow",
                            "Взял одну палку, камень или стрелу - следом соберутся такие же, что лежат рядом"},
                   .interval = 0.03f,
                   .bindings = &sc_bindings}) {}

    Option<float> reach{this, "reach", 1.5f, 0.5f, 3,
                        {"How far around the first one, in metres", "Как далеко вокруг первой, в метрах"}};
    Option<int> most{this, "most", 12, 1, 30, {"How many follow at most", "Сколько соберётся самое большее"}};

    void Tick(const Frame& frame) override {
        Obj* inventory = unity::OrNull(PlayersInventory());
        if (!inventory) return Forget();
        if (left_ > 0) return TakeNext(frame, inventory);

        Obj* focused = unity::OrNull(FocusedItem());
        Obj* pickup = focused ? unity::GetComponentInParent(focused, PickUp) : nullptr;
        if (Obj* before = pickup_.Get(); before != pickup) {
            if (before && Gone(before)) gone_ = frame.now;
            else if (before) had_ = -1;  // only looked away
            pickup_.Reset();
        }
        if (gone_ >= 0) {
            if (AmountOf(inventory, item_, false, false) > had_ && had_ >= 0) {
                gone_ = -1;
                had_ = -1;
                left_ = most;
                next_ = frame.now + kBetween;
                return;
            }
            if (frame.now - gone_ < kPatience && had_ >= 0) return;
            gone_ = -1;
            had_ = -1;
        }
        if (!pickup || pickup_.Get() == pickup) return;
        if (!OneOfMany(pickup)) return;
        pickup_.Set(pickup);
        item_ = ItemId.Get(pickup);
        at_ = unity::Position(unity::TransformOf(pickup));
        had_ = AmountOf(inventory, item_, false, false);
    }

    void Reset() override {
        Forget();
        around_ = unity::Overlap(kMostColliders);
    }

private:
    void Forget() {
        pickup_.Reset();
        left_ = 0;
        had_ = -1;
        gone_ = -1;
    }

    static bool Gone(Obj* pickup) {
        return !unity::Alive(pickup) || Collected.Get(pickup) || BeingDestroyed.Get(pickup) || !unity::IsActive(pickup);
    }

    // A thing that is simply put away: no log that goes on the shoulder, no
    // tool that jumps into the hand, no crate that never runs out.
    static bool OneOfMany(Obj* pickup) {
        return !FullBody.Get(pickup) && !EquipsItself.Get(pickup) && !Infinite.Get(pickup) && !HasSpiders.Get(pickup) &&
               !Disabled.Get(pickup) && !Gone(pickup);
    }

    void TakeNext(const Frame& frame, Obj* inventory) {
        if (frame.now < next_) return;
        next_ = frame.now + kBetween;
        Obj* best = HasRoomFor(inventory, item_, 1) ? Nearest(frame) : nullptr;
        if (!best) return Forget();
        --left_;
        Take(best);
        // It did not go: full, or not ours to take. Trying again would go on for ever.
        if (!Gone(best)) Forget();
    }

    Obj* Nearest(const Frame& frame) {
        if (!mask_) mask_ = unity::LayerMaskOf({"PickUp"});
        Obj* best = nullptr;
        float nearest = reach * reach;
        for (Obj* collider : around_.Sphere(at_, reach, mask_, true)) {
            Obj* pickup = collider ? unity::GetComponentInParent(collider, PickUp) : nullptr;
            if (!pickup || ItemId.Get(pickup) != item_ || !OneOfMany(pickup)) continue;
            const Vec3 at = unity::Position(unity::TransformOf(pickup));
            const float away = SqrDistance(at, at_);
            if (away > nearest || SqrDistance(at, frame.playerPos) > kFromPlayer * kFromPlayer) continue;
            nearest = away;
            best = pickup;
        }
        return best;
    }

    unity::Overlap around_{kMostColliders};
    ManagedRef pickup_;  // what the key would take
    Vec3 at_{};
    int32_t item_ = 0, had_ = -1, mask_ = 0;
    int left_ = 0;
    double gone_ = -1, next_ = 0;
};
SC_FEATURE(Handful);

}  // namespace
}  // namespace sc
