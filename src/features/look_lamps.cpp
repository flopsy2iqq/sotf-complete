#include "look_lamps.h"

#include <algorithm>
#include <cmath>

#include "bind.h"
#include "hdrp.h"
#include "light_look.h"

namespace sc::look {
namespace {

SC_BINDINGS("look: lamps");
SC_CLASS(Light, "UnityEngine", "Light");
SC_METHOD(TypeOf, Light, "UnityEngine.LightType get_type()", int32_t(Obj*));
SC_METHOD(UsesTemperature, Light, "System.Boolean get_useColorTemperature()", bool(Obj*));
SC_METHOD(Temperature, Light, "System.Single get_colorTemperature()", float(Obj*));
SC_ENUM(kSpot, "UnityEngine.LightType.Spot", 0);
SC_ENUM(kPointLight, "UnityEngine.LightType.Point", 2);
SC_CLASS(Mathf, "UnityEngine", "Mathf");
SC_METHOD(TemperatureColor, Mathf, "static UnityEngine.Color CorrelatedColorTemperatureToRGB(System.Single)",
          Color(float));

SC_CLASS(Flicker, "Sons.Lighting", "LightFlicker");
SC_CLASS(FlickerBase, "Sons.Lighting", "LightFlickerBase");
SC_FIELD(MinEv, FlickerBase, "System.Single _minIntensity", float);
SC_FIELD(MaxEv, FlickerBase, "System.Single _maxIntensity", float);
SC_FIELD(Speed, FlickerBase, "System.Single _flickerSpeed", float);
SC_CLASS(ElectricLight, "Sons.Electricity", "ElectricLight");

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

// The same rule as in living_fire: a burning thing, not a spark or a stun gun.
bool Burns(Obj* flicker, Obj* light) {
    if (Speed.Get(flicker) > 6 || MaxEv.Get(flicker) - MinEv.Get(flicker) > 3) return false;
    if (UsesTemperature(light)) return Temperature(light) < 3500;
    const Color c = hdrp::LightColor(light);
    return c.r > 1.8f * c.b;
}

float Linear(float gamma) { return std::pow(std::max(gamma, 0.0f), 2.2f); }

Color ShineOf(Obj* light) {
    const Color c = hdrp::LightColor(light);
    Color out{Linear(c.r), Linear(c.g), Linear(c.b), 1};
    if (UsesTemperature(light)) {
        const Color t = TemperatureColor(Temperature(light));
        out.r *= t.r, out.g *= t.g, out.b *= t.b;
    }
    const float most = std::max({out.r, out.g, out.b});
    if (most <= 0) return {1, 1, 1, 1};
    return {out.r / most, out.g / most, out.b / most, 1};
}

}  // namespace

bool LampsReady(std::string* error) { return hdrp::Ready(error) && sc_bindings.Resolve(error); }

Lamps::Lamps() : scan_(Light, 3) {}

void Lamps::Step(const Frame& frame, float reach) {
    scan_.Step(frame.now, 8, [&](Obj* light) {
        const int32_t id = unity::InstanceId(light);
        if (others_.contains(id)) return;
        for (const Lamp& known : lamps_)
            if (known.id == id) return;
        if (Obj* flicker = unity::GetComponent(light, Flicker); flicker && Burns(flicker, light)) Take(light, LampKind::kFire);
        else if (unity::GetComponentInParent(light, ElectricLight)) Take(light, LampKind::kElectric);
        else others_.insert(id);
    });
    if (frame.now >= handsAt_) {
        handsAt_ = frame.now + 0.3;
        LookInHands();
    }
    if (frame.now >= sortAt_) {
        sortAt_ = frame.now + 0.4;
        Sort(frame, reach);
    }
    for (Lamp& l : lamps_) {
        if (!l.on) continue;
        Obj* light = l.light.Get();
        Obj* transform = l.transform.Get();
        l.on = unity::Alive(light) && unity::Alive(transform);
        if (!l.on) continue;
        l.candela = hdrp::Intensity(light);
        l.at = unity::Position(transform);
    }
}

void Lamps::Sort(const Frame& frame, float reach) {
    std::erase_if(lamps_, [](const Lamp& l) { return !unity::Alive(l.light.Get()) || !unity::Alive(l.transform.Get()); });
    for (Lamp& l : lamps_) {
        Obj* light = l.light.Get();
        l.away = Distance(unity::Position(l.transform.Get()), frame.cameraPos);
        // An electric light without power is switched off or stands at 0.
        l.on = l.away < reach && unity::Enabled(light) && unity::IsActive(light) && hdrp::Intensity(light) > 1;
        if (!l.on) continue;
        l.range = hdrp::Range(light);
        l.color = ShineOf(light);
    }
    std::stable_sort(lamps_.begin(), lamps_.end(), [](const Lamp& a, const Lamp& b) { return a.away < b.away; });
}

// The inventory knows the objects in both hands; the controller sits on the
// object itself, and the lights of a torch come with its flames.
void Lamps::LookInHands() {
    Obj* inventory = unity::OrNull(InventoryOf());
    if (!inventory) return;
    for (Obj* item : unity::ArrayItems(HandsOf.Get(inventory))) {
        Obj* object = item ? unity::OrNull(HeldObject.Get(item)) : nullptr;
        if (!object) continue;
        if (Obj* c = unity::GetComponent(object, Lighter)) {
            Take(LighterLight.Get(c), LampKind::kInHand);
        } else if (Obj* f = unity::GetComponent(object, Flashlight)) {
            Obj* data = FlashlightLight.Get(f);
            Take(unity::Alive(data) ? hdrp::LightOf(data) : nullptr, LampKind::kInHand);
        } else if (Obj* torch = unity::GetComponent(object, Torch)) {
            Obj* flicker = unity::GetComponentInChildren(torch, Flicker);
            Take(flicker ? unity::GetComponent(flicker, Light) : nullptr, LampKind::kInHand);
        }
    }
}

void Lamps::Take(Obj* light, LampKind kind) {
    if (!unity::Alive(light)) return;
    const int32_t id = unity::InstanceId(light);
    for (Lamp& known : lamps_) {
        if (known.id != id) continue;
        if (kind == LampKind::kInHand) known.kind = kind;  // the search of all lights found it first
        return;
    }
    const int32_t type = TypeOf(light);
    Obj* data = type == kSpot || type == kPointLight ? hdrp::LightData(light) : nullptr;
    if (!data) {
        others_.insert(id);
        return;
    }
    Lamp& l = lamps_.emplace_back();
    l.light.Set(light);
    l.data.Set(data);
    l.transform.Set(unity::TransformOf(light));
    l.id = id;
    l.kind = kind;
    l.spot = type == kSpot;
    l.away = 1e9f;
    sortAt_ = 0;
}

void Lamps::Reset() {
    lamps_.clear();
    others_.clear();
    scan_.Restart();
    handsAt_ = sortAt_ = 0;
}

float ExposureHere(const Frame& frame) {
    if (frame.inCave || !frame.inOutsideWorld) return 5;
    // What the game shows in the open: about 5.5 under the moon, 13.5 at noon.
    const float day = frame.night ? 0 : SmoothStep(InverseLerp(-4, 14, light::LightElevation()));
    return Lerp(Lerp(5.5f, 9.5f, day), Lerp(5.5f, 13.5f, day), frame.openness);
}

float OnScreen(float candela, float exposure) {
    const float s = std::max(candela, 0.0f) / (3.1416f * 1.2f * std::exp2(exposure));
    return s / (1 + s);
}

}  // namespace sc::look
