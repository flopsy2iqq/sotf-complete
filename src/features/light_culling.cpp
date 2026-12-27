// Lamps far away, and their shadows, are left out.
//
// HDRP fades every light out at its fade distance, its shadow at the shadow
// fade distance and its glow in the fog at a third one, smoothly, and does no
// work for it beyond them. The game never set these for its lamps: nearly all
// of them have HDRP's default of 10 km. So a lantern half a kilometre away is
// prepared on every frame, and if it casts a shadow, six shadow maps are drawn
// for it. The feature lowers the three distances, by how far the lamp shines;
// it never raises one.
#include "feature.h"
#include "hdrp.h"

#include <unordered_map>

#include "speed_rules.h"

namespace sc {
namespace {

SC_BINDINGS("light_culling");
SC_CLASS(LightData, "UnityEngine.Rendering.HighDefinition", "HDAdditionalLightData");
SC_METHOD(Fade, LightData, "System.Single get_fadeDistance()", float(Obj*));
SC_METHOD(SetFade, LightData, "System.Void set_fadeDistance(System.Single)", void(Obj*, float));
SC_METHOD(FogFade, LightData, "System.Single get_volumetricFadeDistance()", float(Obj*));
SC_METHOD(SetFogFade, LightData, "System.Void set_volumetricFadeDistance(System.Single)", void(Obj*, float));
SC_METHOD(ShadowFade, LightData, "System.Single get_shadowFadeDistance()", float(Obj*));
SC_METHOD(SetShadowFade, LightData, "System.Void set_shadowFadeDistance(System.Single)", void(Obj*, float));
SC_CLASS(Light, "UnityEngine", "Light");
SC_METHOD(TypeOf, Light, "UnityEngine.LightType get_type()", int32_t(Obj*));
SC_ENUM(kDirectional, "UnityEngine.LightType.Directional", 1);

class LightCulling final : public Feature {
public:
    LightCulling()
        : Feature({.id = "light_culling",
                   .section = "speed",
                   .kind = Kind::kLocal,
                   .title = {"Skip lamps far away", "Пропускать дальние лампы"},
                   .help = {"Lamps fade out where they would be a dot, and their shadows and their glow in the fog a "
                            "little earlier. The game computes every lamp up to ten kilometres away",
                            "Лампы гаснут там, где их почти не видно, а их тени и свечение в тумане — чуть раньше. "
                            "Игра считает каждую лампу за десять километров"},
                   .interval = 0.1f,
                   .bindings = &sc_bindings,
                   .needs = {hdrp::Ready}}) {}

    void Tick(const Frame& frame) override {
        const bool done = scan_.Step(frame.now, 12, [&](Obj* light) { Shorten(light, frame.tier); });
        if (done && !told_ && !lamps_.empty()) {
            told_ = true;
            LOGI("light_culling: %zu lamps fade out in the distance", lamps_.size());
        }
        // Lamps that are gone, now and then.
        if (done && ++passes_ % 20 == 0)
            std::erase_if(lamps_, [](const auto& lamp) { return !unity::Alive(unity::FromInstanceId(lamp.first)); });
    }

    void Reset() override {
        for (auto& [id, lamp] : lamps_) {
            Obj* data = unity::FromInstanceId(id);
            if (!unity::Alive(data)) continue;
            lamp.light.Restore(Fade(data), [&](float v) { SetFade(data, v); });
            lamp.shadow.Restore(ShadowFade(data), [&](float v) { SetShadowFade(data, v); });
            lamp.fog.Restore(FogFade(data), [&](float v) { SetFogFade(data, v); });
        }
        lamps_.clear();
        scan_.Restart();
        passes_ = 0;
    }

private:
    struct Lamp {
        Borrowed<float> light, shadow, fog;
    };

    void Shorten(Obj* light, Tier tier) {
        if (TypeOf(light) == kDirectional) return;
        Obj* data = hdrp::LightData(light);
        if (!data) return;
        const speed::LightReach reach = speed::LightReachFor(tier, hdrp::Range(light));
        Lamp& lamp = lamps_[unity::InstanceId(data)];
        const auto lower = [](float to) { return [to](float game) { return std::min(game, to); }; };
        lamp.light.Update(Fade(data), lower(reach.light), [&](float v) { SetFade(data, v); });
        lamp.shadow.Update(ShadowFade(data), lower(reach.shadow), [&](float v) { SetShadowFade(data, v); });
        lamp.fog.Update(FogFade(data), lower(reach.volumetric), [&](float v) { SetFogFade(data, v); });
    }

    unity::Scan scan_{Light, 10};
    std::unordered_map<int32_t, Lamp> lamps_;  // by the instance id of the light data
    int passes_ = 0;
    bool told_ = false;
};
SC_FEATURE(LightCulling);

}  // namespace
}  // namespace sc
