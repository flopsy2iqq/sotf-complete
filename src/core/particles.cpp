#include "particles.h"

#include <algorithm>

namespace sc {

// A module is a C# struct that holds nothing but its particle system.
struct ParticleModule {
    Obj* system;
};
struct MinMaxCurve {
    int32_t mode;
    float multiplier;
    Obj* curveMin;
    Obj* curveMax;
    float min, max;
};
struct MinMaxGradient {
    int32_t mode;
    Obj* gradientMin;
    Obj* gradientMax;
    Color min, max;
};
struct GradientColorKey {
    Color color;
    float time;
};
struct GradientAlphaKey {
    float alpha, time;
};
SC_VALUE_TYPE(MinMaxCurve, "UnityEngine.ParticleSystem.MinMaxCurve", 32);
SC_VALUE_TYPE(MinMaxGradient, "UnityEngine.ParticleSystem.MinMaxGradient", 56);
SC_VALUE_TYPE(GradientColorKey, "UnityEngine.GradientColorKey", 20);
SC_VALUE_TYPE(GradientAlphaKey, "UnityEngine.GradientAlphaKey", 8);

}  // namespace sc

namespace sc::particles {
namespace {

SC_BINDINGS("core: particles");

SC_CLASS(System_, "UnityEngine", "ParticleSystem");
SC_METHOD(PsPlay, System_, "System.Void Play()", void(Obj*));
SC_METHOD(PsStop, System_, "System.Void Stop(System.Boolean, UnityEngine.ParticleSystemStopBehavior)",
          void(Obj*, bool, int32_t));
SC_METHOD(PsClear, System_, "System.Void Clear()", void(Obj*));
SC_METHOD(PsEmit, System_, "System.Void Emit(System.Int32)", void(Obj*, int32_t));
SC_METHOD(PsCount, System_, "System.Int32 get_particleCount()", int32_t(Obj*));
SC_METHOD(PsMaxParticles, System_, "System.Void set_maxParticles(System.Int32)", void(Obj*, int32_t));
SC_METHOD(PsSpace, System_, "System.Void set_simulationSpace(UnityEngine.ParticleSystemSimulationSpace)",
          void(Obj*, int32_t));
SC_METHOD(PsGravity, System_, "System.Void set_gravityModifier(System.Single)", void(Obj*, float));
SC_METHOD(PsLoop, System_, "System.Void set_loop(System.Boolean)", void(Obj*, bool));

SC_CLASS(MainModule, "UnityEngine", "ParticleSystem.MainModule");
SC_METHOD(MaSize, MainModule, "System.Void set_startSize(UnityEngine.ParticleSystem.MinMaxCurve)",
          void(ParticleModule*, MinMaxCurve));
SC_METHOD(MaColor, MainModule, "System.Void set_startColor(UnityEngine.ParticleSystem.MinMaxGradient)",
          void(ParticleModule*, MinMaxGradient));
SC_ENGINE_ICALL(MaLifetime,
                "static System.Void UnityEngine.ParticleSystem/MainModule::set_startLifetime_Injected("
                "UnityEngine.ParticleSystem.MainModule&, UnityEngine.ParticleSystem.MinMaxCurve&)",
                void(void*, MinMaxCurve*));
SC_ENGINE_ICALL(MaSpeed,
                "static System.Void UnityEngine.ParticleSystem/MainModule::set_startSpeed_Injected("
                "UnityEngine.ParticleSystem.MainModule&, UnityEngine.ParticleSystem.MinMaxCurve&)",
                void(void*, MinMaxCurve*));

SC_CLASS(EmissionModule, "UnityEngine", "ParticleSystem.EmissionModule");
SC_METHOD(EmRate, EmissionModule, "System.Void set_rateOverTime(UnityEngine.ParticleSystem.MinMaxCurve)",
          void(ParticleModule*, MinMaxCurve));

SC_CLASS(ShapeModule, "UnityEngine", "ParticleSystem.ShapeModule");
SC_METHOD(ShScale, ShapeModule, "System.Void set_scale(UnityEngine.Vector3)", void(ParticleModule*, Vec3));
SC_ENGINE_ICALL(ShType,
                "static System.Void UnityEngine.ParticleSystem/ShapeModule::set_shapeType_Injected("
                "UnityEngine.ParticleSystem.ShapeModule&, System.Int32)",
                void(void*, int32_t));
constexpr int32_t kBox = 5;  // ParticleSystemShapeType.Box; the enum is not in the game's C#

SC_CLASS(ColorModule, "UnityEngine", "ParticleSystem.ColorOverLifetimeModule");
SC_METHOD(CoEnabled, ColorModule, "System.Void set_enabled(System.Boolean)", void(ParticleModule*, bool));
SC_METHOD(CoColor, ColorModule, "System.Void set_color(UnityEngine.ParticleSystem.MinMaxGradient)",
          void(ParticleModule*, MinMaxGradient));

SC_ENGINE_ICALL(NoEnabled,
                "static System.Void UnityEngine.ParticleSystem/NoiseModule::set_enabled_Injected("
                "UnityEngine.ParticleSystem.NoiseModule&, System.Boolean)",
                void(void*, bool));
SC_ENGINE_ICALL(NoStrength,
                "static System.Void UnityEngine.ParticleSystem/NoiseModule::set_strength_Injected("
                "UnityEngine.ParticleSystem.NoiseModule&, UnityEngine.ParticleSystem.MinMaxCurve&)",
                void(void*, MinMaxCurve*));
SC_ENGINE_ICALL(NoFrequency,
                "static System.Void UnityEngine.ParticleSystem/NoiseModule::set_frequency_Injected("
                "UnityEngine.ParticleSystem.NoiseModule&, System.Single)",
                void(void*, float));

SC_CLASS(Gradient, "UnityEngine", "Gradient");
SC_METHOD(GradientCtor, Gradient, "System.Void .ctor()", void(Obj*));
SC_METHOD(GradientKeys, Gradient,
          "System.Void SetKeys(UnityEngine.GradientColorKey[], UnityEngine.GradientAlphaKey[])",
          void(Obj*, Obj*, Obj*));
SC_CLASS(ColorKey, "UnityEngine", "GradientColorKey");
SC_CLASS(AlphaKey, "UnityEngine", "GradientAlphaKey");

SC_CLASS(Renderer, "UnityEngine", "ParticleSystemRenderer");
SC_METHOD(ReMode, Renderer, "System.Void set_renderMode(UnityEngine.ParticleSystemRenderMode)", void(Obj*, int32_t));
SC_METHOD(ReLength, Renderer, "System.Void set_lengthScale(System.Single)", void(Obj*, float));
SC_METHOD(ReMaxSize, Renderer, "System.Void set_maxParticleSize(System.Single)", void(Obj*, float));
SC_METHOD(ReShadows, Renderer, "System.Void set_shadowCastingMode(UnityEngine.Rendering.ShadowCastingMode)",
          void(Obj*, int32_t));

SC_ENUM(kConstant, "UnityEngine.ParticleSystemCurveMode.Constant", 0);
SC_ENUM(kTwoConstants, "UnityEngine.ParticleSystemCurveMode.TwoConstants", 3);
SC_ENUM(kGradient, "UnityEngine.ParticleSystemGradientMode.Gradient", 1);
SC_ENUM(kTwoColors, "UnityEngine.ParticleSystemGradientMode.TwoColors", 2);
SC_ENUM(kWorld, "UnityEngine.ParticleSystemSimulationSpace.World", 1);
SC_ENUM(kLocal, "UnityEngine.ParticleSystemSimulationSpace.Local", 0);
SC_ENUM(kStopAndClear, "UnityEngine.ParticleSystemStopBehavior.StopEmittingAndClear", 0);
SC_ENUM(kStopEmitting, "UnityEngine.ParticleSystemStopBehavior.StopEmitting", 1);
SC_ENUM(kBillboard, "UnityEngine.ParticleSystemRenderMode.Billboard", 0);
SC_ENUM(kStretch, "UnityEngine.ParticleSystemRenderMode.Stretch", 1);
SC_ENUM(kNoShadow, "UnityEngine.Rendering.ShadowCastingMode.Off", 0);

MinMaxCurve Between(float min, float max) {
    return {min == max ? kConstant : kTwoConstants, 1, nullptr, nullptr, min, max};
}
MinMaxGradient Between(Color min, Color max) { return {kTwoColors, nullptr, nullptr, min, max}; }

// White whose alpha goes 0, 1, 1, 0 over the life of a particle; in and out are
// the shares of its life that takes.
Obj* FadeGradient(float in, float out, ManagedRef* keep) {
    const Il2CppApi& api = Il2CppApi::Get();
    keep->Set(api.NewObject(Gradient.Get()));
    GradientCtor(keep->Get());
    ManagedRef colors, alphas;
    colors.Set(api.NewArray(ColorKey.Get(), 2));
    alphas.Set(api.NewArray(AlphaKey.Get(), 4));
    const auto c = unity::ArrayItems<GradientColorKey>(colors.Get());
    const auto a = unity::ArrayItems<GradientAlphaKey>(alphas.Get());
    c[0] = {{1, 1, 1, 1}, 0};
    c[1] = {{1, 1, 1, 1}, 1};
    a[0] = {0, 0};
    a[1] = {1, in};
    a[2] = {1, 1 - out};
    a[3] = {0, 1};
    GradientKeys(keep->Get(), colors.Get(), alphas.Get());
    return keep->Get();
}

}  // namespace

bool Ready(std::string* error) { return sc_bindings.Resolve(error); }

bool OwnParticles::Create(const Look& look, Obj* parentTransform) {
    Destroy();
    if (!unity::Alive(look.material)) return false;
    Obj* go = object_.Create(look.name, parentTransform);
    Obj* ps = go ? unity::AddComponent(go, System_) : nullptr;
    if (!ps) return false;
    system_.Set(ps);
    PsStop(ps, true, kStopAndClear);  // a new system starts by itself

    ParticleModule module{ps};
    PsLoop(ps, true);
    PsMaxParticles(ps, look.maxParticles);
    PsSpace(ps, look.worldSpace ? kWorld : kLocal);
    PsGravity(ps, look.gravity);
    MinMaxCurve lifetime = Between(look.lifetimeMin, look.lifetimeMax);
    MaLifetime(&module, &lifetime);
    MinMaxCurve speed = Between(look.speedMin, look.speedMax);
    MaSpeed(&module, &speed);
    MaSize(&module, Between(look.sizeMin, look.sizeMax));
    ShType(&module, kBox);
    SetColor(look.colorMin, look.colorMax);
    SetBox(look.box);
    SetRate(look.rate);
    if (look.fade > 0) {
        const float in = std::min(look.fade, 0.49f);
        const float out = look.fadeOut < 0 ? in : std::min(look.fadeOut, 0.99f - in);
        ManagedRef gradient;
        MinMaxGradient fade{kGradient, nullptr, FadeGradient(in, out, &gradient), {}, {}};
        CoColor(&module, fade);
        CoEnabled(&module, true);
    }
    if (look.turbulence > 0) {
        MinMaxCurve strength = Between(look.turbulence, look.turbulence);
        NoStrength(&module, &strength);
        NoFrequency(&module, look.turbulenceScale);
        NoEnabled(&module, true);
    }
    if (Obj* renderer = unity::GetComponent(go, Renderer)) {
        unity::SetSharedMaterial(renderer, look.material);
        ReMode(renderer, look.stretch > 0 ? kStretch : kBillboard);
        if (look.stretch > 0) ReLength(renderer, look.stretch);
        ReMaxSize(renderer, 0.2f);
        ReShadows(renderer, kNoShadow);
    }
    PsPlay(ps);
    return true;
}

void OwnParticles::SetRate(float perSecond) {
    ParticleModule module{System()};
    if (module.system) EmRate(&module, Between(perSecond, perSecond));
}
void OwnParticles::SetBox(Vec3 size) {
    ParticleModule module{System()};
    if (module.system) ShScale(&module, size);
}
void OwnParticles::SetColor(Color min, Color max) {
    ParticleModule module{System()};
    if (module.system) MaColor(&module, Between(min, max));
}
void OwnParticles::Emit(int32_t count) {
    if (Obj* ps = System()) PsEmit(ps, count);
}
void OwnParticles::Play() {
    if (Obj* ps = System()) PsPlay(ps);
}
void OwnParticles::Stop() {
    if (Obj* ps = System()) PsStop(ps, true, kStopEmitting);
}
void OwnParticles::Clear() {
    if (Obj* ps = System()) PsClear(ps);
}
int32_t OwnParticles::Alive() const {
    Obj* ps = System();
    return ps ? PsCount(ps) : 0;
}
void OwnParticles::Destroy() {
    object_.Destroy();
    system_.Reset();
}

std::vector<std::string> MaterialNames() {
    std::vector<std::string> names;
    for (Obj* r : unity::FindAll(Renderer, true)) {
        const std::string name = unity::Name(unity::SharedMaterial(r));
        if (!name.empty() && std::find(names.begin(), names.end(), name) == names.end()) names.push_back(name);
    }
    std::sort(names.begin(), names.end());
    return names;
}

Obj* FindMaterial(const char* text) {
    for (Obj* r : unity::FindAll(Renderer, true)) {
        Obj* material = unity::SharedMaterial(r);
        if (unity::Name(material).find(text) != std::string::npos) return material;
    }
    return nullptr;
}

}  // namespace sc::particles
