#include "life_world.h"

using namespace sc_test;

namespace {

struct Yard : LifeWorld {
    std::vector<Obj*> colliders;
    std::vector<float> shakes;
    Obj* shake = nullptr;
    bool aiming = false, allowed = true;

    explicit Yard(const std::vector<std::string>& omit = {}) : LifeWorld("log_weight", omit) {
        game.On("UnityEngine.Physics::OverlapSphereNonAlloc", [this](Call& c) {
            const auto out = sc::unity::ArrayItems(c.Arg<Obj*>(2));
            int32_t n = 0;
            for (Obj* o : colliders)
                if (game.Alive(o)) out[static_cast<size_t>(n++)] = o;
            c.Return(n);
        });
        Obj* look = game.NewGameObject("LookObject", {"Sons.Player.CameraShakeController"});
        shake = game.Component(look, "Sons.Player.CameraShakeController");
        game.Set(game.frame.cameraTransform, "parent", game.Component(look, "UnityEngine.Transform"));
        game.On("Sons.Player.CameraShakeController::ApplyBlendedCameraShakeFactor", [this](Call& c) {
            shakes.push_back(c.Arg<float>(0));
            game.Field<float>(shake, "_lastShakeBlendParam") = shakes.back();
        });
        game.On("Sons.Player.CameraShakeController::IsCameraShakeAllowed", [this](Call& c) { c.Return(allowed); });
        game.On("Sons.Input.InputSystem::get_IsRangedWeaponAiming", [this](Call& c) { c.Return(aiming); });
    }

    struct Log {
        Obj *transform, *body;
    };
    Log NewLog(Vec3 at, float mass = 225) {
        Obj* mesh = game.New("UnityEngine.Mesh");
        game.Set(mesh, "bounds", sc::Bounds{{0, 0, 0}, {0.2f, 0.2f, 2.2f}});
        Obj* go = game.NewGameObject("LogPickup", {"UnityEngine.Rigidbody", "UnityEngine.MeshFilter"});
        game.Set(game.Component(go, "UnityEngine.MeshFilter"), "sharedMesh", mesh);
        Obj* trigger = game.NewGameObject("Trigger", {"UnityEngine.CapsuleCollider"});
        game.Set(trigger, "layer", int32_t{28});
        Log log{game.Component(go, "UnityEngine.Transform"), game.Component(go, "UnityEngine.Rigidbody")};
        game.Set(log.body, "mass", mass);
        game.Set(log.transform, "position", at);
        Obj* collider = game.Component(trigger, "UnityEngine.CapsuleCollider");
        game.Set(collider, "attachedRigidbody", log.body);
        colliders.push_back(collider);
        return log;
    }
    // Falls from its height to `floor`, in physics steps of 1/50 s, seen at 60 frames per second.
    void Drop(const Log& log, bool guest, float floor = 0.2f) {
        Vec3 at = game.Get<Vec3>(log.transform, "position");
        game.Set(log.body, "isKinematic", guest);
        float speed = 0, owed = 0;
        for (int i = 0; i < 90; ++i) {
            for (owed += 1.0f / 60; owed >= 0.02f; owed -= 0.02f) {
                speed = at.y > floor ? speed + 9.81f * 0.02f : 0;
                at.y = std::max(at.y - speed * 0.02f, floor);
            }
            game.Set(log.transform, "position", at);
            if (!guest) game.Set(log.body, "velocity", Vec3{0, -speed, 0});
            game.Ticks(1, 1.0f / 60);
        }
    }
};

}  // namespace

TEST(LogWeight_DustWhereALogLands) {
    for (const bool guest : {false, true}) {
        Yard w;
        w.game.frame.role = guest ? sc::Role::kClient : sc::Role::kServer;
        const Yard::Log log = w.NewLog({0, 1.6f, 3});
        w.game.Ticks(30, 1.0f / 60);
        CHECK(w.emitted.empty());
        w.Drop(log, guest);
        CHECK(w.emitted.size() > 8 && w.emitted.size() < 60);
        for (const Emitted& e : w.emitted) CHECK(e.position.y > -0.05f && e.position.y < 0.35f);
    }
}

TEST(LogWeight_NotForSticksShortFallsOrWater) {
    Yard w;
    w.Drop(w.NewLog({0, 1.6f, 3}, 1), false);
    CHECK(w.emitted.empty());
    w.Drop(w.NewLog({0, 0.35f, 3}), false);
    CHECK(w.emitted.empty());
    w.game.On("Sons.Physics.WaterUtilities::IsPointInWaterZone", [](Call& c) { c.Return(true); });
    w.Drop(w.NewLog({0, 1.6f, 3}), false);
    CHECK(w.emitted.empty());
}

TEST(LogWeight_TheCameraIsNudgedAndPutBack) {
    Yard w;
    w.Drop(w.NewLog({0, 1.6f, 1.5f}), false);
    REQUIRE(w.shakes.size() > 3);
    float most = 0;
    for (const float s : w.shakes) most = std::max(most, s);
    CHECK(most > 0.03f && most < 0.25f);
    CHECK_EQ(w.shakes.back(), 0.0f);
    CHECK_EQ(w.shakes.front(), most);  // the landing, then less and less
}

TEST(LogWeight_NoNudgeWhileAimingOrInTheInventoryOrFarAwayOrWhenOff) {
    Yard w;
    w.aiming = true;
    w.Drop(w.NewLog({0, 1.6f, 1.5f}), false);
    w.aiming = false;
    w.allowed = false;
    w.Drop(w.NewLog({0, 1.6f, 1.5f}), false);
    w.allowed = true;
    w.game.frame.inInventory = true;
    w.Drop(w.NewLog({0, 1.6f, 1.5f}), false);
    w.game.frame.inInventory = false;
    w.Drop(w.NewLog({0, 1.6f, 10}), false);
    CHECK(w.shakes.empty());
    for (sc::OptionBase* option : w.Feature().Options())
        if (std::string(option->Key()) == "nudge") option->Set("off");
    w.Drop(w.NewLog({0, 1.6f, 1.5f}), false);
    CHECK(w.shakes.empty());
    for (sc::OptionBase* option : w.Feature().Options()) option->Reset();
}

TEST(LogWeight_AimingEndsANudgeAtOnce) {
    Yard w;
    const Yard::Log log = w.NewLog({0, 1, 1.5f});
    w.game.Ticks(2);
    w.game.Set(log.body, "velocity", Vec3{0, -5, 0});
    w.game.Ticks(2);
    w.game.Set(log.body, "velocity", Vec3{0, 0, 0});
    w.game.Ticks(2);
    REQUIRE(!w.shakes.empty() && w.shakes.back() > 0);
    w.aiming = true;
    w.game.Ticks(1);
    CHECK_EQ(w.shakes.back(), 0.0f);
}

TEST(LogWeight_ATreeThatHitsTheGroundIsFelt) {
    Yard w;
    Obj* go = w.game.NewGameObject("TreeBroken", {"Sons.Gameplay.TreeCutting.FallingTreeTrunkNetworkProxy"});
    Obj* tree = w.game.Component(go, "Sons.Gameplay.TreeCutting.FallingTreeTrunkNetworkProxy");
    const auto child = [&](const char* name, Obj* parent) {
        Obj* made = w.game.NewGameObject(name);
        w.game.Set(w.game.Component(made, "UnityEngine.Transform"), "parent", w.game.Component(parent, "UnityEngine.Transform"));
        return made;
    };
    Obj* section = child("_SectionA_", go);
    Obj* effect = child("FX", child("Stage2", section));
    w.game.Set(effect, "activeInHierarchy", false);
    w.game.Field<Obj*>(tree, "_sectionA") = w.game.Component(section, "UnityEngine.Transform");
    Obj* trigger = w.game.NewGameObject("ActivatorA", {"UnityEngine.CapsuleCollider"});
    w.game.Set(w.game.Component(trigger, "UnityEngine.Transform"), "parent", w.game.Component(section, "UnityEngine.Transform"));
    w.game.Set(trigger, "layer", int32_t{3});
    w.colliders.push_back(w.game.Component(trigger, "UnityEngine.CapsuleCollider"));
    w.game.Ticks(60, 0.02f);
    CHECK(w.shakes.empty());
    w.game.Set(effect, "activeInHierarchy", true);
    w.game.Ticks(60, 0.02f);
    CHECK(w.shakes.size() > 3);
    CHECK_EQ(w.shakes.back(), 0.0f);
    CHECK(w.emitted.empty());  // the game has its own dust there
    w.game.Kill(go);
    w.game.Ticks(20, 0.02f);
    CHECK(w.Status().state == sc::runner::State::kRunning);
}

TEST(LogWeight_LogsThatAreGone) {
    Yard w;
    const Yard::Log log = w.NewLog({0, 1.6f, 3});
    w.game.Ticks(5);
    w.game.Kill(sc::unity::GameObjectOf(log.body));
    w.game.Ticks(60);
    CHECK(w.emitted.empty());
    CHECK(w.Status().state == sc::runner::State::kRunning);
}

TEST(LogWeight_LeavesNothingBehind) {
    Yard w;
    const Yard::Log log = w.NewLog({0, 1.6f, 1.5f});
    w.CheckLeavesNothing([&] {
        w.game.Set(log.transform, "position", Vec3{0, 1.6f, 1.5f});
        w.Drop(log, false);
    });
    CHECK_EQ(w.game.Field<float>(w.shake, "_lastShakeBlendParam"), 0.0f);
}

TEST(LogWeight_StaysOffWithoutTheRigidbodySpeed) {
    Yard w({"UnityEngine.Rigidbody::get_velocity"});
    w.game.Ticks(3);
    CHECK(w.Status().state == sc::runner::State::kUnavailable);
}
