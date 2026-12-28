// Lighter, torch and flashlight that reach further.
//
// The game cuts these lights off at a fixed range: 15 m for the lighter, 50 m
// for the flashlight. HDRP fades a light to nothing at its range, so a short
// range makes the light end early and in a visible edge. A longer one lets it
// run out by itself.
//
// The lighter is a plasma lighter, and the game paints it so: its light is
// (0.42, 0, 1) and its arc (0.73, 0, 1) in linear colours, without any green, by
// day as well as by night. The night's grading has no part in that: a campfire's
// or a torch's orange comes out of it as orange. But the arc is so bright that
// red and blue both end at the top of the screen's range, which is pure magenta,
// and rock and plants have no colours in such a light. So the light and the arc
// get the colours of a flame, and nothing else is touched: no volume, no other
// light. The light stays as bright to the eye as it was.
//
// The game writes the intensity of the flashlight every frame (the battery) and
// that of the torch as well (the flicker), so the strength goes into the
// dimmer, a separate factor nobody else uses.
#include <algorithm>
#include <cmath>
#include <vector>

#include "feature.h"
#include "hdrp.h"

namespace sc {

static bool SameValue(Color a, Color b) {
    return SameValue(a.r, b.r) && SameValue(a.g, b.g) && SameValue(a.b, b.b) && SameValue(a.a, b.a);
}

namespace {

SC_BINDINGS("better_lighter");
SC_CLASS(LocalPlayer, "TheForest.Utils", "LocalPlayer");
SC_METHOD(InventoryOf, LocalPlayer, "static TheForest.Items.Inventory.PlayerInventory get_Inventory()", Obj*());
SC_CLASS(Inventory, "TheForest.Items.Inventory", "PlayerInventory");
SC_FIELD(HandsOf, Inventory, "Sons.Inventory.ItemInstance[] _equipmentSlots", Obj*);
SC_CLASS(Item, "Sons.Inventory", "ItemInstance");
SC_FIELD(HeldObject, Item, "UnityEngine.GameObject <ItemObject>k__BackingField", Obj*);
SC_CLASS(Lighter, "Sons.Item", "PlasmaLighterController");
SC_FIELD(LighterLight, Lighter, "UnityEngine.Light _localPlayerLight", Obj*);
SC_FIELD(FriendsLighterLight, Lighter, "UnityEngine.Light _remotePlayerLight", Obj*);
SC_FIELD(LighterArcs, Lighter, "UnityEngine.GameObject _lightGroup", Obj*);
SC_CLASS(Flashlight, "Sons.Weapon", "FlashlightController");
SC_FIELD(FlashlightLight, Flashlight, "UnityEngine.Rendering.HighDefinition.HDAdditionalLightData _light", Obj*);
SC_CLASS(Torch, "Sons.Weapon", "TorchWeaponController");
SC_CLASS(Flicker, "Sons.Lighting", "LightFlicker");
SC_FIELD(FlickerLight, Flicker, "UnityEngine.Light _light", Obj*);
SC_CLASS(Light, "UnityEngine", "Light");
SC_METHOD(UsesTemperature, Light, "System.Boolean get_useColorTemperature()", bool(Obj*));
SC_METHOD(Temperature, Light, "System.Single get_colorTemperature()", float(Obj*));
SC_CLASS(MeshRenderer, "UnityEngine", "MeshRenderer");
SC_CLASS(Mathf, "UnityEngine", "Mathf");
SC_METHOD(ColorOfTemperature, Mathf, "static UnityEngine.Color CorrelatedColorTemperatureToRGB(System.Single)", Color(float));

// What the lighter's light is to send out, linear. Its luminance, 0.21, is that
// of the violet with the third of white the mod used to mix in.
constexpr Color kFlame{0.448f, 0.161f, 0.022f, 1};
// The arc against its own brightest channel. It is thousands of times brighter
// than white, so any blue worth the name would make it white by day.
constexpr Color kArc{0.24f, 0.072f, 0.00015f, 1};
constexpr Color kArcBase{1, 0.55f, 0.1f, 1};  // its colour without the glow, sRGB

int32_t GlowId() {
    static const int32_t id = unity::PropertyId("_EmissiveColor");
    return id;
}
int32_t PlainId() {
    static const int32_t id = unity::PropertyId("_UnlitColor");
    return id;
}

class BetterLighter final : public Feature {
public:
    BetterLighter()
        : Feature({.id = "better_lighter",
                   .section = "light",
                   .title = {"Better lighter, torch and flashlight", "Лучше зажигалка, факел и фонарик"},
                   .help = {"Lights in your hand reach further and end softly; the lighter burns like fire, not violet.",
                            "Свет в руке достаёт дальше и гаснет мягко; зажигалка горит огнём, а не лиловым."},
                   .interval = 0.2f,
                   .bindings = &sc_bindings,
                   .needs = {hdrp::Ready}}) {}

    Option<float> reach{this, "reach", 1.5f, 1, 2.5f, {"How much further the light reaches", "Во сколько раз дальше"}, 0.1f};
    Option<float> strength{this, "strength", 1.15f, 0.5f, 2, {"Strength of the light", "Сила света"}, 0.05f};
    Option<float> flame{this, "lighter_flame", 1, 0, 1,
                        {"Colour of the lighter: 0 the game's violet, 1 fire", "Цвет зажигалки: 0 — лиловый, как в игре, 1 — огонь"}, 0.05f};

    void Tick(const Frame& frame) override {
        LookInHands();
        lights_.Step(frame.now, 8, [&](Obj* light) { TakeFromTheWorld(light, frame.role == Role::kSingle); });
        for (size_t i = 0; i < held_.size();) {
            Held& h = held_[i];
            Obj* light = h.light.Get();
            Obj* data = h.data.Get();
            if (!unity::Alive(light) || !unity::Alive(data)) {
                held_[i] = std::move(held_.back());
                held_.pop_back();
                continue;
            }
            h.range.Update(hdrp::Range(light), [&](float base) { return base * reach; },
                           [&](float v) { hdrp::SetRange(data, v); });
            h.dimmer.Update(hdrp::Dimmer(data), [&](float base) { return base * strength; },
                            [&](float v) { hdrp::SetDimmers(data, v, hdrp::VolumetricDimmer(data)); });
            if (h.lighter) Warm(h, light);
            ++i;
        }
        std::erase_if(arcs_, [](Arc& a) { return !unity::Alive(a.material.Get()); });
        for (Arc& a : arcs_) {
            Obj* m = a.material.Get();
            a.glow.Update(unity::GetColor(m, GlowId()), [&](Color base) {
                const float top = std::max({base.r, base.g, base.b});
                return Lerp(base, Color{kArc.r * top, kArc.g * top, kArc.b * top, base.a}, flame);
            }, [&](Color v) { unity::SetColor(m, GlowId(), v); });
            a.plain.Update(unity::GetColor(m, PlainId()), [&](Color base) { return Lerp(base, kArcBase, flame); },
                           [&](Color v) { unity::SetColor(m, PlainId(), v); });
        }
    }

    void Reset() override {
        for (Held& h : held_) {
            Obj* light = h.light.Get();
            Obj* data = h.data.Get();
            if (!unity::Alive(light) || !unity::Alive(data)) continue;
            h.range.Restore(hdrp::Range(light), [&](float v) { hdrp::SetRange(data, v); });
            h.dimmer.Restore(hdrp::Dimmer(data),
                             [&](float v) { hdrp::SetDimmers(data, v, hdrp::VolumetricDimmer(data)); });
            h.color.Restore(hdrp::LightColor(light), [&](Color v) { hdrp::SetLightColor(light, v); });
        }
        held_.clear();
        for (Arc& a : arcs_) {
            Obj* m = a.material.Get();
            if (!unity::Alive(m)) continue;
            a.glow.Restore(unity::GetColor(m, GlowId()), [&](Color v) { unity::SetColor(m, GlowId(), v); });
            a.plain.Restore(unity::GetColor(m, PlainId()), [&](Color v) { unity::SetColor(m, PlainId(), v); });
        }
        arcs_.clear();
        lights_.Restart();
    }

private:
    struct Held {
        ManagedRef light, data;
        int32_t id;
        bool lighter;
        Borrowed<float> range, dimmer;
        Borrowed<Color> color;
    };
    // The material of the arc: one asset, which every lighter in the game shares.
    struct Arc {
        ManagedRef material;
        int32_t id;
        Borrowed<Color> glow, plain;
    };

    // The engine multiplies the light's colour by that of its temperature, so the
    // colour that is written has to make up for it.
    void Warm(Held& h, Obj* light) {
        const Color filter = UsesTemperature(light) ? ColorOfTemperature(Temperature(light)) : Color{1, 1, 1, 1};
        const auto mix = [&](float base, float wanted, float through) {
            return ToGamma(Lerp(ToLinear(base), std::min(wanted / std::max(through, 0.05f), 1.0f), flame));
        };
        h.color.Update(hdrp::LightColor(light), [&](Color base) {
            return Color{mix(base.r, kFlame.r, filter.r), mix(base.g, kFlame.g, filter.g), mix(base.b, kFlame.b, filter.b), base.a};
        }, [&](Color v) { hdrp::SetLightColor(light, v); });
    }

    void TakeLighter(Obj* lighter, Obj* light) {
        if (!unity::Alive(light) || Known(light)) return;
        const float range = hdrp::Range(light);
        Take(light, nullptr, true);
        Obj* group = unity::OrNull(LighterArcs.Get(lighter));
        if (!group) return;
        for (Obj* renderer : unity::GetComponentsInChildren(group, MeshRenderer, true)) {
            Obj* m = unity::OrNull(unity::SharedMaterial(renderer));
            if (!m || !unity::HasProperty(m, GlowId()) || !unity::HasProperty(m, PlainId())) continue;
            const int32_t id = unity::InstanceId(m);
            if (std::any_of(arcs_.begin(), arcs_.end(), [&](const Arc& a) { return a.id == id; })) continue;
            Arc a;
            a.material.Set(m);
            a.id = id;
            arcs_.push_back(std::move(a));
        }
        if (!toldOfLighter_) {
            toldOfLighter_ = true;
            const Color c = hdrp::LightColor(light);
            LOGI("better_lighter: the lighter reaches %.1f m instead of %.0f; its light is (%.2f %.2f %.2f) at %.0f K, "
                 "that and %zu materials of its arc are turned into fire by %.0f %%",
                 range * reach, range, c.r, c.g, c.b, Temperature(light), arcs_.size(), flame * 100);
        }
    }

    // What this player holds: the inventory knows the objects in both hands. The
    // controllers of the flashlight and the torch sit on the object itself. That of
    // the lighter does not: its object, PlasmaLighterHeld, is an empty holder, and the
    // game loads PlasmaLighterAnimated below it a moment later.
    void LookInHands() {
        Obj* inventory = unity::OrNull(InventoryOf());
        if (!inventory) return;
        for (Obj* item : unity::ArrayItems(HandsOf.Get(inventory))) {
            Obj* object = item ? unity::OrNull(HeldObject.Get(item)) : nullptr;
            if (!object) continue;
            if (Obj* f = unity::GetComponent(object, Flashlight)) Take(nullptr, FlashlightLight.Get(f), false);
            else if (Obj* torch = unity::GetComponent(object, Torch)) TakeTorch(torch);
            else if (Obj* c = unity::GetComponentInChildren(object, Lighter, true)) TakeLighter(c, LighterLight.Get(c));
        }
    }
    // Its lights come with the flames, some time after the torch itself.
    void TakeTorch(Obj* torch) {
        Obj* first = unity::GetComponentInChildren(torch, Flicker);
        if (!first || Known(FlickerLight.Get(first))) return;
        for (Obj* f : unity::GetComponentsInChildren(torch, Flicker)) Take(FlickerLight.Get(f), nullptr, false);
    }
    bool Known(Obj* light) const {
        if (!unity::Alive(light)) return false;
        const int32_t id = unity::InstanceId(light);
        return std::any_of(held_.begin(), held_.end(), [&](const Held& h) { return h.id == id; });
    }

    // What the others hold is on their bodies; every light says whose it is. A
    // player's own lighter is found this way too, wherever the game may keep it.
    void TakeFromTheWorld(Obj* light, bool alone) {
        if (Obj* c = unity::GetComponentInParent(light, Lighter)) {
            // It has two lights: the game lights the first in this player's hand and
            // the second in that of a friend.
            const bool its = light == LighterLight.Get(c) || light == FriendsLighterLight.Get(c);
            if (its && unity::Enabled(light)) TakeLighter(c, light);
        } else if (alone) {
            return;
        } else if (Obj* f = unity::GetComponentInParent(light, Flashlight)) {
            if (Obj* data = FlashlightLight.Get(f); data && data == hdrp::LightData(light)) Take(light, data, false);
        } else if (unity::GetComponentInParent(light, Torch) && unity::GetComponent(light, Flicker)) {
            Take(light, nullptr, false);
        }
    }

    void Take(Obj* light, Obj* data, bool lighter) {
        if (!unity::Alive(light)) light = unity::Alive(data) ? hdrp::LightOf(data) : nullptr;
        if (!light || Known(light)) return;
        if (!unity::Alive(data)) data = hdrp::LightData(light);
        if (!data) return;
        Held h;
        h.light.Set(light);
        h.data.Set(data);
        h.id = unity::InstanceId(light);
        h.lighter = lighter;
        if (!told_ && !lighter) {
            told_ = true;
            LOGI("better_lighter: the light in the hand reaches %.0f m instead of %.0f", hdrp::Range(light) * reach,
                 hdrp::Range(light));
        }
        held_.push_back(std::move(h));
    }

    unity::Scan lights_{Light, 4};
    std::vector<Held> held_;
    std::vector<Arc> arcs_;
    bool told_ = false, toldOfLighter_ = false;
};
SC_FEATURE(BetterLighter);

}  // namespace
}  // namespace sc
