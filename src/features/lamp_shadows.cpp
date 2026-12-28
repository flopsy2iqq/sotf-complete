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
//    picture, one short ray per pixel and light.
//
// A shadow only takes light away, so no night gets brighter by this.
#include <algorithm>
#include <map>
#include <stdexcept>
#include <vector>

#include "feature.h"
#include "hdrp.h"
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
SC_METHOD(ContactSetting, HdLight,
          "UnityEngine.Rendering.HighDefinition.BoolScalableSettingValue get_useContactShadow()", Obj*(Obj*));

constexpr float kReach = 18;       // metres from the camera
constexpr float kShadowReach = 11;
constexpr float kBulb = 0.22f;     // the bulb and its socket cast no shadow of their own

// "Use contact shadows" of a light is a small object: a value of its own, whether
// that one counts, and a level of the pipeline's settings, which are all off. Its
// fields belong to a generic class, so they are looked up on the object.
struct ContactSwitch {
    bool* value = nullptr;
    bool* counts = nullptr;
};
ContactSwitch SwitchOf(Obj* data) {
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
                   .needs = {hdrp::Ready, look::LampsReady}}) {}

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
        chooseAt_ = 0;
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
        // By day a lamp is too weak to throw a shadow anybody sees.
        const bool dark = frame.night || frame.inCave || !frame.inOutsideWorld || frame.openness < 0.5f;
        if (!dark) return;
        // One that has a shadow keeps it until another is clearly nearer.
        std::vector<std::pair<float, look::Lamp*>> closest;
        int contacts = 0;
        for (look::Lamp& l : lamps_.All()) {
            if (!l.on) continue;
            if (contacts < fine) {
                ++contacts;
                Of(l).contactWanted = true;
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
        const ContactSwitch s = SwitchOf(data);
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
    std::map<int32_t, Lit> lit_;
    double chooseAt_ = 0;
    bool told_ = false, toldSmall_ = false;
};
SC_FEATURE(LampShadows);

}  // namespace
}  // namespace sc
