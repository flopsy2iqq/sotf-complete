// Lamps that cast shadows, and small shadows around every light.
//
// Sun, moon, flashlight and the torch in the hand cast shadows in the game. The
// lamps a player builds do not: a bulb over a table shines through the table,
// through the floor and through the wall. And in the light of fires and lamps
// grass, stones and tools stand on the ground without the thin dark line that
// ties them to it: the contact shadows, which the picture already has for the
// sun, are off for them.
//
//  - With `high` the nearest lamp in the dark gets a real shadow, with `ultra` the
//    two nearest. The nearest fire has one from living_fire.
//  - The lights nearest to the camera get contact shadows: fires, lamps, and the
//    lighter or torch in the hand. They are worked out from the depth of the
//    picture, one short ray per pixel and light. The game's ray is made for the sun
//    and ends after 25 cm close to the eye; a fire stands low, and the shadow of a
//    stone in its light is long, so near a lamp the ray is twice as long.
//
// A shadow only takes light away, so no night gets brighter by this, and without a
// lamp a night has the game's own numbers.
#include <algorithm>
#include <map>
#include <vector>

#include "feature.h"
#include "hdrp.h"
#include "light_look.h"
#include "look_glow.h"
#include "look_lamps.h"

namespace sc {
namespace {

SC_BINDINGS("lamp_shadows");
SC_CLASS(HdLight, "UnityEngine.Rendering.HighDefinition", "HDAdditionalLightData");
SC_METHOD(NearPlane, HdLight, "System.Single get_shadowNearPlane()", float(Obj*));
SC_METHOD(SetNearPlane, HdLight, "System.Void set_shadowNearPlane(System.Single)", void(Obj*, float));
SC_METHOD(UpdateMode, HdLight, "UnityEngine.Rendering.HighDefinition.ShadowUpdateMode get_shadowUpdateMode()",
          int32_t(Obj*));
SC_ENUM(kEveryFrame, "UnityEngine.Rendering.HighDefinition.ShadowUpdateMode.EveryFrame", 0);
SC_CLASS(WithQuality, "UnityEngine.Rendering.HighDefinition", "VolumeComponentWithQuality");
SC_FIELD(Quality, WithQuality, "UnityEngine.Rendering.HighDefinition.ScalableSettingLevelParameter quality", Obj*);
SC_CLASS(Contact, "UnityEngine.Rendering.HighDefinition", "ContactShadows");
SC_FIELD(RayLength, Contact, "UnityEngine.Rendering.ClampedFloatParameter length", Obj*);
SC_FIELD(Opacity, Contact, "UnityEngine.Rendering.ClampedFloatParameter opacity", Obj*);
SC_FIELD(Thickness, Contact, "UnityEngine.Rendering.ClampedFloatParameter thicknessScale", Obj*);
SC_FIELD(RaySteps, Contact, "UnityEngine.Rendering.NoInterpClampedIntParameter m_SampleCount", Obj*);

constexpr float kReach = 18;       // metres from the camera
constexpr float kShadowReach = 11;
constexpr float kBulb = 0.22f;     // the bulb and its socket cast no shadow of their own

// How far the small shadows of lamps reach: a volume of the mod's own, as strong as
// the nearest lamp is near.
class LongerRays {
public:
    static constexpr float kPriority = 3;  // above those of caves, which set the same

    void Tick(const Frame& frame, float nearest) {
        const float wanted = nearest < kReach ? SmoothStep(InverseLerp(kReach, kReach / 2, nearest)) : 0.0f;
        weight_ = MoveTowards(weight_, wanted, frame.dt);
        if (weight_ <= 0) {
            if (volume_) Destroy();
            return;
        }
        if (!volume_ && !Create(frame)) return;
        volume_.SetWeight(weight_);
    }
    void Destroy() {
        volume_.Destroy();
        look_.Reset();
        weight_ = 0;
    }

private:
    bool Create(const Frame& frame) {
        if (frame.now < retry_) return false;
        retry_ = frame.now + 5;
        if (!volume_.Create("sotf-complete small shadows", kPriority, frame.camera)) return false;
        Obj* c = volume_.Add(Contact);
        if (!c) {
            volume_.Destroy();
            return false;
        }
        look_.Update(frame.now);
        const float length = std::min(look_.Below(kPriority, Contact, RayLength, 0.15f) * 2.2f, 1.0f);
        hdrp::Override(Quality.Get(c), int32_t{3});  // no level of the pipeline's settings: these numbers count
        hdrp::Override(RayLength.Get(c), length);
        hdrp::Override(Opacity.Get(c), 1.0f);
        hdrp::Override(Thickness.Get(c), std::max(look_.Below(kPriority, Contact, Thickness, 0.15f), 0.2f));
        hdrp::Override(RaySteps.Get(c), ByTier<int32_t>(frame.tier, 8, 8, 14, 24));
        if (!told_) {
            told_ = true;
            LOGI("lamp_shadows: near a lamp the small shadows are looked for over %.2f m", length);
        }
        return true;
    }

    hdrp::OwnVolume volume_;
    light::GameLook look_;
    float weight_ = 0;
    double retry_ = 0;
    bool told_ = false;
};

class LampShadows final : public Feature {
public:
    LampShadows()
        : Feature({.id = "lamp_shadows",
                   .section = "light",
                   .from = Tier::kHigh,
                   .title = {"Shadows of lamps", "Тени от ламп"},
                   .help = {"The nearest lamp you have built casts shadows in the dark, and grass, stones and tools get "
                            "small shadows in the light of fires, lamps, lighter and torch.",
                            "Ближняя построенная лампа отбрасывает в темноте тени, а у травы, камней и вещей появляются "
                            "мелкие тени от костров, ламп, зажигалки и факела."},
                   .bindings = &sc_bindings,
                   .needs = {hdrp::Ready, light::LookReady, look::LampsReady, look::GlowReady}}) {}

    Option<int> lamps{this, "lamps", {0, 1, 1, 2}, 0, 4,
                      {"How many lamps cast real shadows", "Сколько ламп отбрасывают настоящие тени"}};
    Option<int> fine{this, "small", {0, 2, 4, 8}, 0, 12,
                      {"How many lights cast small shadows", "Сколько огней дают мелкие тени"}};

    void Tick(const Frame& frame) override {
        lamps_.Step(frame, kReach);
        if (frame.now >= chooseAt_) {
            chooseAt_ = frame.now + 0.4;
            Choose(frame);
        }
        rays_.Tick(frame, nearest_);
        for (auto it = lit_.begin(); it != lit_.end();) {
            Lit& l = it->second;
            Obj* data = l.data.Get();
            if (!unity::Alive(data)) {
                it = lit_.erase(it);
                continue;
            }
            if (l.contact != l.contactWanted) Contact(l, data, l.contactWanted);
            Shade(l, data, frame.dt);
            if (!l.contact && !l.shadow && !l.contactWanted && !l.shadowWanted) it = lit_.erase(it);
            else ++it;
        }
    }

    void Reset() override {
        for (auto& [id, l] : lit_) {
            Obj* data = l.data.Get();
            if (!unity::Alive(data)) continue;
            if (l.contact) Contact(l, data, false);
            if (l.shadow) NoShadow(l, data);
        }
        lit_.clear();
        lamps_.Reset();
        rays_.Destroy();
        nearest_ = kReach;
        chooseAt_ = 0;
        dark_ = false;
    }

private:
    struct Lit {
        ManagedRef data;
        bool contactWanted = false, contact = false;
        bool contactValue = false, contactCounts = false;  // the game's own
        bool shadowWanted = false, shadow = false;
        float shade = 0, dimmer = 1, nearPlane = 0;
    };

    void Choose(const Frame& frame) {
        for (auto& [id, l] : lit_) l.contactWanted = l.shadowWanted = false;
        nearest_ = kReach;
        // By day a lamp is too weak to throw a shadow anybody sees. A step to and fro
        // in a doorway must not switch them on and off.
        dark_ = frame.night || frame.inCave || !frame.inOutsideWorld || frame.openness < (dark_ ? 0.6f : 0.45f);
        if (!dark_) return;
        // One that has a shadow keeps it until another is clearly nearer.
        std::vector<std::pair<float, look::Lamp*>> closest;
        int contacts = 0;
        for (look::Lamp& l : lamps_.All()) {
            if (!l.on) continue;
            if (contacts < fine) {
                ++contacts;
                Of(l).contactWanted = true;
                nearest_ = std::min(nearest_, l.away);
            }
            if (l.kind != look::LampKind::kElectric || l.away > kShadowReach) continue;
            const auto known = lit_.find(l.id);
            const bool has = known != lit_.end() && known->second.shadow;
            // What the game gives shadows itself, or draws only once, stays as it is.
            if (!has && (hdrp::CastsShadows(l.light.Get()) || UpdateMode(l.data.Get()) != kEveryFrame)) continue;
            closest.emplace_back(has ? l.away - 2 : l.away, &l);
        }
        std::sort(closest.begin(), closest.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        for (size_t i = 0; i < closest.size() && i < static_cast<size_t>(static_cast<int>(lamps)); ++i)
            Of(*closest[i].second).shadowWanted = true;
    }
    Lit& Of(const look::Lamp& lamp) {
        Lit& l = lit_[lamp.id];
        if (!l.data.Get()) l.data.Set(lamp.data.Get());
        return l;
    }

    void Contact(Lit& l, Obj* data, bool on) {
        const look::ContactSwitch s = look::ContactSwitchOf(data);
        l.contact = on;
        if (!s.value) return;
        if (on) {
            l.contactValue = *s.value;
            l.contactCounts = *s.counts;
            *s.value = *s.counts = true;
            if (!toldSmall_) {
                toldSmall_ = true;
                LOGI("lamp_shadows: small shadows around the first light");
            }
        } else {
            *s.value = l.contactValue;
            *s.counts = l.contactCounts;
        }
    }

    void Shade(Lit& l, Obj* data, float dt) {
        const float shade = MoveTowards(l.shade, l.shadowWanted ? 1.0f : 0.0f, dt / 0.8f);
        if (shade == l.shade) return;
        l.shade = shade;
        if (!l.shadow) {
            l.dimmer = hdrp::ShadowDimmer(data);
            l.nearPlane = NearPlane(data);
            SetNearPlane(data, std::max(l.nearPlane, kBulb));
            hdrp::SetShadowDimmer(data, 0);
            hdrp::SetShadows(data, true);
            l.shadow = true;
            if (!told_) {
                told_ = true;
                LOGI("lamp_shadows: the nearest lamp casts shadows, up to %.0f m", hdrp::Range(hdrp::LightOf(data)));
            }
        }
        if (shade > 0) hdrp::SetShadowDimmer(data, l.dimmer * shade);
        else NoShadow(l, data);
    }
    static void NoShadow(Lit& l, Obj* data) {
        l.shadow = false;
        l.shade = 0;
        hdrp::SetShadows(data, false);
        hdrp::SetShadowDimmer(data, l.dimmer);
        SetNearPlane(data, l.nearPlane);
    }

    look::Lamps lamps_;
    LongerRays rays_;
    std::map<int32_t, Lit> lit_;
    float nearest_ = kReach;  // metres to the nearest light with small shadows
    bool dark_ = false;
    double chooseAt_ = 0;
    bool told_ = false, toldSmall_ = false;
};
SC_FEATURE(LampShadows);

}  // namespace
}  // namespace sc
