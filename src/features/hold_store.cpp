// Filling and emptying a holder with one hold of the key.
//
// A stick rack takes sticks one by one: forty sticks, forty key presses. Here
// the key that puts one in puts in all of them while it is held, and the key
// that takes one out takes them out.
//
// Every single piece goes the way of a key press: this calls the function the
// game has given to the key, InWorldLayoutItemGroup.AddItem and RemoveItem.
// They look for the thing in the bag, compare the kind of arrow, ask the holder
// for room, and take the piece out of the bag only when it went in; on somebody
// else's server they ask the host. What the game checks before it lets the key
// have the function (that the holder is the one in front of the player, that
// they are not in the middle of something else) is asked here before each piece.
//
// One thing the functions do not wait for: a guest's request is on its way for a
// moment, and the holder still shows the old number. So the next piece only goes
// when the last one can be seen to have arrived. If it does not come, the hold
// is over, whatever the reason was.
#include <algorithm>

#include "build_items.h"
#include "events.h"
#include "feature.h"
#include "guard.h"
#include "handy_keys.h"
#include "unity.h"

namespace sc {

// Input System's InputAction.CallbackContext: which key, and what it does.
// AddItem and RemoveItem take one and do not look into it.
struct KeyPress {
    void* state;
    int32_t action;
};
SC_VALUE_TYPE(KeyPress, "UnityEngine.InputSystem.InputAction.CallbackContext", 16);

namespace {

SC_BINDINGS("hold_store");
SC_CLASS(Holder, "Sons.Inventory", "InWorldLayoutItemGroup");
SC_FIELD(NothingIn, Holder, "System.Boolean _blockAddItemInteraction", bool);
SC_FIELD(NoKeys, Holder, "System.Boolean _disableInteraction", bool);
SC_FIELD(IntoTheHand, Holder, "System.Boolean _forceEquip", bool);
SC_FIELD(AtOnce, Holder, "System.Int32 _transferAmount", int32_t);
SC_FIELD(OffersKeys, Holder, "System.Boolean _uiIsActive", bool);
SC_VIRTUAL(AddItem, Holder, "System.Void AddItem(UnityEngine.InputSystem.InputAction.CallbackContext)",
           void(Obj*, KeyPress));
SC_METHOD(RemoveItem, Holder, "System.Void RemoveItem(UnityEngine.InputSystem.InputAction.CallbackContext)",
          void(Obj*, KeyPress));
SC_METHOD(RefreshKeys, Holder, "System.Void RefreshInteractions(System.Boolean)", void(Obj*, bool));
// The altar for golden armour has rules of its own for what it takes.
SC_OPTIONAL_CLASS(GoldAltar, "Sons.Inventory", "InWorldGoldArmorLayoutItemGroup");

SC_CLASS(LocalPlayer, "TheForest.Utils", "LocalPlayer");
SC_METHOD(InMidAction, LocalPlayer, "static System.Boolean get_IsInMidAction()", bool());
SC_CLASS(InventoryClass, "TheForest.Items.Inventory", "PlayerInventory");
SC_METHOD(Owns, InventoryClass, "System.Boolean Owns(System.Int32)", bool(Obj*, int32_t));
SC_METHOD(HasRoomFor, InventoryClass, "System.Boolean HasRoomFor(System.Int32, System.Int32)",
          bool(Obj*, int32_t, int32_t));

SC_CLASS(Input, "Sons.Input", "InputSystem");
SC_FIELD(InputMap, Input, "static Sons.Input.SonsInputMapping _sonsInputMapping", Obj*);
SC_CLASS(Map, "Sons.Input", "SonsInputMapping");
SC_FIELD(PutKey, Map, "UnityEngine.InputSystem.InputAction m_default_Place", Obj*);
SC_FIELD(TakeKey, Map, "UnityEngine.InputSystem.InputAction m_default_Interact", Obj*);
SC_CLASS(InputAction, "UnityEngine.InputSystem", "InputAction");
SC_METHOD(IsPressed, InputAction, "System.Boolean IsPressed()", bool(Obj*));

constexpr float kHold = 0.45f;    // s: a tap of the game's own is over by then
constexpr float kFirst = 0.13f;   // s from one piece to the next, at first
constexpr float kLast = 0.05f;    // and after a dozen of them
constexpr float kArrive = 1.5f;   // s a piece may be on its way
constexpr int32_t kBackpack = 402;  // without it one thing fits in the hand

class HoldStore final : public Feature {
public:
    HoldStore()
        : Feature({.id = "hold_store",
                   .section = "building",
                   .kind = Kind::kSelf,
                   .mode = Mode::kOn,
                   .title = {"Fill and empty holders in one go", "Складывать и забирать всё разом"},
                   .help = {"Hold the key that puts one thing into a holder, and all you have of its kind goes in. Hold "
                            "the key that takes one out, and they come to you until your bag is full",
                            "Зажмите клавишу, которая кладёт одну вещь в хранилище, и туда уйдёт всё, что у вас есть "
                            "этого вида. Зажмите ту, что берёт одну, и вещи пойдут к вам, пока есть место"},
                   .interval = 0.03f,
                   .bindings = &sc_bindings,
                   .needs = {handy::KeysReady, build::ItemsReady}}) {}

    bool Resolve(std::string* error) override {
        instance = this;
        refreshed_.Remove();  // the tests resolve a feature once per game
        return refreshed_.Place(RefreshKeys, &OnRefreshed,
                                "the only place where a holder says that the keys are its own now", error);
    }

    void Tick(const Frame& frame) override {
        on_ = true;
        Obj* holder = unity::OrNull(holder_.Get());
        const auto [in, out] = KeysDown();
        const bool free = holder && Free(frame, holder);
        // Only a press that began in front of this holder: one still holds E from
        // the thing one has just picked up.
        if (!free) ready_ = false;
        else if (!in && !out) ready_ = true;
        const Way way = !ready_ || in == out ? Way::kNone : in ? Way::kPut : Way::kTake;
        if (way != way_) {
            way_ = way;
            since_ = frame.now;
            waiting_ = over_ = false;
            moved_ = 0;
        }
        if (way_ == Way::kNone || over_ || frame.now - since_ < kHold) return;

        Obj* inventory = build::Inventory();
        build::Holding now;
        if (!inventory || !build::Read(holder, &now)) return;
        if (waiting_) {
            if (!Arrived(now, inventory)) {
                over_ = frame.now >= late_;
                return;
            }
            waiting_ = false;
            ++moved_;
        }
        if (frame.now < next_) return;
        if (!(way_ == Way::kPut ? MayPut(holder, now, inventory) : MayTake(holder, now, inventory))) {
            over_ = true;
            return;
        }
        next_ = frame.now + Lerp(kFirst, kLast, Clamp01(static_cast<float>(moved_) / 12));
        late_ = frame.now + kArrive;
        inHolder_ = now.count;
        inBag_ = build::Carried(inventory, now.item);
        waiting_ = true;
        if (!said_) {
            said_ = true;
            LOGI("hold_store: %s, item %d, %d of %d in the holder", way_ == Way::kPut ? "putting in" : "taking out",
                 now.item, now.count, now.most);
        }
        way_ == Way::kPut ? AddItem(holder, KeyPress{}) : RemoveItem(holder, KeyPress{});
    }

    void Reset() override {
        on_ = false;
        holder_.Reset();
        way_ = Way::kNone;
        ready_ = waiting_ = over_ = said_ = false;
        next_ = late_ = 0;
        moved_ = 0;
    }

private:
    enum class Way { kNone, kPut, kTake };

    // The game shows the keys of a holder, or takes them away.
    static void OnRefreshed(Obj* self, bool enable, const void* method) {
        HoldStore& me = *instance;
        me.refreshed_.Original()(self, enable, method);
        if (!me.on_) return;
        Guarded([&] {
            if (!Holder.Is(self)) return;  // in the tests other functions of this type come by
            if (OffersKeys.Get(self) && !(GoldAltar && GoldAltar.Is(self))) {
                if (me.holder_.Get() == self) return;
                me.holder_.Set(self);
                me.ready_ = false;
            } else if (me.holder_.Get() == self) {
                me.holder_.Reset();
            }
        });
    }

    // The keys belong to the holder, and the player to nothing else.
    static bool Free(const Frame& frame, Obj* holder) {
        return !frame.unseen && !frame.constructing && OffersKeys.Get(holder) && !NoKeys.Get(holder) &&
               unity::IsActive(holder) && !InMidAction() && handy::PlayerActs(frame);
    }

    struct Keys {
        bool in, out;
    };
    static Keys KeysDown() {
        Obj* map = InputMap.Get();
        Obj *put = map ? PutKey.Get(map) : nullptr, *take = map ? TakeKey.Get(map) : nullptr;
        return {put && IsPressed(put), take && IsPressed(take)};
    }

    static bool MayPut(Obj* holder, const build::Holding& now, Obj* inventory) {
        return !NothingIn.Get(holder) && now.count < now.most && build::Carried(inventory, now.item) > 0;
    }
    // RemoveItem lets fall what does not fit into the bag, and a log goes into
    // the arms, with a movement of the body for each.
    static bool MayTake(Obj* holder, const build::Holding& now, Obj* inventory) {
        return now.count > 0 && !IntoTheHand.Get(holder) && Owns(inventory, kBackpack) &&
               HasRoomFor(inventory, now.item, std::clamp(AtOnce.Get(holder), 1, now.count));
    }

    bool Arrived(const build::Holding& now, Obj* inventory) const {
        if (way_ == Way::kPut) return now.count > inHolder_;
        return now.count < inHolder_ && build::Carried(inventory, now.item) > inBag_;
    }

    static inline HoldStore* instance = nullptr;
    events::Hook<void(Obj*, bool)> refreshed_;
    ManagedRef holder_;  // whose keys the game shows
    Way way_ = Way::kNone;
    double since_ = 0, next_ = 0, late_ = 0;
    int32_t inHolder_ = 0, inBag_ = 0;
    int moved_ = 0;
    bool on_ = false, ready_ = false, waiting_ = false, over_ = false, said_ = false;
};
SC_FEATURE(HoldStore);

}  // namespace
}  // namespace sc
