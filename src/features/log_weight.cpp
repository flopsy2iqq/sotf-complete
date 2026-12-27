// A log or plank that falls to the ground raises dust and chips, and a heavy
// landing close by is felt as a slight nudge of the camera.
//
// Only the player who runs the physics gets collision events, a guest does not.
// So nothing waits for an event: the heavy pickups around the player are looked
// at, and a fall that ends suddenly is a landing. That works alone, on the host
// and as a guest. A falling tree already throws dust and splinters when a piece
// of its trunk breaks on the ground; that effect being switched on is the sign
// for the camera, and nothing is added to it.
//
// The nudge goes through the game's own camera shake (the one a glider ride
// uses): it is blended in by a factor, and the game puts the camera back.
#include "life_fx.h"

#include <unordered_set>
#include <vector>

namespace sc {
namespace {

SC_BINDINGS("log_weight");
SC_CLASS(Collider, "UnityEngine", "Collider");
SC_METHOD(AttachedBody, Collider, "UnityEngine.Rigidbody get_attachedRigidbody()", Obj*(Obj*));
SC_CLASS(Rigidbody, "UnityEngine", "Rigidbody");
SC_METHOD(Mass, Rigidbody, "System.Single get_mass()", float(Obj*));
SC_METHOD(IsKinematic, Rigidbody, "System.Boolean get_isKinematic()", bool(Obj*));
SC_METHOD(Velocity, Rigidbody, "UnityEngine.Vector3 get_velocity()", Vec3(Obj*));

SC_CLASS(FallingTree, "Sons.Gameplay.TreeCutting", "FallingTreeTrunkNetworkProxy");
SC_FIELD(SectionA, FallingTree, "UnityEngine.Transform _sectionA", Obj*);
SC_FIELD(SectionB, FallingTree, "UnityEngine.Transform _sectionB", Obj*);
SC_FIELD(SectionC, FallingTree, "UnityEngine.Transform _sectionC", Obj*);
SC_FIELD(SectionD, FallingTree, "UnityEngine.Transform _sectionD", Obj*);

SC_CLASS(Shake, "Sons.Player", "CameraShakeController");
SC_METHOD(ShakeAllowed, Shake, "static System.Boolean IsCameraShakeAllowed()", bool());
SC_METHOD(SetShake, Shake, "System.Void ApplyBlendedCameraShakeFactor(System.Single)", void(Obj*, float));
SC_FIELD(ShakeNow, Shake, "System.Single _lastShakeBlendParam", float);
SC_CLASS(Input, "Sons.Input", "InputSystem");
SC_METHOD(IsAiming, Input, "static System.Boolean get_IsRangedWeaponAiming()", bool());

constexpr float kLookEvery = 0.25f, kLookRadius = 12;  // seconds, metres
constexpr float kForget = 18;       // metres
constexpr float kHeavy = 60;        // kg: a log or plank has 225, a stick 1
constexpr size_t kMostLoads = 32;
constexpr int32_t kMostColliders = 96;
constexpr float kFastEnough = 2.2f;  // m/s, a fall of a quarter of a metre
constexpr float kNudgeSeconds = 0.32f;
constexpr float kLogReach = 8, kTreeReach = 18;  // metres in which a landing is felt

class LogWeight final : public Feature {
public:
    LogWeight()
        : Feature({.id = "log_weight",
                   .section = "particles",
                   .title = {"Heavy logs", "Тяжёлые брёвна"},
                   .help = {"A log that hits the ground raises dust, and a log or tree that lands near you is felt",
                            "Упавшее бревно поднимает пыль, а удар бревна или дерева рядом с вами ощущается"},
                   .bindings = &sc_bindings,
                   .needs = {life::Ready}}) {}

    Option<float> amount{this, "amount", 1, 0.25f, 2.5f, {"How much dust", "Сколько пыли"}, 0.25f};
    Option<bool> nudge{this, "nudge", true, {"Nudge the camera", "Толчок камеры"}};
    Option<float> nudgeStrength{this, "nudge_strength", 0.5f, 0.1f, 1,
                                {"Strength of the nudge", "Сила толчка"}, 0.1f};

    void Tick(const Frame& frame) override {
        dust_.WarmUp(frame);
        if (frame.now >= lookAt_) {
            lookAt_ = frame.now + kLookEvery;
            Look(frame);
        }
        for (size_t i = 0; i < loads_.size();) {
            if (Watch(loads_[i], frame)) {
                ++i;
                continue;
            }
            loads_[i] = std::move(loads_.back());
            loads_.pop_back();
        }
        for (size_t i = 0; i < trees_.size();) {
            if (Watch(trees_[i], frame)) {
                ++i;
                continue;
            }
            trees_[i] = std::move(trees_.back());
            trees_.pop_back();
        }
        MoveCamera(frame);
    }

    void Reset() override {
        StopNudge();
        loads_.clear();
        trees_.clear();
        seen_.clear();
        around_ = unity::Overlap(kMostColliders);
        lookAt_ = forgetAt_ = -1e9;
        dust_.Destroy();
    }

private:
    struct Load {
        ManagedRef body, transform;
        int32_t id = 0;
        // The last heights, for a body whose speed the physics does not know.
        float height[4]{};
        double at[4]{};
        int known = 0;
        float peak = 0;  // the fastest it has fallen in this fall
    };
    struct Tree {
        ManagedRef tree;
        int32_t id = 0;
        ManagedRef effect[4];
        bool down[4]{true, true, true, true};
    };

    // Which of the things around the player are worth watching.
    void Look(const Frame& frame) {
        if (!loadMask_) {
            // The one that is asked for comes last: a name that is missing throws.
            treeMask_ = unity::LayerMaskOf({"BasicTrigger"});
            loadMask_ = unity::LayerMaskOf({"PickUp"});
        }
        if (frame.now >= forgetAt_) {  // pickups are used again, and the set must not grow
            forgetAt_ = frame.now + 10;
            seen_.clear();
        }
        for (Obj* collider : around_.Sphere(frame.playerPos, kLookRadius, loadMask_ | treeMask_, true)) {
            if (!collider || !seen_.insert(unity::InstanceId(collider)).second) continue;
            if ((1 << unity::Layer(collider)) & treeMask_) TakeTree(collider);
            else TakeLoad(collider);
        }
    }

    void TakeLoad(Obj* collider) {
        Obj* body = AttachedBody(collider);
        if (!unity::Alive(body) || loads_.size() >= kMostLoads || Mass(body) < kHeavy) return;
        const int32_t id = unity::InstanceId(body);
        for (const Load& load : loads_)
            if (load.id == id) return;
        Load load;
        load.body.Set(body);
        load.transform.Set(unity::TransformOf(body));
        load.id = id;
        loads_.push_back(std::move(load));
    }

    void TakeTree(Obj* collider) {
        Obj* found = unity::GetComponentInParent(collider, FallingTree);
        if (!found) return;
        const int32_t id = unity::InstanceId(found);
        for (const Tree& tree : trees_)
            if (tree.id == id) return;
        Tree tree;
        tree.tree.Set(found);
        tree.id = id;
        Obj* const sections[] = {SectionA.Get(found), SectionB.Get(found), SectionC.Get(found), SectionD.Get(found)};
        for (int i = 0; i < 4; ++i) {
            Obj* effect = unity::Alive(sections[i]) ? unity::FindChild(sections[i], "Stage2/FX") : nullptr;
            if (!effect) continue;
            tree.effect[i].Set(effect);
            tree.down[i] = unity::IsActive(effect);  // it lay there before
        }
        trees_.push_back(std::move(tree));
    }

    // False when it is gone or far away.
    bool Watch(Load& load, const Frame& frame) {
        Obj* body = load.body.Get();
        Obj* transform = load.transform.Get();
        if (!unity::Alive(body) || !unity::Alive(transform)) return false;
        const Vec3 at = unity::Position(transform);
        if (SqrDistance(at, frame.playerPos) > kForget * kForget) return false;
        if (frame.gameDt <= 0) return true;

        const float down = IsKinematic(body) ? DownFromHeights(load, at.y, frame) : -Velocity(body).y;
        if (down > 40) load.peak = 0;  // moved, not fallen
        else load.peak = std::max(load.peak, down);
        if (load.peak < kFastEnough) {
            if (down < 0.5f) load.peak = 0;
            return true;
        }
        if (down > 0.4f * load.peak) return true;
        const float speed = load.peak;
        load.peak = 0;
        if (unity::IsActive(body)) Land(body, at, speed, frame);
        return true;
    }

    // A guest gets the positions from the host. Over a tenth of a second,
    // because they change in steps.
    static float DownFromHeights(Load& load, float height, const Frame& frame) {
        if (!load.known || frame.now - load.at[0] >= 0.03) {
            for (int i = 3; i > 0; --i) load.height[i] = load.height[i - 1], load.at[i] = load.at[i - 1];
            load.height[0] = height;
            load.at[0] = frame.now;
            load.known = std::min(load.known + 1, 4);
        }
        const int last = load.known - 1;
        const double time = frame.now - load.at[last];
        return time > 0.05 ? (load.height[last] - height) / static_cast<float>(time) : load.peak;
    }

    void Land(Obj* body, Vec3 at, float speed, const Frame& frame) {
        const float force = std::clamp(speed / 5, 0.3f, 1.4f);  // 5 m/s: dropped from the shoulder
        Nudge(0.3f * force * Clamp01(1 - Distance(at, frame.playerPos) / kLogReach), frame);
        life::Box box;
        if (!life::BoxOf(body, &box) || life::InWater(box.center)) return;
        dust_.Burst(box, force * amount, true, false, frame);
        if (!told_) LOGI("log_weight: first landing seen, at %.1f m/s", speed);
        told_ = true;
    }

    bool Watch(Tree& tree, const Frame& frame) {
        if (!unity::Alive(tree.tree.Get())) return false;
        for (int i = 0; i < 4; ++i) {
            if (tree.down[i]) continue;
            Obj* effect = tree.effect[i].Get();
            if (!unity::Alive(effect)) {
                tree.down[i] = true;
                continue;
            }
            if (!unity::IsActive(effect)) continue;
            tree.down[i] = true;
            Nudge(0.6f * Clamp01(1 - Distance(unity::Position(effect), frame.playerPos) / kTreeReach), frame);
        }
        return true;
    }

    // ---- The camera

    static bool MayNudge(const Frame& frame) {
        return !frame.paused && !frame.inInventory && !frame.constructing && ShakeAllowed() && !IsAiming();
    }

    void Nudge(float strength, const Frame& frame) {
        strength *= nudgeStrength;
        if (!nudge || strength < 0.01f || !MayNudge(frame)) return;
        if (!unity::Alive(shake_.Get())) shake_.Set(unity::GetComponentInParent(frame.cameraTransform, Shake));
        if (!shake_) return;
        const float left = 1 - Age(frame);
        if (strength <= nudged_ * left * left) return;  // in the middle of a stronger one
        nudged_ = strength;
        nudgedAt_ = frame.now;
    }

    float Age(const Frame& frame) const {
        return Clamp01(static_cast<float>(frame.now - nudgedAt_) / kNudgeSeconds);
    }

    void MoveCamera(const Frame& frame) {
        if (nudged_ <= 0) return;
        Obj* shake = shake_.Get();
        const float left = 1 - Age(frame), more = nudged_ * left * left;
        if (more < 0.002f || !unity::Alive(shake) || !MayNudge(frame)) {
            StopNudge();
            return;
        }
        factor_.Update(
            ShakeNow.Get(shake), [&](float base) { return Clamp01(std::max(base, 0.0f) + more); },
            [&](float value) { SetShake(shake, value); });
    }

    void StopNudge() {
        Obj* shake = shake_.Get();
        if (unity::Alive(shake))
            factor_.Restore(ShakeNow.Get(shake), [&](float value) { SetShake(shake, std::max(value, 0.0f)); });
        factor_.Forget();
        shake_.Reset();
        nudged_ = 0;
    }

    double lookAt_ = -1e9, forgetAt_ = -1e9;
    unity::Overlap around_{kMostColliders};
    std::unordered_set<int32_t> seen_;  // colliders that were looked at
    std::vector<Load> loads_;
    std::vector<Tree> trees_;
    int32_t loadMask_ = 0, treeMask_ = 0;
    life::Dust dust_;
    ManagedRef shake_;
    Borrowed<float> factor_;
    float nudged_ = 0;
    double nudgedAt_ = -1e9;
    bool told_ = false;
};

SC_FEATURE(LogWeight);

}  // namespace
}  // namespace sc
