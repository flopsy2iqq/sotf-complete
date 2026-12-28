#pragma once
// The sky of the fake game, for the features of sky and air: the clouds, which
// know the sun and the moon, a wind, and a look at the pictures the mod hangs up.
#include <cmath>
#include <map>
#include <string>
#include <vector>

#include "fake_game.h"
#include "life_world.h"

namespace sc_test {
// Every test file has its own copy, because the bindings below are its own too.
namespace {

namespace sky_test {
SC_BINDINGS("test: sky");
SC_CLASS(MeshRenderer, "UnityEngine", "MeshRenderer");
}  // namespace sky_test

struct FakeSky {
    FakeGame& game;
    Obj *sun = nullptr, *moon = nullptr, *clouds = nullptr;
    std::vector<Obj*> made;  // meshes and textures
    std::map<Obj*, std::vector<sc::Color>> images;  // by texture

    explicit FakeSky(FakeGame& g) : game(g) {
        std::string why;
        sky_test::sc_bindings.Resolve(&why);
        const auto birth = [this](Call& c) {
            static char native;
            game.Field<void*>(c.self, "m_CachedPtr") = &native;
            made.push_back(c.self);
        };
        game.SetParent("UnityEngine.Texture2D", "UnityEngine.Texture");
        if (Fake()->findClass("UnityEngine.MeshFilter")) game.SetParent("UnityEngine.MeshFilter", "UnityEngine.Component");
        game.On("UnityEngine.Mesh::.ctor", birth);
        game.On("UnityEngine.Texture2D::.ctor", birth);
        game.On("UnityEngine.Texture2D::SetPixels", [this](Call& c) {
            const auto items = sc::unity::ArrayItems<sc::Color>(c.Arg<Obj*>(0));
            images[c.self].assign(items.begin(), items.end());
        });
        const std::string cls = "Sons.Atmosphere.CloudManager", hd = "UnityEngine.Rendering.HighDefinition.HDAdditionalLightData";
        clouds = game.Component(game.NewGameObject("CloudsSystem", {cls}), cls);
        for (Obj** light : {&sun, &moon}) {
            Obj* go = game.NewGameObject(light == &sun ? "SunLight" : "MoonLight", {"UnityEngine.Light", hd});
            *light = game.Component(go, "UnityEngine.Light");
            game.Set(*light, "type", int32_t{1});
            game.Set(game.Component(go, hd), "surfaceTint", sc::Color{1, 1, 1, 1});
        }
        game.StaticField<Obj*>(cls, "_instance") = clouds;
        game.Field<Obj*>(clouds, "_sunLight") = sun;
        game.Field<Obj*>(clouds, "_moonLight") = moon;
        Turn(sun, 50);
        Turn(moon, -40);
    }
    // In degrees above the horizon, in the direction of -z.
    void Turn(Obj* light, float height) {
        const float half = height * 0.5f / 57.29578f;
        game.Set(game.Component(light, "UnityEngine.Transform"), "rotation",
                 sc::Quat{std::sin(half), 0, 0, std::cos(half)});
    }
    void Sun(float height) { Turn(sun, height); }
    void Moon(float height) { Turn(moon, height); }
    void Storm(float factor) { game.Field<float>(clouds, "_currentCloudStormFactor") = factor; }
    // The game's wind along +x.
    void Wind(float strength) {
        const std::string cls = "Sons.Atmosphere.WindManager";
        Obj* manager = game.StaticField<Obj*>(cls, "_instance");
        if (!manager) {
            Obj* go = game.NewGameObject("Wind", {cls, "UnityEngine.WindZone"});
            game.SetParent("UnityEngine.WindZone", "UnityEngine.Component");
            const float half = 45 / 57.29578f;
            game.Set(game.Component(go, "UnityEngine.Transform"), "rotation", sc::Quat{0, std::sin(half), 0, std::cos(half)});
            manager = game.Component(go, cls);
            game.Field<Obj*>(manager, "_windZone") = game.Component(go, "UnityEngine.WindZone");
            game.StaticField<Obj*>(cls, "_instance") = manager;
        }
        game.frame.wind = strength;
    }

    int Made() const {
        int living = 0;
        for (Obj* o : made) living += game.Alive(o);
        return living;
    }
    // The renderer of a picture, or nullptr.
    Obj* Picture(const char* name) const {
        for (Obj* r : sc::unity::SlowFindAll(sky_test::MeshRenderer, true))
            if (sc::unity::Name(sc::unity::GameObjectOf(r)) == name) return r;
        return nullptr;
    }
    bool Shown(const char* name) const {
        Obj* r = Picture(name);
        return r && sc::unity::IsActive(r);
    }
    // How much light it adds at its brightest, of any colour.
    sc::Color Light(const char* name) const {
        Obj* r = Picture(name);
        if (!r || !sc::unity::IsActive(r)) return {0, 0, 0, 0};
        const sc::Color c = sc::unity::GetColor(sc::unity::SharedMaterial(r), sc::unity::PropertyId("_UnlitColor"));
        return {sc::ToLinear(c.r), sc::ToLinear(c.g), sc::ToLinear(c.b), c.a};  // as the engine does
    }
    const std::vector<sc::Color>& Image(const char* name) {
        return images[sc::unity::GetTexture(sc::unity::SharedMaterial(Picture(name)), sc::unity::PropertyId("_UnlitColorMap"))];
    }
};

inline void Switch(FakeGame& game, const char* id, bool on) {
    sc::settings::SetMode(*sc::Feature::Find(id), on ? sc::Mode::kOn : sc::Mode::kOff);
    sc::runner::SettingsChanged();
    game.Ticks(1);
}
inline sc::runner::State StateOf(const char* id) { return sc::runner::StatusOf(*sc::Feature::Find(id)).state; }
inline void Option(const char* id, const char* key, const char* value) {
    for (sc::OptionBase* o : sc::Feature::Find(id)->Options())
        if (std::string(o->Key()) == key) {
            CHECK(o->Set(value));
            return;
        }
    CHECK(!"no such option");
}
struct DefaultOptions {  // after a test that has set some
    const char* id;
    ~DefaultOptions() {
        for (sc::OptionBase* o : sc::Feature::Find(id)->Options()) o->Reset();
    }
};

}  // namespace
}  // namespace sc_test
