// Fires that feel the wind, and shadows around the nearest one.
//
// The game's fires flicker already: LightFlicker moves the intensity between
// two values (in EV) along a noise. But the light stands still, calm weather
// and a storm look the same, and no fire casts a shadow. Here
//  - gusts press both values down, more in a stronger wind;
//  - the light sways a few centimetres, so that the shading around it moves;
//  - on a fast computer the nearest fire casts shadows when it is dark;
//  - the light of a campfire stands where its flames are. The game has it 20 cm
//    above the ground, where it burns out the first step and only grazes the
//    rest: a circle of 3 m. A metre up, the ground 3 to 6 m away gets four times
//    as much, and the spot under the fire far less. It costs nothing.
// The speed of the flicker is left alone: the game multiplies it with the time
// since the start, so changing it would make the light jump.
#include <vector>

#include "feature.h"
#include "hdrp.h"

namespace sc {
namespace {

SC_BINDINGS("living_fire");
SC_CLASS(Flicker, "Sons.Lighting", "LightFlicker");
SC_FIELD(FlickerLight, Flicker, "UnityEngine.Light _light", Obj*);
SC_CLASS(FlickerBase, "Sons.Lighting", "LightFlickerBase");
SC_FIELD(MinEv, FlickerBase, "System.Single _minIntensity", float);
SC_FIELD(MaxEv, FlickerBase, "System.Single _maxIntensity", float);
SC_FIELD(Speed, FlickerBase, "System.Single _flickerSpeed", float);
SC_CLASS(Light, "UnityEngine", "Light");
SC_METHOD(UsesTemperature, Light, "System.Boolean get_useColorTemperature()", bool(Obj*));
SC_METHOD(Temperature, Light, "System.Single get_colorTemperature()", float(Obj*));
SC_CLASS(Transform, "UnityEngine", "Transform");
SC_METHOD(LocalPosition, Transform, "UnityEngine.Vector3 get_localPosition()", Vec3(Obj*));
SC_METHOD(SetLocalPosition, Transform, "System.Void set_localPosition(UnityEngine.Vector3)", void(Obj*, Vec3));
SC_CLASS(HdLight, "UnityEngine.Rendering.HighDefinition", "HDAdditionalLightData");
SC_METHOD(NearPlane, HdLight, "System.Single get_shadowNearPlane()", float(Obj*));
SC_METHOD(SetNearPlane, HdLight, "System.Void set_shadowNearPlane(System.Single)", void(Obj*, float));
SC_METHOD(UpdateMode, HdLight, "UnityEngine.Rendering.HighDefinition.ShadowUpdateMode get_shadowUpdateMode()",
          int32_t(Obj*));
SC_ENUM(kEveryFrame, "UnityEngine.Rendering.HighDefinition.ShadowUpdateMode.EveryFrame", 0);

constexpr float kFar = 35;          // fires beyond this are left alone
constexpr float kShadowReach = 14;  // the nearest fire closer than this casts shadows
constexpr float kInHand = 1.3f;     // closer than this it is a torch in the hand
constexpr float kHearthSpeed = 1.5f;  // campfires and bonfires flicker at 1, torches, skulls and burning people at 2 to 4
constexpr float kHeadroom = 0.3f;   // between the raised light and what is above it
constexpr float kLogs = 0.4f;       // the wood of the fire itself is not a roof

class LivingFire final : public Feature {
public:
    LivingFire()
        : Feature({.id = "living_fire",
                   .section = "light",
                   .title = {"Living fire", "Живой огонь"},
                   .help = {"Fires duck and sway in the wind, and campfires light more of the ground around them. On a "
                            "fast computer the nearest fire casts shadows at night.",
                            "Огонь пригибается и колышется на ветру, а костёр освещает больше земли вокруг. На быстром "
                            "компьютере ближний костёр ночью отбрасывает тени."},
                   .bindings = &sc_bindings,
                   .needs = {hdrp::Ready}}) {}

    Option<float> wind{this, "wind", 1, 0, 2, {"How much the wind moves fires", "Как сильно ветер колышет огонь"}, 0.1f};
    Option<float> height{this, "height", 0.5f, 0, 2.5f,
                         {"Raise the light of campfires, in metres: a wider circle on the ground",
                          "Поднять свет костра, в метрах: круг на земле шире"}, 0.1f};
    Option<float> strength{this, "strength", 0, -2, 3,
                           {"Brighter fires, in exposure steps", "Насколько ярче огонь, ступеней"}, 0.1f};
    Choice shadows{this, "shadows", 1, {"off", "auto", "on"},
                   {"Shadows from the nearest fire", "Тени от ближнего огня"}};

    void Tick(const Frame& frame) override {
        // The flicker sits on the object of its light.
        lights_.Step(frame.now, 8, [&](Obj* light) {
            if (Obj* flicker = unity::GetComponent(light, Flicker)) Take(flicker);
        });
        time_ += frame.gameDt;
        if (frame.now >= sortAt_) {
            sortAt_ = frame.now + 0.5;
            Sort(frame);
        }
        // A fire under a roof or in a cave gets what comes through the openings.
        const float blow = Clamp01(frame.wind) * wind * (0.15f + 0.85f * frame.openness);
        for (Fire& f : fires_) {
            if (!f.close) continue;
            Obj* flicker = f.flicker.Get();
            Obj* transform = f.transform.Get();
            if (!unity::Alive(flicker) || !unity::Alive(transform)) continue;
            Blow(f, flicker, blow);
            f.lift = MoveTowards(f.lift, f.liftWanted, frame.dt * 1.5f);
            Sway(f, transform, blow);
            Shade(f, frame.dt);
        }
    }

    void Reset() override {
        for (Fire& f : fires_) PutBack(f);
        fires_.clear();
        lights_.Restart();
        sortAt_ = 0;
    }

private:
    struct Fire {
        ManagedRef flicker, transform, data;
        int32_t id;
        float seed;
        bool close = false, chosen = false, shadowOn = false;
        Borrowed<float> min, max;
        bool moved = false, hearth = false;
        Vec3 home{}, wrote{};
        Vec3 up{0, 1, 0};  // the world's, as the parent of the light sees it
        float lift = 0, liftWanted = 0;
        float shade = 0, dimmer = 1, nearPlane = 0;
    };

    // A burning thing, not a spark, a lamp or a stun gun.
    static bool IsFire(Obj* flicker, Obj* light) {
        if (Speed.Get(flicker) > 6 || MaxEv.Get(flicker) - MinEv.Get(flicker) > 3) return false;
        if (UsesTemperature(light)) return Temperature(light) < 3500;
        const Color c = hdrp::LightColor(light);
        return c.r > 1.8f * c.b;
    }

    void Take(Obj* flicker) {
        const int32_t id = unity::InstanceId(flicker);
        for (const Fire& known : fires_)
            if (known.id == id) return;
        Obj* light = FlickerLight.Get(flicker);
        if (!unity::Alive(light) || !IsFire(flicker, light)) return;
        Fire f;
        f.flicker.Set(flicker);
        f.transform.Set(unity::TransformOf(light));
        f.data.Set(hdrp::LightData(light));
        f.id = id;
        f.seed = static_cast<float>(static_cast<uint32_t>(id) % 997u) * 0.731f;
        f.hearth = Speed.Get(flicker) < kHearthSpeed && MaxEv.Get(flicker) > 13;
        fires_.push_back(std::move(f));
        if (!told_) {
            told_ = true;
            LOGI("living_fire: found the first fire, EV %.0f to %.0f", MinEv.Get(flicker), MaxEv.Get(flicker));
        }
    }

    // Which fires are near, and which one casts shadows.
    void Sort(const Frame& frame) {
        const bool dark = frame.night || frame.inCave || frame.openness < 0.4f;
        const bool shadowsOn = shadows == 2 || (shadows == 1 && frame.tier == Tier::kHigh && dark);
        size_t best = fires_.size();
        float bestDistance = kShadowReach;
        for (size_t i = 0; i < fires_.size();) {
            Fire& f = fires_[i];
            Obj* transform = f.transform.Get();
            if (!unity::Alive(f.flicker.Get()) || !unity::Alive(transform)) {
                fires_[i] = std::move(fires_.back());
                fires_.pop_back();
                continue;
            }
            float d = Distance(unity::Position(transform), frame.cameraPos);
            const bool close = d < kFar && unity::IsActive(transform);
            if (f.close && !close) PutBack(f);
            f.close = close;
            if (close && f.hearth) Raise(f, transform);
            if (shadowsOn && close && d > kInHand && Usable(f)) {
                if (f.chosen) d -= 2;  // not to and fro between two fires
                if (d < bestDistance) best = i, bestDistance = d;
            }
            ++i;
        }
        for (size_t i = 0; i < fires_.size(); ++i) fires_[i].chosen = i == best;
    }

    // How far the light may go up: a fireplace has a mantel, a hut a low roof.
    void Raise(Fire& f, Obj* transform) {
        const Quat r = unity::Rotation(unity::Parent(transform));
        f.up = Rotate({-r.x, -r.y, -r.z, r.w}, {0, 1, 0});
        f.liftWanted = height;
        if (height <= 0) return;
        if (!solid_) solid_ = unity::LayerMaskOf({"Default", "BasicCollider", "Prop", "Terrain"});
        const Vec3 foot = unity::Position(transform) + Vec3{0, kLogs - f.lift, 0};
        RaycastHit hit;
        if (unity::Raycast(foot, {0, 1, 0}, height + kHeadroom, solid_, &hit))
            f.liftWanted = std::clamp(kLogs + hit.distance - kHeadroom, 0.0f, static_cast<float>(height));
    }

    // A light the game itself gives shadows stays as it is. So do the skulls on
    // sticks: they are set up for one tiny shadow map that is drawn once.
    static bool Usable(const Fire& f) {
        Obj* data = f.data.Get();
        return f.shadowOn || (unity::Alive(data) && UpdateMode(data) == kEveryFrame &&
                              !hdrp::CastsShadows(hdrp::LightOf(data)));
    }

    void Blow(Fire& f, Obj* flicker, float blow) {
        // Gusts: slow waves of different length, 0..1, most of the time low.
        const float t = time_ + f.seed;
        const float wave = 0.5f + 0.25f * (std::sin(t * 2.1f) + std::sin(t * 5.3f + 1.7f));
        const float down = 1.1f * blow * wave * wave - strength;
        f.min.Update(MinEv.Get(flicker), [&](float base) { return base - down; }, [&](float v) { MinEv.Set(flicker, v); });
        f.max.Update(MaxEv.Get(flicker), [&](float base) { return base - down; }, [&](float v) { MaxEv.Set(flicker, v); });
    }

    void Sway(Fire& f, Obj* transform, float blow) {
        const Vec3 now = LocalPosition(transform);
        if (!f.moved || SqrDistance(now, f.wrote) > 1e-6f) f.home = now;  // the first time, or the game moved it
        f.moved = true;
        const float t = time_ * 3.1f + f.seed, size = 0.015f + 0.05f * blow;
        f.wrote = f.home + f.up * f.lift + Vec3{size * (std::sin(t) + 0.5f * std::sin(t * 2.3f + 1)),
                                0.6f * size * std::sin(t * 1.7f + 2),
                                size * (std::sin(t * 1.2f + 4) + 0.5f * std::sin(t * 2.9f))};
        SetLocalPosition(transform, f.wrote);
    }

    void Shade(Fire& f, float dt) {
        Obj* data = f.data.Get();
        const float shade = MoveTowards(f.shade, f.chosen ? 1.0f : 0.0f, dt / 0.8f);
        if (shade == f.shade || !unity::Alive(data)) return;
        f.shade = shade;
        if (!f.shadowOn) {
            f.dimmer = hdrp::ShadowDimmer(data);
            f.nearPlane = NearPlane(data);
            // What stands in the fire itself would put half the camp in the dark.
            SetNearPlane(data, std::max(f.nearPlane, 0.5f));
            hdrp::SetShadowDimmer(data, 0);
            hdrp::SetShadows(data, true);
            f.shadowOn = true;
            if (!toldShadow_) {
                toldShadow_ = true;
                LOGI("living_fire: the nearest fire casts shadows, up to %.0f m", hdrp::Range(hdrp::LightOf(data)));
            }
        }
        if (shade > 0) hdrp::SetShadowDimmer(data, f.dimmer * shade);
        else NoShadow(f, data);
    }

    static void NoShadow(Fire& f, Obj* data) {
        if (!f.shadowOn) return;
        f.shadowOn = false;
        f.shade = 0;
        hdrp::SetShadows(data, false);
        hdrp::SetShadowDimmer(data, f.dimmer);
        SetNearPlane(data, f.nearPlane);
    }

    static void PutBack(Fire& f) {
        if (Obj* flicker = f.flicker.Get(); unity::Alive(flicker)) {
            f.min.Restore(MinEv.Get(flicker), [&](float v) { MinEv.Set(flicker, v); });
            f.max.Restore(MaxEv.Get(flicker), [&](float v) { MaxEv.Set(flicker, v); });
        }
        if (Obj* t = f.transform.Get(); f.moved && unity::Alive(t) && SqrDistance(LocalPosition(t), f.wrote) < 1e-6f)
            SetLocalPosition(t, f.home);
        f.moved = false;
        f.lift = 0;
        if (Obj* data = f.data.Get(); unity::Alive(data)) NoShadow(f, data);
        f.chosen = f.close = false;
    }

    unity::Scan lights_{Light, 3};  // a new fire is found within three to five seconds
    std::vector<Fire> fires_;
    float time_ = 0;
    int32_t solid_ = 0;
    double sortAt_ = 0;
    bool told_ = false, toldShadow_ = false;
};
SC_FEATURE(LivingFire);

}  // namespace
}  // namespace sc
