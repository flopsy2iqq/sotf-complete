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
// Two things the functions do not do. They do not wait: a guest's request is on
// its way for a moment, and the holder still shows the old number. So the next
// piece only goes when the last one can be seen to have arrived. If it does not
// come, the hold is over, whatever the reason was.
//
// And AddItem does not count. Ammunition goes in by tens, resin by fifties
// (_transferAmount); it asks whether the player has one, puts in ten, and takes
// out of the bag what there is: three rounds become ten. A hold of the key would
// make a habit of it. So while the feature is on, AddItem is given no more to
// move than the player has, whoever calls it, the key itself included. This is
// the player's own bag and their own request to the host, and nobody else's.
//
// Logs and stones are left to the single press: each is a movement of the arms.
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
// The same, for the hook: the holder's own, not an override.
SC_METHOD(AddItemHere, Holder, "System.Void AddItem(UnityEngine.InputSystem.InputAction.CallbackContext)",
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
SC_METHOD(HasInSlot, InventoryClass, "System.Boolean HasInSlot(Sons.Items.Core.EquipmentSlot, System.Int32)",
          bool(Obj*, int32_t, int32_t));
SC_ENUM(kRightHand, "Sons.Items.Core.EquipmentSlot.RightHand", 0);
SC_ENUM(kLeftHand, "Sons.Items.Core.EquipmentSlot.LeftHand", 1);
SC_ENUM(kFeet, "Sons.Items.Core.EquipmentSlot.Feet", 3);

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
constexpr int32_t kLog = 78, kStone = 640;  // carried in the arms

// Lends a holder another number of things to move at once.
class Portion {
public:
    Portion(Obj* holder, int32_t n) : holder_(holder), was_(AtOnce.Get(holder)) { AtOnce.Set(holder_, n); }
    ~Portion() { AtOnce.Set(holder_, was_); }  // on an exception as well
    Portion(const Portion&) = delete;
    Portion& operator=(const Portion&) = delete;

private:
    Obj* holder_;
    int32_t was_;
};

class HoldStore final : public Feature {
public:
    HoldStore()
        : Feature({.id = "hold_store",
                   .section = "building",
                   .kind = Kind::kSelf,
                   .mode = Mode::kOn,
                   .title = {"Fill and empty holders in one go", "Складывать и забирать всё разом"},
                   .help = {"Hold the key that puts one thing into a holder, and all you have of its kind goes in. Hold "
                            "the key that takes one out, and they come to you until your bag is full. Logs and stones still "
                            "go one by one",
                            "Зажмите клавишу, которая кладёт одну вещь в хранилище, и туда уйдёт всё, что у вас есть "
                            "этого вида. Зажмите ту, что берёт одну, и вещи пойдут к вам, пока есть место. Брёвна и "
                            "камни по-прежнему по одному"},
                   .interval = 0.03f,
                   .bindings = &sc_bindings,
                   .needs = {handy::KeysReady, build::ItemsReady}}) {}

    bool Resolve(std::string* error) override {
        instance = this;
        refreshed_.Remove();  // the tests resolve a feature once per game
        added_.Remove();
        return refreshed_.Place(RefreshKeys, &OnRefreshed,
                                "the only place where a holder says that the keys are its own now", error) &&
               added_.Place(AddItemHere, &OnAdd, "the game puts more into a holder than the player has", error);
    }

    void Tick(const Frame& frame) override {
        on_ = true;
        Obj* holder = unity::OrNull(holder_.Get());
        const auto [in, out] = KeysDown();
        if (!in) filled_ = false;  // the press is over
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
        if (!(way_ == Way::kPut ? MayPut(holder, now) : MayTake(holder, now, inventory))) {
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
        if (way_ == Way::kPut) {
            struct Mine {  // also when the game throws
                bool& on;
                explicit Mine(bool& b) : on(b) { on = true; }
                ~Mine() { on = false; }
            } mine(adding_);
            filled_ = true;
            AddItem(holder, KeyPress{});
        } else {
            RemoveItem(holder, KeyPress{});
        }
    }

    void Reset() override {
        on_ = false;
        holder_.Reset();
        way_ = Way::kNone;
        ready_ = waiting_ = over_ = said_ = adding_ = filled_ = false;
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

    // The game puts things in: at the press of its key, which counts when the key
    // goes up, or because this feature asked it to.
    static void OnAdd(Obj* self, KeyPress key, const void* method) {
        HoldStore& me = *instance;
        const auto original = me.added_.Original();
        if (!me.on_) return original(self, key, method);
        // The end of a hold is no press of its own: it would put in one more than
        // the player wanted.
        if (me.filled_ && !me.adding_) return;
        int32_t n = 0;
        if (!Guarded([&] { n = MayMove(self); })) return original(self, key, method);
        if (n <= 0) return;
        const Portion portion(self, n);
        original(self, key, method);
    }

    // As many as AddItem may put in so that PlayerInventory.RemoveItem takes the
    // same number away. What is in the bag goes first, any number of them; if
    // there is none there, one out of the hand or off the feet. A thing that is
    // worn elsewhere would go in and stay on the body.
    static int32_t MayMove(Obj* holder) {
        Obj* inventory = build::Inventory();
        const int32_t item = build::ItemOf(holder);
        if (!inventory) return 0;
        const int32_t there = build::InBag(inventory, item);
        if (there > 0) return std::min(there, AtOnce.Get(holder));
        for (const int32_t slot : {kRightHand, kLeftHand, kFeet})
            if (HasInSlot(inventory, slot, item)) return 1;
        return 0;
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

    static bool InTheArms(int32_t item) { return item == kLog || item == kStone; }
    static bool MayPut(Obj* holder, const build::Holding& now) {
        return !NothingIn.Get(holder) && !InTheArms(now.item) && now.count < now.most && MayMove(holder) > 0;
    }
    // RemoveItem lets fall what does not fit into the bag. Some things always go
    // into the hand, and all of them do without a backpack.
    static bool MayTake(Obj* holder, const build::Holding& now, Obj* inventory) {
        return now.count > 0 && !InTheArms(now.item) && !IntoTheHand.Get(holder) && Owns(inventory, kBackpack) &&
               HasRoomFor(inventory, now.item, std::clamp(AtOnce.Get(holder), 1, now.count));
    }

    bool Arrived(const build::Holding& now, Obj* inventory) const {
        if (way_ == Way::kPut) return now.count > inHolder_;
        return now.count < inHolder_ && build::Carried(inventory, now.item) > inBag_;
    }

    static inline HoldStore* instance = nullptr;
    events::Hook<void(Obj*, bool)> refreshed_;
    events::Hook<void(Obj*, KeyPress)> added_;
    ManagedRef holder_;  // whose keys the game shows
    Way way_ = Way::kNone;
    double since_ = 0, next_ = 0, late_ = 0;
    int32_t inHolder_ = 0, inBag_ = 0;
    int moved_ = 0;
    bool on_ = false, ready_ = false, waiting_ = false, over_ = false, said_ = false;
    bool adding_ = false;  // AddItem is called from here
    bool filled_ = false;  // this press of the key has put something in already
};
SC_FEATURE(HoldStore);

}  // namespace
}  // namespace sc
