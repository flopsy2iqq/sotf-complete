// A handful at once.
//
// The game takes sticks, stones, leaves and arrows one by one, with a key press
// for each. After the player has taken one, this feature takes the others of
// the same kind that lie within reach of it, one after the other, with the
// game's own function for the key. Whatever that function does in co-op for one
// thing it does here for each, so nobody else needs the mod.
//
// The start is the game's own answer to the key. Looking on is not enough: in a
// creative game the inventory does not count, and things that are gone from the
// ground may have gone for other reasons.
#include "events.h"
#include "feature.h"
#include "guard.h"
#include "unity.h"

#include <vector>

namespace sc {

// Input System's InputAction.CallbackContext: which key, and what it does.
struct KeyPress {
    void* state;
    int32_t action;
};
SC_VALUE_TYPE(KeyPress, "UnityEngine.InputSystem.InputAction.CallbackContext", 16);

namespace {

SC_BINDINGS("handful");
SC_CLASS(LocalPlayer, "TheForest.Utils", "LocalPlayer");
SC_METHOD(PlayersInventory, LocalPlayer, "static TheForest.Items.Inventory.PlayerInventory get_Inventory()", Obj*());
SC_CLASS(Inventory, "TheForest.Items.Inventory", "PlayerInventory");
SC_METHOD(Owns, Inventory, "System.Boolean Owns(System.Int32)", bool(Obj*, int32_t));
SC_METHOD(HasRoomFor, Inventory, "System.Boolean HasRoomFor(System.Int32, System.Int32)", bool(Obj*, int32_t, int32_t));

SC_CLASS(PickUp, "Sons.Gameplay", "PickUp");
SC_FIELD(ItemId, PickUp, "System.Int32 _itemId", int32_t);
SC_FIELD(Collected, PickUp, "System.Boolean _isCollected", bool);
SC_FIELD(Disabled, PickUp, "System.Boolean _forceDisabled", bool);
SC_FIELD(Infinite, PickUp, "System.Boolean _infinite", bool);
SC_FIELD(FullBody, PickUp, "System.Boolean _needsFullBodyInteraction", bool);
SC_FIELD(EquipsItself, PickUp, "System.Boolean _forceAutoEquip", bool);
SC_FIELD(HasSpiders, PickUp, "System.Boolean _spawnSpiders", bool);
SC_FIELD(BeingDestroyed, PickUp, "System.Boolean _isBeingDestroyed", bool);
SC_METHOD(OnTake, PickUp, "System.Void OnTake(UnityEngine.InputSystem.InputAction.CallbackContext)", void(Obj*, KeyPress));
SC_METHOD(Take, PickUp, "System.Void Take()", void(Obj*));
SC_VIRTUAL(CanPlayerGather, PickUp, "System.Boolean CanPlayerGather()", bool(Obj*));
// Food on a fire hangs on the first, on a drying rack or a holder on the other.
SC_CLASS(FireHook, "Sons.Gameplay.Cooking", "CookingSurfaceHookPoint");
SC_CLASS(ItemHook, "Sons.Gameplay", "ItemHookPoint");

constexpr float kBetween = 0.09f;     // seconds from one thing to the next: each keeps its sound
constexpr float kFromPlayer = 2.6f;   // metres; nothing jumps over from farther away
constexpr int kMostColliders = 64;
constexpr int32_t kBackpack = 402;    // without it one thing fits in the hand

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

    bool Resolve(std::string* error) override {
        instance = this;
        taken_.Remove();  // the tests resolve a feature once per game
        return taken_.Place(OnTake, &OnTaken, "the key took a thing, which leaves no trace in a creative game", error);
    }

    void Tick(const Frame& frame) override {
        on_ = true;
        if (left_ <= 0) return;
        Obj* inventory = unity::OrNull(PlayersInventory());
        if (!inventory) left_ = 0;
        else TakeNext(frame, inventory);
    }

    void Reset() override {
        on_ = false;
        left_ = 0;
        around_ = unity::Overlap(kMostColliders);
    }

private:
    static void OnTaken(Obj* self, KeyPress press, const void* method) {
        Handful& me = *instance;
        int32_t item = 0;
        Vec3 at{};
        const bool counts = me.on_ && me.left_ <= 0 && Guarded([&] {
            if (!OneOfMany(self)) return;
            item = ItemId.Get(self);
            at = unity::Position(unity::TransformOf(self));
        });
        me.taken_.Original()(self, press, method);
        if (!counts || !item) return;
        Guarded([&] {
            if (!Gone(self)) return;  // no room for it
            me.item_ = item;
            me.at_ = at;
            me.left_ = me.most;
            me.next_ = 0;
        });
    }

    static bool Gone(Obj* pickup) {
        return !unity::Alive(pickup) || Collected.Get(pickup) || BeingDestroyed.Get(pickup) || !unity::IsActive(pickup);
    }

    // A thing that is simply put away: no log that goes on the shoulder, no
    // tool that jumps into the hand, no crate that never runs out. And none that
    // somebody has put in its place: raw meat over a fire is the same item as
    // the piece beside it that is done.
    static bool OneOfMany(Obj* pickup) {
        return !FullBody.Get(pickup) && !EquipsItself.Get(pickup) && !Infinite.Get(pickup) && !HasSpiders.Get(pickup) &&
               !Disabled.Get(pickup) && !Gone(pickup) && !unity::GetComponentInParent(pickup, FireHook) &&
               !unity::GetComponentInParent(pickup, ItemHook);
    }

    void TakeNext(const Frame& frame, Obj* inventory) {
        if (next_ == 0) next_ = frame.now + kBetween;
        if (frame.now < next_) return;
        next_ = frame.now + kBetween;
        Obj* best = Owns(inventory, kBackpack) && HasRoomFor(inventory, item_, 1) ? Nearest(frame) : nullptr;
        // Take asks nobody; the key does: a cutscene may have begun since.
        if (!best || !CanPlayerGather(best)) {
            left_ = 0;
            return;
        }
        --left_;
        Take(best);
        // It did not go: full, or not ours to take. Trying again would go on for ever.
        if (!Gone(best)) left_ = 0;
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
    static inline Handful* instance = nullptr;
    events::Hook<void(Obj*, KeyPress)> taken_;
    Vec3 at_{};  // where the first one lay
    int32_t item_ = 0, mask_ = 0;
    int left_ = 0;
    double next_ = 0;
    bool on_ = false;
};
SC_FEATURE(Handful);

}  // namespace
}  // namespace sc
