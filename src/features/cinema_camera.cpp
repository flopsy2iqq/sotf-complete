#include "cinema_camera.h"

#include <algorithm>

#include "log.h"

namespace sc::cinema {
namespace {

SC_BINDINGS("cinema: camera");

SC_CLASS(LocalPlayer, "TheForest.Utils", "LocalPlayer");
SC_METHOD(CurrentView, LocalPlayer,
          "static TheForest.Items.Inventory.PlayerInventory.PlayerViews get_CurrentView()", int32_t());
SC_ENUM(kViewWorld, "TheForest.Items.Inventory.PlayerInventory.PlayerViews.World", 2);
SC_METHOD(InMidAction, LocalPlayer, "static System.Boolean get_IsInMidAction()", bool());
SC_METHOD(Stats, LocalPlayer, "static PlayerStats get_Stats()", Obj*());
SC_CLASS(PlayerStats, "", "PlayerStats");
SC_METHOD(IsDying, PlayerStats, "System.Boolean IsDying()", bool(Obj*));  // knocked out
SC_METHOD(IsDead, PlayerStats, "System.Boolean IsDead()", bool(Obj*));
SC_METHOD(PlayerObject, LocalPlayer, "static UnityEngine.GameObject get_GameObject()", Obj*());
SC_METHOD(MainCam, LocalPlayer, "static UnityEngine.Camera get_MainCam()", Obj*());
SC_METHOD(MainCamTr, LocalPlayer, "static UnityEngine.Transform get_MainCamTr()", Obj*());
SC_METHOD(CamRotator, LocalPlayer, "static SimpleMouseRotator get_CamRotator()", Obj*());
SC_METHOD(FpCharacter, LocalPlayer, "static FirstPersonCharacter get_FpCharacter()", Obj*());

SC_CLASS(Character, "", "FirstPersonCharacter");
SC_METHOD(SetIsInMidAction, Character, "System.Void SetIsInMidAction(System.Boolean)", void(Obj*, bool));
// (true, false, true) is what the console's freecamera passes: the body stands
// still, and hangs in place when it stood on the ground.
SC_METHOD(LockView, Character, "System.Void LockView(System.Boolean, System.Boolean, System.Boolean)",
          void(Obj*, bool, bool, bool));
SC_METHOD(UnLockView, Character, "System.Void UnLockView()", void(Obj*));

SC_CLASS(Transform, "UnityEngine", "Transform");
SC_METHOD(LocalPosition, Transform, "UnityEngine.Vector3 get_localPosition()", Vec3(Obj*));
SC_METHOD(LocalRotation, Transform, "UnityEngine.Quaternion get_localRotation()", Quat(Obj*));
SC_CLASS(Camera, "UnityEngine", "Camera");
SC_METHOD(SetFieldOfView, Camera, "System.Void set_fieldOfView(System.Single)", void(Obj*, float));
// Drives the field of view to its own value on every frame.
SC_CLASS(FovManager, "Sons.FieldOfView", "FovManager");

SC_CLASS(HDCamera, "UnityEngine.Rendering.HighDefinition", "HDCamera");
SC_METHOD(HDCameraOf, HDCamera,
          "static UnityEngine.Rendering.HighDefinition.HDCamera GetOrCreate(UnityEngine.Camera, System.Int32)",
          Obj*(Obj*, int32_t));
SC_METHOD(ResetHistory, HDCamera, "System.Void Reset()", void(Obj*));

SC_CLASS(Renderer, "UnityEngine", "Renderer");
// Nothing in the game's code uses these two, so nothing fights over the value;
// "enabled" is switched all the time by what the player holds and wears.
SC_ENGINE_ICALL(RenderingOff, "System.Boolean UnityEngine.Renderer::get_forceRenderingOff()", bool(Obj*));
SC_ENGINE_ICALL(SetRenderingOff, "System.Void UnityEngine.Renderer::set_forceRenderingOff(System.Boolean)",
                void(Obj*, bool));

SC_CLASS(UiManager, "Sons.Gui", "UiManager");
SC_FIELD(AllOff, UiManager, "static System.Boolean _allOffUserOverride", bool);
SC_METHOD(SetAllOff, UiManager, "static System.Void SetShowAllOffUserOverride(System.Boolean)", void(bool));

const CameraHold* g_holder = nullptr;

}  // namespace

bool CameraReady(std::string* error) { return sc_bindings.Resolve(error); }

Pose CurrentPose() {
    Pose p;
    if (Obj* t = unity::OrNull(MainCamTr())) {
        p.position = unity::Position(t);
        p.rotation = unity::Rotation(t);
    }
    if (Obj* c = unity::OrNull(MainCam())) p.fov = unity::FieldOfView(c);
    return p;
}

void ForgetHistory(Obj* camera) {
    if (!unity::Alive(camera)) return;
    if (Obj* hd = HDCameraOf(camera, 0)) ResetHistory(hd);
}

bool CameraHold::Take(bool alone, std::string* why) {
    if (Held()) return true;
    Release();
    if (g_holder && g_holder != this && g_holder->Held()) return *why = "the camera is in use", false;
    Obj* transform = unity::OrNull(MainCamTr());
    Obj* camera = unity::OrNull(MainCam());
    Obj* player = unity::OrNull(FpCharacter());
    if (!transform || !camera || !player) return *why = "there is no player", false;
    if (NeededByTheGame() || InMidAction()) return *why = "the player is busy", false;

    camera_.Set(camera);
    transform_.Set(transform);
    player_.Set(player);
    parent_.Set(unity::Parent(transform));
    localPosition_ = LocalPosition(transform);
    localRotation_ = LocalRotation(transform);
    localScale_ = unity::LocalScale(transform);
    fieldOfView_ = unity::FieldOfView(camera);
    taken_ = true;
    placed_ = false;
    g_holder = this;

    busy_ = alone;
    if (busy_) SetIsInMidAction(player, true);
    LockView(player, true, false, true);
    Obj* rotator = unity::OrNull(CamRotator());
    rotator_.Set(rotator);
    rotatorOn_ = rotator && unity::Enabled(rotator);
    if (rotatorOn_) unity::SetEnabled(rotator, false);
    Obj* fov = unity::GetComponentInParent(camera, FovManager);
    if (!fov) fov = unity::GetComponentInChildren(player, FovManager, true);
    fov_.Set(fov);
    fovOn_ = fov && unity::Enabled(fov);
    if (fovOn_) unity::SetEnabled(fov, false);
    // In the scene the camera belongs to: it has to end with that world.
    hook_.Create("sotf-complete camera", parent_.Get());
    unity::SetParent(hook_.Transform(), nullptr);
    unity::EndWithItsScene(hook_.Get());
    unity::SetPose(hook_.Transform(), unity::Position(transform), unity::Rotation(transform));
    unity::SetLocalScale(hook_.Transform(), {1, 1, 1});
    unity::SetParent(transform, hook_.Transform());
    return true;
}

bool CameraHold::NeededByTheGame() {
    if (CurrentView() != kViewWorld) return true;
    Obj* stats = unity::OrNull(Stats());
    return stats && (IsDying(stats) || IsDead(stats));
}

bool CameraHold::Held() const {
    return taken_ && unity::Alive(transform_.Get()) && unity::Alive(camera_.Get()) && unity::Alive(player_.Get());
}

void CameraHold::Place(const Pose& pose, bool cut) {
    if (!Held()) return;
    Obj* transform = transform_.Get();
    // Nothing of the game should move it now, but for the 2 cm of a thing in the
    // hands. If something does, the picture shakes, and this line says why.
    if (placed_) {
        const float off = Distance(unity::Position(transform), last_);
        if (off > 0.05f) LOG_LIMITED(Warn, 3, "camera: something else moved it by %.2f m", off);
    }
    unity::SetPose(hook_.Transform(), pose.position, pose.rotation);
    unity::SetPose(transform, pose.position, pose.rotation);
    SetFieldOfView(camera_.Get(), pose.fov);
    if (cut) ForgetHistory(camera_.Get());
    last_ = pose.position;
    placed_ = true;
}

void CameraHold::Release(bool forAScene) {
    if (g_holder == this) g_holder = nullptr;
    if (!taken_) return;
    taken_ = false;
    Obj* transform = unity::OrNull(transform_.Get());
    Obj* parent = unity::OrNull(parent_.Get());
    if (transform && !parent) unity::SetParent(transform, nullptr);  // not to end with the hook
    if (transform && parent) {
        unity::SetParent(transform, parent, false);
        unity::SetLocalPose(transform, localPosition_, localRotation_);
        // Without the parent it had its size in the world as its own, 0.4: the
        // LookObject it hangs on has that scale. The trigger that finds what
        // "E" can use is a child of the camera and would stay that much smaller.
        unity::SetLocalScale(transform, localScale_);
    }
    if (Obj* camera = unity::OrNull(camera_.Get())) {
        SetFieldOfView(camera, fieldOfView_);
        ForgetHistory(camera);
    }
    if (Obj* fov = unity::OrNull(fov_.Get()); fov && fovOn_) unity::SetEnabled(fov, true);
    if (Obj* rotator = unity::OrNull(rotator_.Get()); rotator && rotatorOn_) unity::SetEnabled(rotator, true);
    if (Obj* player = unity::OrNull(player_.Get()); player && !forAScene) {
        UnLockView(player);
        if (busy_) SetIsInMidAction(player, false);
    }
    hook_.Destroy();
    for (ManagedRef* r : {&camera_, &transform_, &parent_, &player_, &rotator_, &fov_}) r->Reset();
}

void PlayerHide::Update(double now) {
    if (active_ && now < next_) return;
    active_ = true;
    next_ = now + 0.1;
    Obj* player = unity::OrNull(PlayerObject());
    if (!player) return;
    // Only what is switched on: under the player hangs everything they could
    // hold or wear, and each thing asked for the first time needs an object.
    for (Obj* r : unity::GetComponentsInChildren(player, Renderer, false)) {
        if (!unity::Alive(r) || RenderingOff(r)) continue;
        SetRenderingOff(r, true);
        hidden_.push_back(unity::InstanceId(r));
    }
}

void PlayerHide::Restore() {
    active_ = false;
    std::vector<int32_t> list;
    list.swap(hidden_);
    // By id, not from the player: a thing thrown away meanwhile is no longer
    // under the player and would stay invisible.
    for (const int32_t id : list)
        if (Obj* r = unity::OrNull(unity::FromInstanceId(id))) SetRenderingOff(r, false);
}

void HudHide::Hide() {
    if (active_ || AllOff.Get()) return;
    SetAllOff(true);
    active_ = true;
}

void HudHide::Restore() {
    if (active_) SetAllOff(false);
    active_ = false;
}

}  // namespace sc::cinema
