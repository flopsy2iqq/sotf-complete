#include "light_look.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace sc {

struct Keyframe {
    float time, value, inTangent, outTangent;
    int32_t weightedMode;
    float inWeight, outWeight;
};
SC_VALUE_TYPE(Keyframe, "UnityEngine.Keyframe", 28);

namespace light {
namespace {

SC_BINDINGS("light: the game's look");

SC_CLASS(Manager, "Sons.PostProcessing", "PostProcessingManager");
SC_FIELD(ManagerInstance, Manager, "static Sons.PostProcessing.PostProcessingManager _instance", Obj*);
SC_FIELD(BaseTarget, Manager, "UnityEngine.Rendering.Volume _volumeTarget", Obj*);
SC_FIELD(ActiveGrade, Manager, "static UnityEngine.GameObject _activeColorGradeObject", Obj*);

SC_CLASS(Volume, "UnityEngine.Rendering", "Volume");
SC_FIELD(OwnProfile, Volume, "UnityEngine.Rendering.VolumeProfile m_InternalProfile", Obj*);
SC_FIELD(SharedProfile, Volume, "UnityEngine.Rendering.VolumeProfile sharedProfile", Obj*);
SC_FIELD(Priority, Volume, "System.Single priority", float);
SC_FIELD(Weight, Volume, "System.Single weight", float);
SC_CLASS(Profile, "UnityEngine.Rendering", "VolumeProfile");
SC_FIELD(Components, Profile,
         "System.Collections.Generic.List<UnityEngine.Rendering.VolumeComponent> components", Obj*);
SC_CLASS(Component, "UnityEngine.Rendering", "VolumeComponent");
SC_FIELD(Active, Component, "System.Boolean active", bool);

SC_CLASS(Exposure, "UnityEngine.Rendering.HighDefinition", "Exposure");
SC_FIELD(LimitMin, Exposure, "UnityEngine.Rendering.AnimationCurveParameter limitMinCurveMap", Obj*);
SC_FIELD(Compensation, Exposure, "UnityEngine.Rendering.FloatParameter compensation", Obj*);
SC_CLASS(Curve, "UnityEngine", "AnimationCurve");
SC_METHOD(NewCurve, Curve,
          "static UnityEngine.AnimationCurve Constant(System.Single, System.Single, System.Single)",
          Obj*(float, float, float));
SC_METHOD(Evaluate, Curve, "System.Single Evaluate(System.Single)", float(Obj*, float));
SC_METHOD(MoveKey, Curve, "System.Int32 MoveKey(System.Int32, UnityEngine.Keyframe)",
          int32_t(Obj*, int32_t, Keyframe));

SC_CLASS(HdLight, "UnityEngine.Rendering.HighDefinition", "HDAdditionalLightData");
SC_METHOD(SetSpecular, HdLight, "System.Void set_affectSpecular(System.Boolean)", void(Obj*, bool));

constexpr float kCurveFrom = -20, kCurveTo = 20;  // metered brightness, EV

// Where a parameter that holds a curve keeps it. hdrp::Value is for values, and
// a curve is an object.
Obj** CurveOf(Obj* parameter) {
    static FieldInfo field;
    static int of = -1;  // the Generation the field belongs to; none yet
    const Il2CppApi& api = Il2CppApi::Get();
    if (of != api.Generation()) {
        std::string why;
        if (!api.FindField(api.ClassOf(parameter), "m_Value", "UnityEngine.AnimationCurve", false, &field, &why))
            throw std::runtime_error(why);
        of = api.Generation();
    }
    // A write to a wrong place in an object ends the game, and not here but at
    // the next look at that object.
    if (field.offset < static_cast<int>(sizeof(void*) * 2)) throw std::runtime_error("the curve has no place");
    return reinterpret_cast<Obj**>(reinterpret_cast<uint8_t*>(parameter) + field.offset);
}

}  // namespace

bool LookReady(std::string* error) { return hdrp::Ready(error) && sc_bindings.Resolve(error); }

Obj* BaseVolume() {
    Obj* manager = unity::OrNull(ManagerInstance.Get());
    return manager ? unity::OrNull(BaseTarget.Get(manager)) : nullptr;
}

Obj* GradeVolume() {
    Obj* grade = unity::OrNull(ActiveGrade.Get());
    return grade && unity::IsActive(grade) ? unity::GetComponent(grade, Volume) : nullptr;
}

Obj* ActiveComponent(Obj* volume, const ClassRef& component) {
    if (!unity::Alive(volume)) return nullptr;
    // The game's menus change the volume's own copy; without one it uses the asset.
    Obj* profile = unity::OrNull(OwnProfile.Get(volume));
    if (!profile) profile = unity::OrNull(SharedProfile.Get(volume));
    if (!profile) return nullptr;
    for (Obj* c : unity::ListItems(Components.Get(profile)))
        if (unity::Alive(c) && component.Is(c)) return Active.Get(c) ? c : nullptr;
    return nullptr;
}

float LightElevation() {
    Obj* sun = hdrp::SunLight();
    return sun ? Elevation(sun) : 0;
}

float Elevation(Obj* light) {
    const Vec3 down = Forward(unity::Rotation(unity::TransformOf(light)));
    return std::asin(std::clamp(-down.y, -1.0f, 1.0f)) * 57.29578f;
}

// ---- GameLook

void GameLook::Update(double now) {
    Obj* base = BaseVolume();
    const int32_t id = unity::InstanceId(base);
    // All of them are children of the base volume and there from the start; the
    // second look is for a scene that was still being built at the first.
    if (id != base_ || now >= again_) {
        base_ = id;
        again_ = now + 30;
        layers_.clear();
        if (!base) return;
        for (Obj* v : unity::GetComponentsInChildren(base, Volume, true)) {
            Layer& l = layers_.emplace_back();
            l.volume.Set(v);
            l.priority = Priority.Get(v);
        }
        std::stable_sort(layers_.begin(), layers_.end(),
                         [](const Layer& a, const Layer& b) { return a.priority < b.priority; });
    }
    for (Layer& l : layers_) {
        Obj* v = l.volume.Get();
        const float weight = unity::Alive(v) ? Clamp01(Weight.Get(v)) : 0;
        l.weight = weight > 0 && unity::Enabled(v) && unity::IsActive(v) ? weight : 0;
    }
}

void GameLook::Reset() {
    layers_.clear();
    base_ = 0;
    again_ = 0;
}

// ---- Leap

bool Leap::Happened(const Frame& frame) {
    const float before = hour_;
    hour_ = frame.hour;
    const float gone = before < 0 ? 0 : std::fabs(frame.hour - before);
    if (std::min(gone, 24 - gone) > 0.2f) until_ = frame.now + 1;
    return frame.now < until_;
}

// ---- ExposureFloor

bool ExposureFloor::Create(const char* name, float priority, Obj* camera) {
    Destroy();
    if (!volume_.Create(name, priority, camera)) return false;
    Obj* exposure = volume_.Add(Exposure);
    Obj* limit = LimitMin.Get(exposure);
    Obj* curve = limit ? NewCurve(kCurveFrom, kCurveTo, game_) : nullptr;
    if (!curve) {
        Destroy();
        return false;
    }
    curve_.Set(curve);
    compensation_.Set(Compensation.Get(exposure));
    Il2CppApi::Get().WriteReference(limit, CurveOf(limit), curve);
    *hdrp::detail::OverrideState(limit) = true;
    // The game's own limit does not depend on the brightness; the middle of the
    // curve stands for all of it.
    game_ = 4;
    if (Obj* base = LimitMin.Get(ActiveComponent(BaseVolume(), Exposure)); base && hdrp::Overridden(base))
        if (Obj* own = *CurveOf(base)) game_ = Evaluate(own, 0);
    return true;
}

void ExposureFloor::Set(float ev, float compensation) {
    if (!volume_) return;
    if (compensation != steps_) {
        steps_ = compensation;
        if (compensation != 0) hdrp::Override(compensation_.Get(), compensation);
        else hdrp::ClearOverride(compensation_.Get());
    }
    volume_.SetWeight(std::fabs(ev - game_) < 0.01f && compensation == 0 ? 0.0f : 1.0f);
    if (std::fabs(ev - ev_) < 0.004f) return;
    ev_ = ev;
    // At full weight HDRP copies the curve; anything between would mix two
    // curves key by key, every frame. So the value moves and not the weight.
    MoveKey(curve_.Get(), 0, Keyframe{kCurveFrom, ev, 0, 0, 0, 0, 0});
    MoveKey(curve_.Get(), 1, Keyframe{kCurveTo, ev, 0, 0, 0, 0, 0});
}

void ExposureFloor::Destroy() {
    volume_.Destroy();
    curve_.Reset();
    compensation_.Reset();
    ev_ = -100;
    steps_ = 0;
}

// ---- EyeLight

void EyeLight::Follow(const Frame& frame, float candela, Color color) {
    constexpr float kBehind = 2.2f, kAbove = 1.4f, kRange = 16;
    const bool on = candela > 0.05f;
    if (!on && !object_) return;
    if (!object_) {
        Obj* made = object_.Create("sotf-complete eye light");
        Obj* data = hdrp::AddLight(made, hdrp::kPoint);
        if (!data) {
            Destroy();
            return;
        }
        data_.Set(data);
        hdrp::SetShadows(data, false);
        hdrp::SetRange(data, kRange);
        hdrp::SetDimmers(data, 1, 0);
        SetSpecular(data, false);
        hdrp::SetLightColor(hdrp::LightOf(data), color);
        candela_ = -1;
        on_ = true;
    }
    if (on != on_) unity::SetActive(object_.Get(), on_ = on);
    if (!on) return;
    unity::SetPosition(object_.Transform(), frame.cameraPos - frame.cameraForward * kBehind + Vec3{0, kAbove, 0});
    if (std::fabs(candela - candela_) > 0.005f * candela) {
        candela_ = candela;
        hdrp::SetIntensityIn(data_.Get(), candela, hdrp::kCandela);
    }
}

void EyeLight::Destroy() {
    object_.Destroy();
    data_.Reset();
    candela_ = -1;
    on_ = true;
}

}  // namespace light
}  // namespace sc
