// A thin light line around the piece that would come off, and a warm tint that
// fills it while the key is held.
//
// Nothing here decides anything: it reads what the game has already chosen.
//  - Aiming: the game marks the piece itself, for the key prompt
//    (GenericGrabberTargetProvider of the two actions that take things apart).
//    The line appears when one has stood still on the same piece for a moment,
//    and leaves again after a while, so nothing flickers on a walk along a wall
//    and nothing glows while one just stands there.
//  - Holding: the module or the action is active. The game takes 0.4 s, and the
//    tint needs as long to reach its full strength.
//  - The key is held, but something rests on the piece: the line turns amber.
// The game never lets a supporting piece go, so nothing can fall with it and
// there is nothing more to mark.
#include <algorithm>

#include "build_outline.h"
#include "build_state.h"
#include "feature.h"

namespace sc {
namespace {

SC_BINDINGS("dismantle_outline");
SC_CLASS(Collect, "Construction", "CollectPlacedElementModule");
SC_FIELD(CollectProvider, Collect, "Sons.Gameplay.Grabber.GenericGrabberTargetProvider _grabberTargetProvider", Obj*);
SC_CLASS(Provider, "Sons.Gameplay.Grabber", "GenericGrabberTargetProvider");
SC_FIELD(HasTarget, Provider, "System.Boolean <HasTarget>k__BackingField", bool);
SC_FIELD(FocusedItem, Provider, "UnityEngine.GameObject <FocusedItemGO>k__BackingField", Obj*);
SC_CLASS(Manager, "Construction", "ConstructionManager");
SC_FIELD(CurrentTarget, Manager, "Construction.TargetInfo _currentTarget", Obj*);
SC_CLASS(TargetInfo, "Construction", "TargetInfo");
SC_FIELD(Editing, TargetInfo, "Construction.TargetInfo.Structures <Editing>k__BackingField", Obj*);
SC_FIELD(LookAtPoint, TargetInfo, "UnityEngine.Vector3 _lookAtPoint", Vec3);
SC_CLASS(Structures, "Construction", "TargetInfo.Structures");
SC_FIELD(StructureOf, Structures, "Construction.Structure <Structure>k__BackingField", Obj*);
SC_CLASS(Structure, "Construction", "Structure");
SC_VIRTUAL(TryGetRemoveable, Structure,
           "System.Boolean TryGetRemoveableElement(UnityEngine.Vector3, Construction.StructureElement&)",
           bool(Obj*, Vec3, Obj**));
SC_CLASS(StructureElement, "Construction", "StructureElement");
SC_CLASS(Relocate, "Construction", "PlayerRelocateScrewStructureAction");
SC_FIELD(IsDismantling, Relocate, "System.Boolean _isDismantling", bool);
SC_FIELD(TargetStructure, Relocate, "Sons.Crafting.Structures.IScrewStructure _targetStructure", Obj*);
SC_CLASS(Input, "Construction", "ConstructionInput");
SC_METHOD(DismantleHeld, Input, "static System.Boolean DismantleHeld()", bool());

constexpr float kHoldTime = 0.4f;      // InputAction DismantleElement: Hold, 0.4 s
constexpr float kSteady = 0.25f;       // s on the same piece before the line comes
constexpr float kLingers = 3.0f;       // s it stays while nothing happens
constexpr float kAgain = 0.4f;         // s until a piece without a picture is looked at again
constexpr float kWalking = 1.2f;       // m/s, faster is not aiming
constexpr float kFadeIn = 0.15f, kFadeOut = 0.25f, kGone = 0.12f;  // s
constexpr float kAimWidth = 1.5f, kHoldWidth = 2.5f;               // pixels
constexpr float kTint = 0.22f;
constexpr Color kLight{0.92f, 0.86f, 0.72f, 1};  // like the paper of the book
constexpr Color kAmber{0.95f, 0.45f, 0.12f, 1};

enum class Stage { kNone, kAim, kHold, kBlocked };

class DismantleOutline final : public Feature {
public:
    DismantleOutline()
        : Feature({.id = "dismantle_outline",
                   .section = "building",
                   .kind = Kind::kLocal,
                   .title = {"Outline of the piece you take off", "Контур снимаемой детали"},
                   .help = {"A thin line around the piece that will come off; it fills while the key is held and turns "
                            "amber when something rests on the piece",
                            "Тонкий контур вокруг детали, которая снимется; пока клавиша зажата, он заполняется, а "
                            "если на детали что-то держится, становится янтарным"},
                   .bindings = &sc_bindings,
                   .needs = {build::StateReady, build::OutlineReady}}) {}
    Option<bool> onAim{this,
                       "on_aim",
                       true,
                       {"Already while aiming", "Уже при наведении"}};

    void Tick(const Frame& frame) override {
        if (!said_) {
            LOGI("dismantle_outline: ready, the key is held for %.1f s", kHoldTime);
            said_ = true;
        }
        const float dt = frame.dt;
        const float moved = Distance(frame.cameraPos, lastCamera_);
        lastCamera_ = frame.cameraPos;
        if (dt > 0) speed_ += (std::min(moved / dt, 10.0f) - speed_) * Clamp01(dt * 10);

        Obj* piece = nullptr;
        const Stage stage = frame.inInventory || frame.paused ? Stage::kNone : Now(frame, &piece);
        float line = 0, tint = 0;
        if (stage == Stage::kNone) {
            on_ = 0;
        } else {
            const int32_t id = unity::InstanceId(piece);
            again_ -= dt;
            if (id != id_ || (!ready_ && again_ <= 0)) {
                id_ = id;
                on_ = 0;
                held_ = 0;
                again_ = kAgain;
                // The pictures of a wall's logs are found by their order, which
                // changes once the piece is on its way to the hand.
                ready_ = !(stage == Stage::kHold && build::SharesItsMesh(piece)) && outline_.Set(piece);
                LOGD("dismantle_outline: %s, stage %d, %s", unity::Name(piece).c_str(), static_cast<int>(stage),
                     ready_ ? "outlined" : "no picture of it found");
                shown_ = 0;
            }
            on_ += dt;
            if (ready_) {
                if (stage == Stage::kAim)
                    line = onAim && on_ > kSteady && on_ < kSteady + kLingers && speed_ < kWalking ? kAimWidth : 0;
                else
                    line = kHoldWidth;
            }
            held_ = stage == Stage::kHold ? held_ + dt : 0;
            if (stage == Stage::kHold && ready_) tint = kTint * SmoothStep(held_ / kHoldTime);
            blocked_ += ((stage == Stage::kBlocked ? 1.0f : 0.0f) - blocked_) * Clamp01(dt * 12);
        }
        if (stage == Stage::kNone && held_ > 0) gone_ = true;  // taken, or let go
        if (stage != Stage::kNone) gone_ = false;
        if (stage == Stage::kNone) held_ = 0;

        Move(&shown_, line, kHoldWidth / kFadeIn, kHoldWidth / (gone_ ? kGone : kFadeOut), dt);
        Move(&filled_, tint, 100, kTint / (gone_ ? kGone : kFadeOut), dt);
        if (shown_ <= 0 && filled_ <= 0) {
            if (outline_.Shown()) outline_.Hide();
            if (stage == Stage::kNone) id_ = 0;
            return;
        }
        const float light = build::Brightness(frame);
        Color colour = Lerp(kLight, kAmber, blocked_);
        colour = {colour.r * light, colour.g * light, colour.b * light, 1};
        outline_.Draw(frame.cameraPos, colour, shown_, {colour.r, colour.g, colour.b, filled_});
    }

    void Reset() override {
        outline_.Destroy();
        build::ForgetState();
        id_ = 0;
        again_ = on_ = held_ = shown_ = filled_ = blocked_ = 0;
        ready_ = gone_ = false;
    }

private:
    static void Move(float* value, float to, float up, float down, float dt) {
        *value = to > *value ? std::min(to, *value + up * dt) : std::max(to, *value - down * dt);
    }

    static Stage Now(const Frame& frame, Obj** piece) {
        // The finished things out of the book.
        if (Obj* action = build::RelocateAction(frame.now)) {
            if (Obj* target = unity::OrNull(TargetStructure.Get(action))) {
                *piece = target;
                return IsDismantling.Get(action) ? Stage::kHold : Stage::kAim;
            }
        }
        // Logs, planks, stones.
        Obj* module = build::CollectModule(frame.now);
        if (!module) return Stage::kNone;
        Obj* manager = build::Manager(frame.now);
        if (manager && build::ActiveModule(frame.now) == module) {
            Obj* target = CurrentTarget.Get(manager);
            Obj* editing = target ? Editing.Get(target) : nullptr;
            Obj* structure = editing ? unity::OrNull(StructureOf.Get(editing)) : nullptr;
            Obj* element = nullptr;
            if (!structure || !TryGetRemoveable(structure, LookAtPoint.Get(target), &element)) return Stage::kNone;
            *piece = unity::OrNull(element);
            return *piece ? Stage::kHold : Stage::kNone;
        }
        Obj* provider = CollectProvider.Get(module);
        if (!provider || !HasTarget.Get(provider)) return Stage::kNone;
        Obj* item = unity::OrNull(FocusedItem.Get(provider));
        Obj* element = item ? unity::GetComponent(item, StructureElement) : nullptr;
        if (!element) return Stage::kNone;
        *piece = element;
        if (!DismantleHeld()) return Stage::kAim;
        // Held and nothing happens. The game says why with an icon; here it is
        // enough to see which piece it means.
        Obj* structure = unity::GetComponentInParent(element, Structure);
        Obj* other = nullptr;
        const bool can = structure && TryGetRemoveable(structure, unity::Position(unity::TransformOf(element)), &other);
        return can ? Stage::kAim : Stage::kBlocked;
    }

    build::PieceOutline outline_;
    Vec3 lastCamera_{};
    float speed_ = 0;
    int32_t id_ = 0;
    float again_ = 0, on_ = 0, held_ = 0, shown_ = 0, filled_ = 0, blocked_ = 0;
    bool ready_ = false, gone_ = false, said_ = false;
};
SC_FEATURE(DismantleOutline);

}  // namespace
}  // namespace sc
