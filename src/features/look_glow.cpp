#include "look_glow.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "bind.h"
#include "hdrp.h"
#include "sky_fx.h"

namespace sc::look {
namespace {

SC_BINDINGS("look: glow");
SC_CLASS(HdLight, "UnityEngine.Rendering.HighDefinition", "HDAdditionalLightData");
SC_METHOD(SetSpecular, HdLight, "System.Void set_affectSpecular(System.Boolean)", void(Obj*, bool));
SC_METHOD(SetSize, HdLight, "System.Void SetAreaLightSize(UnityEngine.Vector2)", void(Obj*, Vec2));
SC_METHOD(ContactSetting, HdLight,
          "UnityEngine.Rendering.HighDefinition.BoolScalableSettingValue get_useContactShadow()", Obj*(Obj*));
SC_ENUM(kRectangle, "UnityEngine.Rendering.HighDefinition.HDLightTypeAndShape.RectangleArea", 5);

constexpr float kSeen = 45;  // metres from the camera; farther away it is not worth its time

bool Differs(float a, float b, float part) { return std::fabs(a - b) > part * std::max(std::fabs(a), 1e-4f); }

}  // namespace

bool GlowReady(std::string* error) {
    return hdrp::Ready(error) && sky::Ready(error) && sc_bindings.Resolve(error);
}

// The fields belong to a generic class, so they are looked up on the object.
ContactSwitch ContactSwitchOf(Obj* data) {
    Obj* setting = ContactSetting(data);
    if (!setting) return {};
    static FieldInfo value, counts;
    static int of = -1;
    const Il2CppApi& api = Il2CppApi::Get();
    if (of != api.Generation()) {
        std::string why;
        if (!api.FindField(api.ClassOf(setting), "m_Override", "System.Boolean", false, &value, &why) ||
            !api.FindField(api.ClassOf(setting), "m_UseOverride", "System.Boolean", false, &counts, &why))
            throw std::runtime_error(why);
        of = api.Generation();
    }
    constexpr int kHeader = static_cast<int>(sizeof(void*) * 2);
    if (value.offset < kHeader || counts.offset < kHeader) throw std::runtime_error("the contact shadow setting has no place");
    auto* bytes = reinterpret_cast<uint8_t*>(setting);
    return {reinterpret_cast<bool*>(bytes + value.offset), reinterpret_cast<bool*>(bytes + counts.offset)};
}

bool Glow::Create(Shape shape, bool smallShadows) {
    Destroy();
    Obj* made = object_.Create("sotf-complete bounce");
    Obj* data = made ? hdrp::AddLight(made, shape == Shape::kBall ? hdrp::kPoint : kRectangle) : nullptr;
    Obj* light = data ? hdrp::LightOf(data) : nullptr;
    if (!light) {
        Destroy();
        return false;
    }
    shape_ = shape;
    data_.Set(data);
    light_.Set(light);
    hdrp::SetShadows(data, false);
    hdrp::SetDimmers(data, 1, 0);
    hdrp::SetFadeDistance(data, kSeen, 0);
    SetSpecular(data, false);
    if (smallShadows)
        if (const ContactSwitch s = ContactSwitchOf(data); s.value) *s.value = *s.counts = true;
    return true;
}

void Glow::Common(float range, Color linear) {
    if (Differs(range, range_, 0.02f)) hdrp::SetRange(data_.Get(), range_ = range);
    if (std::fabs(linear.r - color_.r) + std::fabs(linear.g - color_.g) + std::fabs(linear.b - color_.b) > 0.01f) {
        color_ = linear;
        const auto gamma = [](float v) { return std::pow(std::max(v, 0.0f), 1 / 2.2f); };
        hdrp::SetLightColor(light_.Get(), {gamma(linear.r), gamma(linear.g), gamma(linear.b), 1});
    }
}

void Glow::Ball(Vec3 at, float range, Color linear, float candela) {
    if (!object_ || !unity::Alive(light_.Get())) return;
    if (SqrDistance(at, at_) > 1e-6f || power_ < 0) unity::SetPosition(object_.Transform(), at_ = at);
    Common(range, linear);
    if (Differs(candela, power_, 0.003f)) hdrp::SetIntensity(light_.Get(), power_ = candela);
}

void Glow::Sheet(Vec3 at, Vec3 normal, float side, float range, Color linear, float lumen) {
    if (!object_ || !unity::Alive(light_.Get())) return;
    if (SqrDistance(at, at_) + SqrDistance(normal, normal_) > 1e-6f) {
        const Vec3 right = std::fabs(normal.y) > 0.9f ? Vec3{1, 0, 0} : Cross({0, 1, 0}, normal);
        unity::SetPose(object_.Transform(), at_ = at, sky::Facing(normal_ = normal, right));
    }
    Common(range, linear);
    if (Differs(side, side_, 0.05f)) {
        side_ = side;
        SetSize(data_.Get(), {side, side});
        power_ = -1;  // the pipeline has set its own value for the new size
    }
    // What the renderer takes for a square is its luminance.
    const float nits = lumen / (3.14159f * side_ * side_);
    if (Differs(nits, power_, 0.003f)) hdrp::SetIntensity(light_.Get(), power_ = nits);
}

void Glow::Destroy() {
    object_.Destroy();
    light_.Reset(), data_.Reset();
    at_ = normal_ = {};
    color_ = {};
    range_ = side_ = 0;
    power_ = -1;
}

}  // namespace sc::look
