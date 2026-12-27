#pragma once
// Lights and volumes of the High Definition Render Pipeline 14.
//
// Volumes. HDRP blends all active Volume components into one "stack" per
// camera: for each parameter, the volumes that override it are applied in the
// order of their priority, each with its weight. So the mod changes the look of
// the game without touching the game's own volumes: it adds one of its own.
//
//     hdrp::OwnVolume volume_;
//     SC_CLASS(Fog, "UnityEngine.Rendering.HighDefinition", "Fog");
//     SC_FIELD(FogDistance, Fog, "UnityEngine.Rendering.MinFloatParameter meanFreePath", Obj*);
//     ...
//     if (!volume_) volume_.Create("indoor fog", 100, frame.camera);
//     Obj* fog = volume_.Add(Fog);                         // once, keep it with the volume
//     hdrp::Override(FogDistance.Get(fog), 120.0f);        // T must be the parameter's own type
//     volume_.SetWeight(t);                                // 0..1: how much of it applies
//     ...
//     volume_.Destroy();                                   // in Reset
//
// Override writes m_Value and m_OverrideState, as VolumeParameter<T>.Override
// does; the clamping of a ClampedFloatParameter happens only in its property,
// so keep to its range yourself.
#include <string>
#include <vector>

#include "unity.h"

namespace sc::hdrp {

bool Ready(std::string* error);  // for FeatureInfo::needs

// ---- Lights. `light` is a UnityEngine.Light, `data` its HDAdditionalLightData.

Obj* LightData(Obj* light);  // GetComponent: keep the result
Obj* LightOf(Obj* data);

SC_ENUM(kPoint, "UnityEngine.Rendering.HighDefinition.HDLightTypeAndShape.Point", 0);
SC_ENUM(kConeSpot, "UnityEngine.Rendering.HighDefinition.HDLightTypeAndShape.ConeSpot", 3);
SC_ENUM(kTube, "UnityEngine.Rendering.HighDefinition.HDLightTypeAndShape.TubeArea", 6);
SC_ENUM(kLumen, "UnityEngine.Rendering.HighDefinition.LightUnit.Lumen", 0);
SC_ENUM(kCandela, "UnityEngine.Rendering.HighDefinition.LightUnit.Candela", 1);
SC_ENUM(kLux, "UnityEngine.Rendering.HighDefinition.LightUnit.Lux", 2);

// Makes a light on a GameObject of the mod's own; returns its data.
Obj* AddLight(Obj* gameObject, int32_t shape);

// The value the renderer uses. The game's flicker and dimming scripts write
// it, HDAdditionalLightData.intensity writes it too.
float Intensity(Obj* light);
void SetIntensity(Obj* light, float value);
Color LightColor(Obj* light);
void SetLightColor(Obj* light, Color color);
float Range(Obj* light);
bool CastsShadows(Obj* light);

void SetIntensityIn(Obj* data, float value, int32_t unit);  // converts from lumen, candela...
void SetRange(Obj* data, float metres);
void SetShadows(Obj* data, bool on);
// Factors on top of the intensity, 0..16: for the light itself and for what it
// does in volumetric fog. The game leaves them alone more often than intensity.
float Dimmer(Obj* data);
float VolumetricDimmer(Obj* data);
void SetDimmers(Obj* data, float light, float volumetric);
float ShadowDimmer(Obj* data);
void SetShadowDimmer(Obj* data, float value);
void SetFadeDistance(Obj* data, float metres, float volumetricMetres);
Obj* SunLight();  // the UnityEngine.Light that is the sun or the moon now; nullptr outside a world

// ---- Volume parameters

namespace detail {
uint8_t* ValueAddress(Obj* parameter, const char* type, size_t size);
bool* OverrideState(Obj* parameter);
template <class T>
constexpr const char* ParameterType() {
    if constexpr (std::is_same_v<T, bool>) return "System.Boolean";
    else if constexpr (std::is_same_v<T, float>) return "System.Single";
    else if constexpr (std::is_same_v<T, int32_t>) return nullptr;  // an int or an enum
    else {
        static_assert(!ValueTypeName<T>::value.empty(), "not a type of a volume parameter");
        return ValueTypeName<T>::value.data();
    }
}
}  // namespace detail

// T is float, bool, int32_t (also for an enum), Color, Vec2, Vec3 or Vec4.
// Throws when the parameter holds another type; nullptr is ignored.
template <class T>
void Override(Obj* parameter, T value) {
    if (!parameter) return;
    *reinterpret_cast<T*>(detail::ValueAddress(parameter, detail::ParameterType<T>(), sizeof(T))) = value;
    *detail::OverrideState(parameter) = true;
}
template <class T>
T Value(Obj* parameter) {
    if (!parameter) return T{};
    return *reinterpret_cast<const T*>(detail::ValueAddress(parameter, detail::ParameterType<T>(), sizeof(T)));
}
inline bool Overridden(Obj* parameter) { return parameter && *detail::OverrideState(parameter); }
inline void ClearOverride(Obj* parameter) {
    if (parameter) *detail::OverrideState(parameter) = false;
}

// What all volumes together gave the camera rendered last, the mod's own
// included: the component of this class on the stack. For reading only.
Obj* Blended(const ClassRef& component);

// A global volume of the mod's own.
class OwnVolume {
public:
    // camera decides the layer: only layers in its volume mask count.
    bool Create(const char* name, float priority, Obj* camera);
    explicit operator bool() const { return static_cast<bool>(object_); }
    Obj* Add(const ClassRef& component);  // the new component, with nothing overridden
    void SetWeight(float weight);
    void Destroy();

private:
    unity::OwnObject object_;
    ManagedRef volume_, profile_;
    std::vector<ManagedRef> components_;  // assets of their own: they do not go with the profile
};

}  // namespace sc::hdrp
