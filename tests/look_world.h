#pragma once
// Fires, lamps and lights in the hand, for the features that take them from
// look_lamps.h.
#include "light_world.h"

namespace sc_test {
namespace {

namespace look_test {
SC_BINDINGS("test: look");
SC_CLASS(FastLight, "", "UL_FastLight");
}  // namespace look_test

struct LampWorld : LightWorld {
    Obj* inventory = nullptr;
    Obj* upgen = nullptr;  // the game's bounce lighting in its base look
    std::vector<Obj*> items;

    explicit LampWorld(const char* id, std::vector<std::string> omit = {}) : LightWorld(id, std::move(omit)) {
        std::string why;
        look_test::sc_bindings.Resolve(&why);
        game.SetParent(kFlicker, "Sons.Lighting.LightFlickerBase");
        const std::string cls = "TheForest.Items.Inventory.PlayerInventory";
        inventory = game.Component(game.NewGameObject("inventory", {cls}), cls);
        game.SetStatic("TheForest.Utils.LocalPlayer", "Inventory", inventory);
        game.On("UnityEngine.Mathf::CorrelatedColorTemperatureToRGB", [](Call& c) {
            c.Return(sc::Color{1, 0.5f, 0.2f, 1});
        });
    }

    static constexpr const char* kFlicker = "Sons.Lighting.LightFlicker";
    static constexpr const char* kElectric = "Sons.Electricity.ElectricLight";

    void Place(Obj* light, sc::Vec3 at) { game.Set(game.Component(light, "UnityEngine.Transform"), "position", at); }
    void Turn(Obj* light, sc::Quat to) { game.Set(game.Component(light, "UnityEngine.Transform"), "rotation", to); }

    Obj* Point(const char* name, float candela, float range, sc::Vec3 at, const std::vector<std::string>& more = {}) {
        Obj* light = NewLight(name, candela, range, more);
        game.Set(light, "type", int32_t{2});
        game.Set(light, "enabled", true);
        Place(light, at);
        return light;
    }
    Obj* Campfire(sc::Vec3 at) {
        Obj* light = Point("FireLight", 128, 30, at, {kFlicker});
        game.Set(light, "color", sc::Color{0.9f, 0.55f, 0.1f, 1});
        Obj* flicker = game.Component(light, kFlicker);
        game.Field<Obj*>(flicker, "_light") = light;
        game.Field<float>(flicker, "_minIntensity") = 9;
        game.Field<float>(flicker, "_maxIntensity") = 10;
        game.Field<float>(flicker, "_flickerSpeed") = 1;
        return light;
    }
    // A lamp somebody built: the light hangs below the object with the switch.
    Obj* Bulb(sc::Vec3 at) {
        Obj* light = Point("Light", 4096, 6, at);
        Obj* lamp = game.NewGameObject("LightBulbOnElement", {kElectric});
        sc::unity::SetParent(sc::unity::TransformOf(light), sc::unity::TransformOf(lamp));
        Place(light, at);
        return light;
    }
    void Hold(const char* controller, const char* field, Obj* value) {
        Obj* object = game.NewGameObject(controller, {controller});
        items.push_back(game.New("Sons.Inventory.ItemInstance"));
        game.Field<Obj*>(items.back(), "<ItemObject>k__BackingField") = object;
        game.Field<Obj*>(inventory, "_equipmentSlots") =
            *reinterpret_cast<Obj**>(reinterpret_cast<uint8_t*>(game.List(items)) + 0x10);
        game.Field<Obj*>(game.Component(object, controller), field) = value;
    }
    Obj* Flashlight(sc::Vec3 at, sc::Quat to = sc::kIdentity) {
        Obj* light = NewLight("SpotLight", 12000, 50);
        game.Set(light, "type", int32_t{0});
        game.Set(light, "enabled", true);
        Place(light, at);
        Turn(light, to);
        Hold("Sons.Weapon.FlashlightController", "_light", DataOf(light));
        return light;
    }
    Obj* Lighter(sc::Vec3 at) {
        Obj* light = Point("LocalPlayerPlasmaLight", 4096, 15, at);
        Hold("Sons.Item.PlasmaLighterController", "_localPlayerLight", light);
        return light;
    }

    // The ground at this height, and nothing else.
    void Ground(float y = 0) {
        game.ray = [y](sc::Vec3 from, sc::Vec3 way, float distance, sc::RaycastHit* hit) {
            if (way.y > -1e-4f || from.y < y) return false;
            const float d = (from.y - y) / -way.y;
            if (d > distance) return false;
            *hit = {};
            hit->distance = d;
            hit->point = from + way * d;
            hit->normal = {0, 1, 0};
            return true;
        };
    }

    // With the bounce lighting of the game at this factor.
    void BounceFactor(float factor) {
        game.SetParent("UPGEN_Lighting", "UnityEngine.Rendering.VolumeComponent");
        upgen = game.New("UPGEN_Lighting");
        game.Field<bool>(upgen, "active") = true;
        gamesOwn.push_back(upgen);
        Param(upgen, "intensity", kRp + "ClampedFloatParameter", factor);
        Look({upgen});
    }

    std::vector<Obj*> Bounces() {
        std::vector<Obj*> out;
        for (Obj* l : sc::unity::SlowFindAll(look_test::FastLight)) out.push_back(l);
        return out;
    }
    // On the screen, as the pass of the game works it out.
    float Brightness(Obj* bounce, float factor) {
        return std::sqrt(game.Field<float>(bounce, "intensity")) * 0.025f * factor;
    }
    sc::Vec3 Where(Obj* of) { return sc::unity::Position(sc::unity::TransformOf(of)); }
};

}  // namespace
}  // namespace sc_test
