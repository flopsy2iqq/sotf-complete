// Lighter, torch and flashlight that reach further.
//
// The game cuts these lights off at a fixed range: 15 m for the lighter, 50 m
// for the flashlight. HDRP fades a light to nothing at its range, so a short
// range makes the light end early and in a visible edge. A longer one lets it
// run out by itself. The lighter's light is pure violet without any green, in
// which rock and plants have no colours: a part of white gives them back.
//
// The game writes the intensity of the flashlight every frame (the battery) and
// that of the torch as well (the flicker), so the strength goes into the
// dimmer, a separate factor nobody else uses.
#include <algorithm>
#include <vector>

#include "feature.h"
#include "hdrp.h"

namespace sc {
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
SC_CLASS(Flashlight, "Sons.Weapon", "FlashlightController");
SC_FIELD(FlashlightLight, Flashlight, "UnityEngine.Rendering.HighDefinition.HDAdditionalLightData _light", Obj*);
SC_CLASS(Torch, "Sons.Weapon", "TorchWeaponController");
SC_CLASS(Flicker, "Sons.Lighting", "LightFlicker");
SC_FIELD(FlickerLight, Flicker, "UnityEngine.Light _light", Obj*);
SC_CLASS(Light, "UnityEngine", "Light");

class BetterLighter final : public Feature {
public:
    BetterLighter()
        : Feature({.id = "better_lighter",
                   .section = "light",
                   .title = {"Better lighter, torch and flashlight", "Лучше зажигалка, факел и фонарик"},
                   .help = {"Lights in your hand reach further and end softly; the lighter shows colours again.",
                            "Свет в руке достаёт дальше и гаснет мягко; при зажигалке снова видны цвета."},
                   .interval = 0.2f,
                   .bindings = &sc_bindings,
                   .needs = {hdrp::Ready}}) {}

    Option<float> reach{this, "reach", 1.5f, 1, 2.5f, {"How much further the light reaches", "Во сколько раз дальше"}, 0.1f};
    Option<float> strength{this, "strength", 1.15f, 0.5f, 2, {"Strength of the light", "Сила света"}, 0.05f};
    Option<float> white{this, "lighter_white", 0.35f, 0, 1,
                        {"Share of white in the lighter's light", "Доля белого в свете зажигалки"}, 0.05f};

    void Tick(const Frame& frame) override {
        LookInHands();
        if (frame.role != Role::kSingle) lights_.Step(frame.now, 8, [&](Obj* light) { TakeOfOthers(light); });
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
            if (h.lighter) Whiten(h, light);
            ++i;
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
            if (h.painted && Same(hdrp::LightColor(light), h.wrote)) hdrp::SetLightColor(light, h.color);
        }
        held_.clear();
        lights_.Restart();
    }

private:
    struct Held {
        ManagedRef light, data;
        int32_t id;
        bool lighter;
        Borrowed<float> range, dimmer;
        bool painted = false;
        Color color{}, wrote{};
    };

    static bool Same(Color a, Color b) {
        return std::fabs(a.r - b.r) + std::fabs(a.g - b.g) + std::fabs(a.b - b.b) < 0.004f;
    }

    void Whiten(Held& h, Obj* light) {
        const Color now = hdrp::LightColor(light);
        if (!h.painted || !Same(now, h.wrote)) h.color = now;
        h.painted = true;
        h.wrote = Lerp(h.color, Color{1, 1, 1, h.color.a}, white);
        if (!Same(now, h.wrote)) hdrp::SetLightColor(light, h.wrote);
    }

    // What this player holds: the inventory knows the objects in both hands, and
    // the controller sits on the object itself.
    void LookInHands() {
        Obj* inventory = unity::OrNull(InventoryOf());
        if (!inventory) return;
        for (Obj* item : unity::ArrayItems(HandsOf.Get(inventory))) {
            Obj* object = item ? unity::OrNull(HeldObject.Get(item)) : nullptr;
            if (!object) continue;
            if (Obj* c = unity::GetComponent(object, Lighter)) Take(LighterLight.Get(c), nullptr, true);
            else if (Obj* f = unity::GetComponent(object, Flashlight)) Take(nullptr, FlashlightLight.Get(f), false);
            else if (Obj* torch = unity::GetComponent(object, Torch)) TakeTorch(torch);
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

    // What the others hold is on their bodies; every light says whose it is.
    void TakeOfOthers(Obj* light) {
        if (Obj* c = unity::GetComponentInParent(light, Lighter)) {
            if (LighterLight.Get(c) == light) Take(light, nullptr, true);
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
        if (!told_) {
            told_ = true;
            LOGI("better_lighter: %s reaches %.0f m instead of %.0f", lighter ? "the lighter" : "the light in the hand",
                 hdrp::Range(light) * reach, hdrp::Range(light));
        }
        held_.push_back(std::move(h));
    }

    unity::Scan lights_{Light, 4};
    std::vector<Held> held_;
    bool told_ = false;
};
SC_FEATURE(BetterLighter);

}  // namespace
}  // namespace sc
