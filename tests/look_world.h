#pragma once
// Fires, lamps and lights in the hand, for the features that take them from
// look_lamps.h.
#include "light_world.h"

namespace sc_test {
namespace {

namespace look_test {
SC_BINDINGS("test: look");
SC_CLASS(Upgen, "", "UPGEN_Lighting");
SC_FIELD(UpgenIntensity, Upgen, "UnityEngine.Rendering.ClampedFloatParameter intensity", Obj*);
}  // namespace look_test

// Something a ray cannot pass, with its sides along the axes.
struct Box {
    sc::Vec3 from, to;
};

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
        // As in the pipeline: a new size brings the intensity of the light's own
        // number of lumens with it, whatever stood in the Light before.
        game.On(kHd + "HDAdditionalLightData::SetAreaLightSize", [this](Call& c) {
            const auto size = c.Arg<sc::Vec2>(0);
            game.Set(c.self, "size", size);
            game.Set(game.Component(c.self, "UnityEngine.Light"), "intensity", 200 / (3.14159f * size.x * size.y));
        });
        // The setting for contact shadows: its fields belong to a generic base class.
        FakeClass* setting = Fake()->defineClass("UnityEngine.Rendering.HighDefinition", "BoolScalableSettingValue",
                                                 "System.Object", -1);
        Fake()->defineField(setting, "m_Override", "System.Boolean", false, 0x18, 1);
        Fake()->defineField(setting, "m_UseOverride", "System.Boolean", false, 0x19, 1);
    }
    static constexpr const char* kSetting = "UnityEngine.Rendering.HighDefinition.BoolScalableSettingValue";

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
        game.Field<Obj*>(game.Component(InHand(game.NewGameObject(controller, {controller})), controller), field) = value;
    }
    Obj* InHand(Obj* object) {
        items.push_back(game.New("Sons.Inventory.ItemInstance"));
        game.Field<Obj*>(items.back(), "<ItemObject>k__BackingField") = object;
        game.Field<Obj*>(inventory, "_equipmentSlots") =
            *reinterpret_cast<Obj**>(reinterpret_cast<uint8_t*>(game.List(items)) + 0x10);
        return object;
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
    // The hand holds PlasmaLighterHeld, which knows nothing of a lighter. The game
    // loads PlasmaLighterAnimated below it a moment later, with the controller.
    Obj* Lighter(sc::Vec3 at) { return LoadLighter(LighterHolder(), at); }
    Obj* LighterHolder() { return InHand(game.NewGameObject("PlasmaLighterHeld")); }
    Obj* LoadLighter(Obj* holder, sc::Vec3 at) {
        const char* cls = "Sons.Item.PlasmaLighterController";
        Obj* object = game.NewGameObject("PlasmaLighterAnimated", {cls});
        sc::unity::SetParent(sc::unity::TransformOf(object), sc::unity::TransformOf(holder));
        Obj* light = Point("LocalPlayerPlasmaLight", 4096, 15, at);
        game.Field<Obj*>(game.Component(object, cls), "_localPlayerLight") = light;
        return light;
    }

    // The ground at this height, and nothing else.
    void Ground(float y = 0) { solid = {{{-500, y - 1, -500}, {500, y, 500}}}, Solid(); }
    // A house on it: walls and roof 0.2 m thick, this much room inside.
    void House(sc::Vec3 from, sc::Vec3 to) {
        constexpr float kThick = 0.2f;
        const sc::Vec3 a = from - sc::Vec3{kThick, 0, kThick}, b = to + sc::Vec3{kThick, kThick, kThick};
        solid.push_back({{a.x, to.y, a.z}, b});
        solid.push_back({a, {from.x, to.y, b.z}});
        solid.push_back({{to.x, a.y, a.z}, {b.x, to.y, b.z}});
        solid.push_back({a, {b.x, to.y, from.z}});
        solid.push_back({{a.x, a.y, to.z}, {b.x, to.y, b.z}});
    }
    std::vector<Box> solid;
    void Solid() {
        game.ray = [this](sc::Vec3 from, sc::Vec3 way, float distance, sc::RaycastHit* hit) {
            float nearest = distance;
            bool any = false;
            const float o[] = {from.x, from.y, from.z}, d[] = {way.x, way.y, way.z};
            for (const Box& box : solid) {
                const float a[] = {box.from.x, box.from.y, box.from.z}, b[] = {box.to.x, box.to.y, box.to.z};
                float in = -1e9f, out = 1e9f;
                int side = 0;
                for (int i = 0; i < 3; ++i) {
                    if (std::fabs(d[i]) < 1e-6f) {
                        if (o[i] < a[i] || o[i] > b[i]) out = -1e9f;
                        continue;
                    }
                    const float t0 = (a[i] - o[i]) / d[i], t1 = (b[i] - o[i]) / d[i];
                    if (std::min(t0, t1) > in) in = std::min(t0, t1), side = i;
                    out = std::min(out, std::max(t0, t1));
                }
                // A ray that starts inside something does not meet it, as in the game.
                if (in > out || in < 0 || in > nearest) continue;
                nearest = in;
                any = true;
                if (!hit) continue;
                *hit = {};
                hit->distance = in;
                hit->point = from + way * in;
                const float n = d[side] > 0 ? -1.0f : 1.0f;
                hit->normal = {side == 0 ? n : 0, side == 1 ? n : 0, side == 2 ? n : 0};
            }
            return any;
        };
    }

    // The game's own bounce lighting at this factor, in its base look. In a cave a
    // volume of the cave turns it down.
    void BounceFactor(float factor) {
        game.SetParent("UPGEN_Lighting", "UnityEngine.Rendering.VolumeComponent");
        upgen = game.New("UPGEN_Lighting");
        game.Field<bool>(upgen, "active") = true;
        gamesOwn.push_back(upgen);
        Param(upgen, "intensity", kRp + "ClampedFloatParameter", factor);
        Look({upgen});
    }
    void Cave(float factor) {
        Obj* c = game.New("UPGEN_Lighting");
        game.Field<bool>(c, "active") = true;
        gamesOwn.push_back(c);
        Param(c, "intensity", kRp + "ClampedFloatParameter", factor);
        NewVolume("CavePostProcessingEffects", 2, {c});
        game.frame.inCave = true;
        game.frame.inOutsideWorld = false;
        game.frame.openness = 0;
    }

    // The lights that the mod has put into the world.
    std::vector<Obj*> Bounces() {
        std::vector<Obj*> out;
        for (Obj* l : sc::unity::SlowFindAll(light_test::LightClass))
            if (sc::unity::Name(sc::unity::GameObjectOf(l)) == "sotf-complete bounce") out.push_back(l);
        return out;
    }
    float Range(Obj* light) { return game.Get<float>(light, "range"); }
    // 0 for a light that shines all around; else the side of the square.
    float Side(Obj* light) { return game.Get<sc::Vec2>(DataOf(light), "size").x; }
    sc::Vec3 Faces(Obj* light) {
        return sc::Forward(sc::unity::Rotation(sc::unity::TransformOf(light)));
    }

    // Lux of one light on a surface, as the pipeline works it out. None of these
    // lights has a shadow, so walls in between do not matter here either.
    float Lux(Obj* light, sc::Vec3 at, sc::Vec3 normal) {
        const float power = game.Get<float>(light, "intensity"), range = Range(light), side = Side(light);
        const sc::Vec3 from = Where(light);
        const auto fade = [](float square) {
            const float f = sc::Clamp01(1 - square * square);
            return f * f;
        };
        if (side <= 0) {
            const sc::Vec3 to = from - at;
            const float square = sc::Dot(to, to);
            return power * std::max(sc::Dot(normal, to), 0.0f) / (square * std::sqrt(square)) *
                   fade(square / (range * range));
        }
        const sc::Quat turn = sc::unity::Rotation(sc::unity::TransformOf(light));
        const sc::Vec3 x = sc::Right(turn), y = sc::Up(turn), z = sc::Forward(turn), middle = at - from;
        const float wide = range + side / 2;
        const float lx = sc::Dot(middle, x) / wide, ly = sc::Dot(middle, y) / wide, lz = sc::Dot(middle, z) / range;
        float sum = 0;
        constexpr int kParts = 12;
        for (int i = 0; i < kParts * kParts; ++i) {
            const float u = (static_cast<float>(i % kParts) + 0.5f) / kParts - 0.5f;
            const float v = (static_cast<float>(i / kParts) + 0.5f) / kParts - 0.5f;
            const sc::Vec3 to = from + x * (u * side) + y * (v * side) - at;
            const float square = std::max(sc::Dot(to, to), 1e-4f);
            sum += std::max(sc::Dot(normal, to), 0.0f) * std::max(-sc::Dot(z, to), 0.0f) / (square * square);
        }
        return power * sum * side * side / (kParts * kParts) * fade(lx * lx + ly * ly + lz * lz);
    }
    float Bounced(sc::Vec3 at, sc::Vec3 normal) {
        float sum = 0;
        for (Obj* l : Bounces()) sum += Lux(l, at, normal);
        return sum;
    }
    sc::Vec3 Where(Obj* of) { return sc::unity::Position(sc::unity::TransformOf(of)); }
};

}  // namespace
}  // namespace sc_test
