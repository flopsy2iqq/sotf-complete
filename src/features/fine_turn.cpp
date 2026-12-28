// A plan turns finely at first, and fast when one keeps turning it.
//
// The game turns the plan in the hand by 75 degrees in every second the key is
// held. The shortest tap a finger can do is some five degrees, so two racks side
// by side never stand quite straight, and half a turn takes two and a half
// seconds. Here a tap is about one degree; held, the turning gathers way until
// it is faster than the game's.
//
// It is the speed the game keeps in its own operation, for as long as a plan is
// in the hand. Where the plan may stand is not touched.
#include "borrow.h"
#include "build_state.h"
#include "feature.h"

namespace sc {
namespace {

SC_BINDINGS("fine_turn");
SC_CLASS(Place, "TheForest.Player.Actions", "PlayerStructurePlaceAction");
SC_FIELD(InPlacementMode, Place, "System.Boolean <InPlacementMode>k__BackingField", bool);
SC_FIELD(Operation, Place, "TheForest.Player.Actions.PlayerStructurePlaceAction.IPlaceOperation _activePlaceOperation", Obj*);
SC_CLASS(Single, "TheForest.Player.Actions", "PlayerStructurePlaceAction.SinglePlaceOperation");
SC_FIELD(SingleSpeed, Single, "System.Single _rotationSpeed", float);
SC_FIELD(SingleKey, Single, "UnityEngine.InputSystem.InputAction _rotateAction", Obj*);
SC_CLASS(OnTree, "TheForest.Player.Actions", "PlayerStructurePlaceAction.TreeStructurePlaceOperation");
SC_FIELD(TreeSpeed, OnTree, "System.Single _rotationSpeed", float);
SC_FIELD(TreeKey, OnTree, "UnityEngine.InputSystem.InputAction _rotateAction", Obj*);
SC_CLASS(InputAction, "UnityEngine.InputSystem", "InputAction");
SC_METHOD(InProgress, InputAction, "System.Boolean get_inProgress()", bool(Obj*));

constexpr float kFine = 0.25f;     // s the turning stays slow
constexpr float kUsual = 0.75f;    // s after which it is as fast as the game's
constexpr float kFastest = 1.75f;  // s after which it is as fast as it gets

class FineTurn final : public Feature {
public:
    FineTurn()
        : Feature({.id = "fine_turn",
                   .section = "building",
                   .kind = Kind::kLocal,
                   .mode = Mode::kOn,
                   .title = {"Turn plans finely", "Точный поворот чертежа"},
                   .help = {"A tap turns the plan in your hand by about a degree. Keep the key down, and it turns "
                            "faster and faster",
                            "Короткое нажатие поворачивает чертёж в руке примерно на градус. Держите клавишу, и он "
                            "повернётся всё быстрее"},
                   .everyFrame = true,
                   .bindings = &sc_bindings,
                   .needs = {build::StateReady}}) {}

    Option<int> tap{this, "first_percent", 18, 5, 100,
                    {"How fast at first, in percent of the game's speed", "Как быстро сначала, в процентах от скорости игры"}, 1};
    Option<float> most{this, "at_most", 1.8f, 1, 4, {"How many times faster at the end", "Во сколько раз быстрее под конец"}, 0.1f};

    void Tick(const Frame& frame) override {
        Obj* action = build::PlaceAction(frame.now);
        Obj* operation = action && InPlacementMode.Get(action) ? Operation.Get(action) : nullptr;
        const bool single = operation && Single.Is(operation);
        if (operation && !single && !OnTree.Is(operation)) operation = nullptr;
        if (operation != operation_.Get()) {
            Restore();
            operation_.Set(operation);
            single_ = single;
            held_ = 0;
        }
        if (!operation) return;
        Obj* key = single ? SingleKey.Get(operation) : TreeKey.Get(operation);
        held_ = key && InProgress(key) ? held_ + frame.dt : 0;
        const float share = Factor(held_);
        speed_.Update(Speed(operation), [&](float base) { return base * share; }, [&](float v) { SetSpeed(operation, v); });
        if (!said_ && held_ > 0) {
            said_ = true;
            LOGI("fine_turn: %.1f degrees per second at first, %.0f in the game, %.0f at the end", speed_.Base() * share,
                 speed_.Base(), speed_.Base() * most);
        }
    }

    void Reset() override {
        Restore();
        operation_.Reset();
        held_ = 0;
        said_ = false;
        build::ForgetState();
    }

private:
    float Factor(float held) const {
        const float slow = static_cast<float>(tap) / 100;
        if (held <= kUsual) return Lerp(slow, 1.0f, SmoothStep(Clamp01((held - kFine) / (kUsual - kFine))));
        return Lerp(1.0f, static_cast<float>(most), Clamp01((held - kUsual) / (kFastest - kUsual)));
    }
    float Speed(Obj* operation) const { return single_ ? SingleSpeed.Get(operation) : TreeSpeed.Get(operation); }
    void SetSpeed(Obj* operation, float v) const { single_ ? SingleSpeed.Set(operation, v) : TreeSpeed.Set(operation, v); }
    void Restore() {
        if (Obj* old = operation_.Get()) speed_.Restore(Speed(old), [&](float v) { SetSpeed(old, v); });
        speed_.Forget();
    }

    ManagedRef operation_;  // no engine object: it lives as long as the player
    Borrowed<float> speed_;
    float held_ = 0;
    bool single_ = false, said_ = false;
};
SC_FEATURE(FineTurn);

}  // namespace
}  // namespace sc
