#pragma once
// The game's picture as far as the light features look at it: the base volume,
// the volume of the colour grade, a sun, and a way to read what the mod's own
// volumes say.
#include <cmath>
#include <map>
#include <string>
#include <vector>

#include "fake_game.h"
#include "runner.h"
#include "test_framework.h"

namespace sc_test {
// Every test file has its own copy, because the bindings below are its own too.
namespace {

const std::string kHd = "UnityEngine.Rendering.HighDefinition.";
const std::string kRp = "UnityEngine.Rendering.";

inline bool About(float a, float b, float tolerance = 0.01f) { return std::fabs(a - b) <= tolerance; }

namespace light_test {
SC_BINDINGS("test: light");
SC_CLASS(Volume, "UnityEngine.Rendering", "Volume");
SC_CLASS(Component, "UnityEngine.Rendering", "VolumeComponent");
SC_CLASS(LightClass, "UnityEngine", "Light");
SC_CLASS(Contact, "UnityEngine.Rendering.HighDefinition", "ContactShadows");
SC_FIELD(ContactEnable, Contact, "UnityEngine.Rendering.BoolParameter enable", Obj*);
}  // namespace light_test

struct LightWorld {
    FakeGame game;
    sc::Feature& feature;
    Obj* base = nullptr;   // the game's base volume
    Obj* grade = nullptr;  // the volume of the menu's colour grade; none is the normal case
    Obj* sun = nullptr;    // its Light
    std::map<int32_t, float> globals;  // of the shaders, by property id
    std::vector<Obj*> gamesOwn;

    explicit LightWorld(const char* id, std::vector<std::string> omit = {})
        : game(std::move(omit)), feature(game.Only(id)) {
        std::string why;
        light_test::sc_bindings.Resolve(&why);
        game.EnterWorld();
        // The layers whose volumes the camera takes: only the first, as in the game.
        Obj* camera = game.Component(game.frame.camera, kHd + "HDAdditionalCameraData");
        game.Field<sc::LayerMask>(camera, "volumeLayerMask") = {1};
        // Curves that are level: their height is all the mod asks for.
        game.On("UnityEngine.AnimationCurve::Constant", [this](Call& c) { c.Return(Curve(c.Arg<float>(2))); });
        game.On("UnityEngine.AnimationCurve::Evaluate",
                [this](Call& c) { c.Return(game.Get<float>(c.self, "level")); });
        game.On("UnityEngine.AnimationCurve::MoveKey", [this](Call& c) {
            game.Set(c.self, "level", static_cast<const float*>(c.args[1])[1]);
            c.Return(c.Arg<int32_t>(0));
        });
        game.On(kHd + "HDAdditionalLightData::SetRange", [this](Call& c) {
            game.Set(game.Component(c.self, "UnityEngine.Light"), "range", c.Arg<float>(0));
        });
        game.On(kHd + "HDAdditionalLightData::EnableShadows", [this](Call& c) {
            game.Set(game.Component(c.self, "UnityEngine.Light"), "shadows", c.Arg<bool>(0) ? 2 : 0);
        });

        game.On("UnityEngine.Shader::GetGlobalFloat", [this](Call& c) { c.Return(globals[c.Arg<int32_t>(0)]); });
        game.On("UnityEngine.Shader::SetGlobalFloat",
                [this](Call& c) { globals[c.Arg<int32_t>(0)] = c.Arg<float>(1); });

        sun = NewLight("SunLight", 100000);
        Sun(50);
        game.On("Sons.Atmosphere.SunLightManager::GetLight", [this](Call& c) { c.Return(sun); });
    }

    Obj* Curve(float level) {
        Obj* curve = game.New("UnityEngine.AnimationCurve");
        game.Set(curve, "level", level);
        return curve;
    }

    // The base look, and with components also a colour grade of the menu. All other
    // volumes of the game are children of the base volume, as in its scene.
    void Look(std::vector<Obj*> baseComponents, std::vector<Obj*> gradeComponents = {}) {
        const std::string manager = "Sons.PostProcessing.PostProcessingManager";
        Obj* m = game.Component(game.NewGameObject("PostProcessing", {manager}), manager);
        game.StaticField<Obj*>(manager, "_instance") = m;
        base = NewVolume("PostProcessingEffects", -10, std::move(baseComponents));
        game.Field<Obj*>(m, "_volumeTarget") = base;
        // In the scene, never switched on, and not the look of the menu's "Default".
        game.Set(sc::unity::GameObjectOf(NewVolume("Default", 0, {})), "activeInHierarchy", false);
        if (!gradeComponents.empty()) Grade(std::move(gradeComponents));
    }
    void Grade(std::vector<Obj*> components) {
        grade = NewVolume("Grade", 0, std::move(components));
        game.StaticField<Obj*>("Sons.PostProcessing.PostProcessingManager", "_activeColorGradeObject") =
            sc::unity::GameObjectOf(grade);
    }

    Obj* NewVolume(const char* name, float priority, std::vector<Obj*> components, float weight = 1) {
        Obj* v = game.Component(game.NewGameObject(name, {kRp + "Volume"}), kRp + "Volume");
        game.Field<float>(v, "priority") = priority;
        game.Field<float>(v, "weight") = weight;
        Obj* profile = game.New(kRp + "VolumeProfile");
        game.Field<Obj*>(profile, "components") = game.List(components);
        game.Field<Obj*>(v, "sharedProfile") = profile;
        game.Set(v, "enabled", true);
        if (base) sc::unity::SetParent(sc::unity::TransformOf(v), sc::unity::TransformOf(base));
        gamesOwn.push_back(v);
        return v;
    }
    // A component of the game's own, and a parameter in it.
    Obj* NewComponent(const std::string& cls) {
        Obj* c = game.New(kHd + cls);
        game.Field<bool>(c, "active") = true;
        gamesOwn.push_back(c);
        return c;
    }
    template <class T>
    void Param(Obj* component, const char* name, const std::string& type, T value) {
        Obj* p = game.New(type);
        game.Field<T>(p, "m_Value") = value;
        game.Field<bool>(p, "m_OverrideState") = true;
        game.Field<Obj*>(component, name) = p;
    }

    Obj* NewLight(const char* name, float intensity, float range = 10, const std::vector<std::string>& more = {}) {
        std::vector<std::string> components{"UnityEngine.Light", kHd + "HDAdditionalLightData"};
        components.insert(components.end(), more.begin(), more.end());
        Obj* go = game.NewGameObject(name, components);
        Obj* light = game.Component(go, "UnityEngine.Light");
        Obj* data = game.Component(go, kHd + "HDAdditionalLightData");
        game.Set(light, "intensity", intensity);
        game.Set(light, "range", range);
        game.Set(light, "color", sc::Color{1, 1, 1, 1});
        game.Set(data, "lightDimmer", 1.0f);
        game.Set(data, "volumetricDimmer", 1.0f);
        game.Set(data, "shadowDimmer", 1.0f);
        return light;
    }
    Obj* DataOf(Obj* light) { return game.Component(light, kHd + "HDAdditionalLightData"); }
    // Turns the sun to this height in degrees: a rotation around x.
    void Sun(float degrees) { Turn(sun, degrees); }
    void Turn(Obj* light, float degrees) {
        const float half = degrees * 0.5f / 57.29578f;
        game.Set(game.Component(light, "UnityEngine.Transform"), "rotation", sc::Quat{std::sin(half), 0, 0, std::cos(half)});
    }

    // ---- What the mod made
    Obj* OwnVolume(const char* name) {
        for (Obj* v : sc::unity::SlowFindAll(light_test::Volume))
            if (sc::unity::Name(sc::unity::GameObjectOf(v)) == name) return v;
        return nullptr;
    }
    // How much of one of its volumes applies; -1 when there is no such volume.
    float Weight(const char* name) {
        Obj* v = OwnVolume(name);
        return v ? game.Field<float>(v, "weight") : -1;
    }
    // The newest component of the class that is not the game's.
    Obj* Own(const std::string& cls) {
        Obj* found = nullptr;
        for (Obj* c : sc::unity::SlowFindAll(light_test::Component)) {
            const auto& api = sc::Il2CppApi::Get();
            if (api.ClassName(api.ClassOf(c)) != cls) continue;
            if (std::find(gamesOwn.begin(), gamesOwn.end(), c) == gamesOwn.end()) found = c;
        }
        return found;
    }
    bool Overrides(const std::string& cls, const char* parameter) {
        Obj* c = Own(cls);
        return c && game.Field<bool>(game.Field<Obj*>(c, parameter), "m_OverrideState");
    }
    template <class T = float>
    T Value(const std::string& cls, const char* parameter) {
        Obj* c = Own(cls);
        return c ? game.Field<T>(game.Field<Obj*>(c, parameter), "m_Value") : T{};
    }
    // The height of the curve that holds the exposure.
    float Floor() {
        Obj* curve = Value<Obj*>("Exposure", "limitMinCurveMap");
        return curve ? game.Get<float>(curve, "level") : -100;
    }
    Obj* EyeLight() {
        for (Obj* l : sc::unity::SlowFindAll(light_test::LightClass))
            if (sc::unity::Name(sc::unity::GameObjectOf(l)) == "sotf-complete eye light") return l;
        return nullptr;
    }

    // ---- The feature
    // With the other features off as before: one that goes by the preset may be on with this one.
    void Preset(sc::Tier tier) {
        sc::settings::UsePreset(game.frame.tier = tier);
        game.Only(feature.Id());
    }
    sc::runner::State State() { return sc::runner::StatusOf(feature).state; }
    bool Runs() { return State() == sc::runner::State::kRunning; }
    void Switch(bool on) {
        sc::settings::SetMode(feature, on ? sc::Mode::kOn : sc::Mode::kOff);
        sc::runner::SettingsChanged();
    }
    void Option(const char* key, const char* value) {
        for (sc::OptionBase* o : feature.Options())
            if (std::string(o->Key()) == key) {
                CHECK(o->Set(value));
                return;
            }
        CHECK(!"no such option");
    }
    // The game's clouds, which know the sun and the moon.
    Obj* Sky(Obj* sunLight, Obj* moonLight) {
        const std::string cls = "Sons.Atmosphere.CloudManager";
        Obj* clouds = game.Component(game.NewGameObject("CloudsSystem", {cls}), cls);
        game.StaticField<Obj*>(cls, "_instance") = clouds;
        game.Field<Obj*>(clouds, "_sunLight") = sunLight;
        game.Field<Obj*>(clouds, "_moonLight") = moonLight;
        return clouds;
    }
    // On and off ten times: nothing may be left, neither objects nor handles.
    void LeavesNothing() {
        const auto turn = [this] {
            Switch(true);
            game.Ticks(30, 0.1f);
            CHECK(Runs());
            Switch(false);
            game.Ticks(1);
        };
        turn();
        const int handles = Fake()->handles(), objects = game.Living("UnityEngine.Object");
        for (int i = 0; i < 10; ++i) turn();
        CHECK_EQ(Fake()->handles(), handles);
        CHECK_EQ(game.Living("UnityEngine.Object"), objects);
    }
    ~LightWorld() {
        // While everything the handlers use is still there.
        Switch(false);
        game.Ticks(1);
        for (sc::OptionBase* o : feature.Options()) o->Reset();
    }
};

}  // namespace
}  // namespace sc_test
