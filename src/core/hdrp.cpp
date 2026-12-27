#include "hdrp.h"

#include <vector>

namespace sc::hdrp {
namespace {

SC_BINDINGS("core: hdrp");

SC_CLASS(Light, "UnityEngine", "Light");
SC_METHOD(LiIntensity, Light, "System.Single get_intensity()", float(Obj*));
SC_METHOD(LiSetIntensity, Light, "System.Void set_intensity(System.Single)", void(Obj*, float));
SC_METHOD(LiColor, Light, "UnityEngine.Color get_color()", Color(Obj*));
SC_METHOD(LiSetColor, Light, "System.Void set_color(UnityEngine.Color)", void(Obj*, Color));
SC_METHOD(LiRange, Light, "System.Single get_range()", float(Obj*));
SC_METHOD(LiShadows, Light, "UnityEngine.LightShadows get_shadows()", int32_t(Obj*));

SC_CLASS(HdLight, "UnityEngine.Rendering.HighDefinition", "HDAdditionalLightData");
SC_METHOD(HdSetIntensity, HdLight,
          "System.Void SetIntensity(System.Single, UnityEngine.Rendering.HighDefinition.LightUnit)",
          void(Obj*, float, int32_t));
SC_METHOD(HdSetRange, HdLight, "System.Void SetRange(System.Single)", void(Obj*, float));
SC_METHOD(HdShadows, HdLight, "System.Void EnableShadows(System.Boolean)", void(Obj*, bool));
SC_METHOD(HdDimmer, HdLight, "System.Single get_lightDimmer()", float(Obj*));
SC_METHOD(HdVolumetricDimmer, HdLight, "System.Single get_volumetricDimmer()", float(Obj*));
SC_METHOD(HdSetDimmer, HdLight, "System.Void SetLightDimmer(System.Single, System.Single)", void(Obj*, float, float));
SC_METHOD(HdShadowDimmer, HdLight, "System.Single get_shadowDimmer()", float(Obj*));
SC_METHOD(HdSetShadowDimmer, HdLight, "System.Void set_shadowDimmer(System.Single)", void(Obj*, float));
SC_METHOD(HdFade, HdLight, "System.Void set_fadeDistance(System.Single)", void(Obj*, float));
SC_METHOD(HdVolumetricFade, HdLight, "System.Void set_volumetricFadeDistance(System.Single)", void(Obj*, float));

SC_CLASS(GameObjectExtension, "UnityEngine.Rendering.HighDefinition", "GameObjectExtension");
SC_METHOD(AddHDLight, GameObjectExtension,
          "static UnityEngine.Rendering.HighDefinition.HDAdditionalLightData AddHDLight(UnityEngine.GameObject, "
          "UnityEngine.Rendering.HighDefinition.HDLightTypeAndShape)",
          Obj*(Obj*, int32_t));

SC_CLASS(SunLightManager, "Sons.Atmosphere", "SunLightManager");
SC_METHOD(SunGetLight, SunLightManager, "static UnityEngine.Light GetLight()", Obj*());

SC_CLASS(HdCamera, "UnityEngine.Rendering.HighDefinition", "HDAdditionalCameraData");
SC_FIELD(VolumeLayers, HdCamera, "UnityEngine.LayerMask volumeLayerMask", LayerMask);

SC_CLASS(ScriptableObject, "UnityEngine", "ScriptableObject");
SC_METHOD(CreateInstance, ScriptableObject, "static UnityEngine.ScriptableObject CreateInstance(System.Type)",
          Obj*(Obj*));

SC_CLASS(Volume, "UnityEngine.Rendering", "Volume");
SC_FIELD(VoGlobal, Volume, "System.Boolean m_IsGlobal", bool);
SC_FIELD(VoPriority, Volume, "System.Single priority", float);
SC_FIELD(VoWeight, Volume, "System.Single weight", float);
SC_FIELD(VoProfile, Volume, "UnityEngine.Rendering.VolumeProfile sharedProfile", Obj*);

SC_CLASS(VolumeProfile, "UnityEngine.Rendering", "VolumeProfile");
SC_METHOD(PrAdd, VolumeProfile, "UnityEngine.Rendering.VolumeComponent Add(System.Type, System.Boolean)",
          Obj*(Obj*, Obj*, bool));

SC_CLASS(VolumeParameter, "UnityEngine.Rendering", "VolumeParameter");
SC_FIELD(PaState, VolumeParameter, "System.Boolean m_OverrideState", bool);

SC_CLASS(VolumeManager, "UnityEngine.Rendering", "VolumeManager");
SC_METHOD(ManagerInstance, VolumeManager, "static UnityEngine.Rendering.VolumeManager get_instance()", Obj*());
SC_METHOD(ManagerStack, VolumeManager, "UnityEngine.Rendering.VolumeStack get_stack()", Obj*(Obj*));
SC_CLASS(VolumeStack, "UnityEngine.Rendering", "VolumeStack");
SC_METHOD(StackComponent, VolumeStack, "UnityEngine.Rendering.VolumeComponent GetComponent(System.Type)",
          Obj*(Obj*, Obj*));

SC_ENUM(kNoShadows, "UnityEngine.LightShadows.None", 0);

// Where each class of parameters keeps its value. A handful of classes, so a
// list is faster than a map.
struct ParameterLayout {
    Il2CppClass* cls;
    FieldInfo value;
    int size;
    const char* checked;  // the type the layout was checked against
};
std::vector<ParameterLayout> g_layouts;
int g_layoutsOf = 0;  // the Generation they belong to

}  // namespace

bool Ready(std::string* error) { return sc_bindings.Resolve(error); }

// ---- Lights

Obj* LightData(Obj* light) { return unity::GetComponent(light, HdLight); }
Obj* LightOf(Obj* data) { return unity::GetComponent(data, Light); }
Obj* AddLight(Obj* gameObject, int32_t shape) {
    return unity::Alive(gameObject) ? AddHDLight(gameObject, shape) : nullptr;
}
float Intensity(Obj* light) { return unity::Alive(light) ? LiIntensity(light) : 0; }
void SetIntensity(Obj* light, float value) {
    if (unity::Alive(light)) LiSetIntensity(light, value);
}
Color LightColor(Obj* light) { return unity::Alive(light) ? LiColor(light) : Color{}; }
void SetLightColor(Obj* light, Color color) {
    if (unity::Alive(light)) LiSetColor(light, color);
}
float Range(Obj* light) { return unity::Alive(light) ? LiRange(light) : 0; }
bool CastsShadows(Obj* light) { return unity::Alive(light) && LiShadows(light) != kNoShadows; }

void SetIntensityIn(Obj* data, float value, int32_t unit) {
    if (unity::Alive(data)) HdSetIntensity(data, value, unit);
}
void SetRange(Obj* data, float metres) {
    if (unity::Alive(data)) HdSetRange(data, metres);
}
void SetShadows(Obj* data, bool on) {
    if (unity::Alive(data)) HdShadows(data, on);
}
float Dimmer(Obj* data) { return unity::Alive(data) ? HdDimmer(data) : 0; }
float VolumetricDimmer(Obj* data) { return unity::Alive(data) ? HdVolumetricDimmer(data) : 0; }
void SetDimmers(Obj* data, float light, float volumetric) {
    if (unity::Alive(data)) HdSetDimmer(data, light, volumetric);
}
float ShadowDimmer(Obj* data) { return unity::Alive(data) ? HdShadowDimmer(data) : 0; }
void SetShadowDimmer(Obj* data, float value) {
    if (unity::Alive(data)) HdSetShadowDimmer(data, value);
}
void SetFadeDistance(Obj* data, float metres, float volumetricMetres) {
    if (!unity::Alive(data)) return;
    HdFade(data, metres);
    HdVolumetricFade(data, volumetricMetres);
}
Obj* SunLight() { return unity::OrNull(SunGetLight()); }

// ---- Volume parameters

uint8_t* detail::ValueAddress(Obj* parameter, const char* type, size_t size) {
    const Il2CppApi& api = Il2CppApi::Get();
    Il2CppClass* cls = api.ClassOf(parameter);
    const auto usable = [&](const ParameterLayout& l) {
        return l.cls == cls && l.checked == type && l.size == static_cast<int>(size);
    };
    if (g_layoutsOf != api.Generation()) {
        g_layouts.clear();
        g_layoutsOf = api.Generation();
    }
    for (const ParameterLayout& l : g_layouts)
        if (usable(l)) return reinterpret_cast<uint8_t*>(parameter) + l.value.offset;
    ParameterLayout l{cls, {}, 0, type};
    std::string why;
    if (!api.FindField(cls, "m_Value", type, false, &l.value, &why)) throw std::runtime_error(why);
    l.size = api.ValueSize(l.value.type);
    if (l.size != static_cast<int>(size) || (!type && api.ClassName(l.value.type) == "Single"))
        throw std::runtime_error("volume parameter " + api.ClassName(cls) + " holds a " + api.ClassName(l.value.type));
    g_layouts.push_back(l);
    return reinterpret_cast<uint8_t*>(parameter) + l.value.offset;
}

bool* detail::OverrideState(Obj* parameter) { return PaState.In(parameter); }

Obj* Blended(const ClassRef& component) {
    Obj* manager = ManagerInstance();
    Obj* stack = manager ? ManagerStack(manager) : nullptr;
    return stack ? StackComponent(stack, component.Type()) : nullptr;
}

// ---- Volumes

bool OwnVolume::Create(const char* name, float priority, Obj* camera) {
    Destroy();
    Obj* data = unity::GetComponent(camera, HdCamera);
    const uint32_t mask = data ? static_cast<uint32_t>(VolumeLayers.Get(data).mask) : 1u;
    if (mask == 0) return false;
    int32_t layer = 0;
    while (!(mask & (1u << layer))) ++layer;

    profile_.Set(CreateInstance(VolumeProfile.Type()));
    unity::Keep(profile_.Get());
    Obj* go = object_.Create(name);
    if (!go || !profile_) return false;
    unity::SetLayer(go, layer);  // before the Volume registers itself with it
    Obj* volume = unity::AddComponent(go, Volume);
    if (!volume) return false;
    volume_.Set(volume);
    VoGlobal.Set(volume, true);
    VoPriority.Set(volume, priority);
    VoWeight.Set(volume, 0);
    VoProfile.Set(volume, profile_.Get());
    return true;
}

Obj* OwnVolume::Add(const ClassRef& component) {
    if (!object_) return nullptr;
    Obj* made = PrAdd(profile_.Get(), component.Type(), false);
    unity::Keep(made);
    components_.emplace_back().Set(made);
    return made;
}

void OwnVolume::SetWeight(float weight) {
    if (object_) VoWeight.Set(volume_.Get(), Clamp01(weight));
}

void OwnVolume::Destroy() {
    object_.Destroy();
    for (const ManagedRef& c : components_) unity::Destroy(c.Get());
    components_.clear();
    unity::Destroy(profile_.Get());
    volume_.Reset();
    profile_.Reset();
}

}  // namespace sc::hdrp
