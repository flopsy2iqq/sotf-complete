// The far parts of the sun's and the moon's shadow are drawn less often.
//
// The shadow of the sun is several maps, one behind the other. Only with four
// of them (Shadow quality Ultra, by day) does the game let the last two take
// turns, frame by frame; with two or three - High and Medium, and every night -
// UpdateShadowCascades draws all of them on every frame. The feature switches
// the same machinery of the game on for those too: the light goes to "on
// demand", and the game's own lists say how often each map is asked for. HDRP
// keeps placing the old map correctly under a moving camera. The nearest map
// is drawn on every frame, always.
//
// On low, small things far away also stop casting a shadow earlier, through
// the game's own table of distances per layer.
#include "feature.h"
#include "hdrp.h"

#include <array>
#include <vector>

#include "speed_rules.h"

namespace sc {
namespace {

SC_BINDINGS("shadow_cache");
SC_CLASS(Updater, "Sons.PostProcessing", "UpdateShadowCascades");
SC_FIELD(Rates, Updater, "System.Collections.Generic.List<System.Int32> _updateRate", Obj*);
SC_FIELD(Offsets, Updater, "System.Collections.Generic.List<System.Int32> _updateOffset", Obj*);
SC_FIELD(Data, Updater, "UnityEngine.Rendering.HighDefinition.HDAdditionalLightData _hdAdditionalLightData", Obj*);
SC_FIELD(Cascades, Updater, "System.Int32 _currentCascadeCount", int32_t);
SC_FIELD(TakesTurns, Updater, "System.Boolean _controlSubShadowMapRendering", bool);

// Knows the ones of the sun and of the moon.
SC_CLASS(PostProcessing, "Sons.PostProcessing", "PostProcessingManager");
SC_FIELD(PostInstance, PostProcessing, "static Sons.PostProcessing.PostProcessingManager _instance", Obj*);
SC_FIELD(OfSun, PostProcessing, "Sons.PostProcessing.UpdateShadowCascades _sunUpdateShadowCascades", Obj*);
SC_FIELD(OfMoon, PostProcessing, "Sons.PostProcessing.UpdateShadowCascades _moonUpdateShadowCascades", Obj*);

SC_CLASS(LightData, "UnityEngine.Rendering.HighDefinition", "HDAdditionalLightData");
SC_METHOD(UpdateMode, LightData, "UnityEngine.Rendering.HighDefinition.ShadowUpdateMode get_shadowUpdateMode()",
          int32_t(Obj*));
SC_METHOD(SetUpdateMode, LightData,
          "System.Void set_shadowUpdateMode(UnityEngine.Rendering.HighDefinition.ShadowUpdateMode)",
          void(Obj*, int32_t));
SC_ENUM(kEveryFrame, "UnityEngine.Rendering.HighDefinition.ShadowUpdateMode.EveryFrame", 0);
SC_ENUM(kOnDemand, "UnityEngine.Rendering.HighDefinition.ShadowUpdateMode.OnDemand", 2);

SC_CLASS(CullManager, "", "CullDistanceManager");
SC_FIELD(CullInstance, CullManager, "static CullDistanceManager Instance", Obj*);
SC_FIELD(CullAsset, CullManager, "CullDistanceSettings _settingsAsset", Obj*);
SC_CLASS(CullSettings, "", "CullDistanceSettings");
SC_FIELD(CullLayers, CullSettings, "System.Collections.Generic.List<LayerCullDistanceSetting> _settings", Obj*);
SC_CLASS(CullLayer, "", "LayerCullDistanceSetting");
SC_FIELD(LayerOf, CullLayer, "System.Int32 LayerIndex", int32_t);
SC_FIELD(ShadowDistance, CullLayer, "System.Single Shadows", float);

// Layers whose shadow makes the look of the land.
constexpr int32_t kTreeLayer = 7, kNeverCulledLayer = 13, kTerrainLayer = 26;

class ShadowCache final : public Feature {
public:
    ShadowCache()
        : Feature({.id = "shadow_cache",
                   .section = "speed",
                   .kind = Kind::kLocal,
                   .title = {"Far shadows less often", "Дальние тени реже"},
                   .help = {"The far part of the sun's and the moon's shadow is drawn on every second frame. Near "
                            "shadows stay as they are. With low quality it is every third or fourth, and small "
                            "things far away cast none",
                            "Дальняя часть теней от солнца и луны рисуется через кадр. Ближние тени не меняются. При "
                            "низком качестве — раз в три-четыре кадра, а мелочь вдали теней не отбрасывает"},
                   .bindings = &sc_bindings,
                   .needs = {hdrp::Ready}}) {}

    void Tick(const Frame& frame) override {
        if (frame.now >= lookAt_) {
            lookAt_ = frame.now + 1;
            if (Obj* post = unity::OrNull(PostInstance.Get()))
                for (Obj* updater : {OfSun.Get(post), OfMoon.Get(post)})
                    if (unity::Alive(updater)) Take(updater);
        }
        for (size_t i = 0; i < lights_.size();) {
            Obj* updater = lights_[i].object.Get();
            if (!unity::Alive(updater)) {
                lights_[i] = std::move(lights_.back());
                lights_.pop_back();
                continue;
            }
            Turn(lights_[i], updater, frame.tier);
            ++i;
        }
        if (frame.now >= layersAt_) {
            layersAt_ = frame.now + 1;
            Layers(frame.tier == Tier::kLow ? speed::kLowShadowReach : 1.0f);
        }
    }

    void Reset() override {
        for (Light& light : lights_) {
            Obj* updater = light.object.Get();
            if (!unity::Alive(updater)) continue;
            GiveBack(light, updater);
            const auto rates = unity::ListItems<int32_t>(Rates.Get(updater));
            const auto offsets = unity::ListItems<int32_t>(Offsets.Get(updater));
            for (size_t i = 0; i < 4; ++i) {
                if (i < rates.size()) light.rate[i].Restore(rates[i], [&](int32_t v) { rates[i] = v; });
                if (i < offsets.size()) light.offset[i].Restore(offsets[i], [&](int32_t v) { offsets[i] = v; });
            }
        }
        lights_.clear();
        lookAt_ = 0;
        for (Layer& layer : layers_) {
            float* distance = ShadowDistance.In(layer.object.Get());
            if (distance) layer.distance.Restore(*distance, [&](float v) { *distance = v; });
        }
        layers_.clear();
        layersAt_ = 0;
    }

private:
    struct Light {
        ManagedRef object;  // UpdateShadowCascades, on the sun and on the moon
        int32_t id = 0;
        bool ours = false;  // it takes turns because of the feature
        std::array<Borrowed<int32_t>, 4> rate, offset;
    };
    struct Layer {
        ManagedRef object;  // LayerCullDistanceSetting: plain C#
        Borrowed<float> distance;
    };

    void Take(Obj* updater) {
        const int32_t id = unity::InstanceId(updater);
        for (const Light& known : lights_)
            if (known.id == id) return;
        Light& light = lights_.emplace_back();
        light.object.Set(updater);
        light.id = id;
    }

    void Turn(Light& light, Obj* updater, Tier tier) {
        Obj* data = Data.Get(updater);
        if (!unity::Alive(data)) return;
        const int32_t cascades = Cascades.Get(updater);  // 0 while the light is dimmed out
        const bool several = cascades >= 2 && cascades <= 4;
        const speed::ShadowRates wanted = several ? speed::ShadowRatesFor(tier, cascades) : speed::ShadowRates{};
        const auto rates = unity::ListItems<int32_t>(Rates.Get(updater));
        const auto offsets = unity::ListItems<int32_t>(Offsets.Get(updater));
        if (rates.size() < 4 || offsets.size() < 4) return;  // another scene than the one this was read from
        for (size_t i = 0; i < 4; ++i) {
            light.rate[i].Update(
                rates[i], [&](int32_t game) { return several ? wanted.rate[i] : game; },
                [&](int32_t v) { rates[i] = v; });
            light.offset[i].Update(
                offsets[i], [&](int32_t game) { return several ? wanted.offset[i] : game; },
                [&](int32_t v) { offsets[i] = v; });
        }
        // The game puts the light back to every frame when the day, the dusk
        // or the night begins and when the player changes a setting, so this is
        // looked at on every tick. A light without shadows cannot be put on
        // demand: HDRP would not register it.
        if (several && cascades < 4 && hdrp::CastsShadows(hdrp::LightOf(data))) {
            if (UpdateMode(data) == kOnDemand && TakesTurns.Get(updater)) return;
            SetUpdateMode(data, kOnDemand);
            TakesTurns.Set(updater, true);
            light.ours = true;
            if (!told_) {
                told_ = true;
                const int32_t last = cascades - 1;
                LOGI("shadow_cache: %d shadow maps, the farthest is drawn every %d frames", cascades,
                     wanted.rate[static_cast<size_t>(last)]);
            }
        } else {
            GiveBack(light, updater);
        }
    }

    void GiveBack(Light& light, Obj* updater) {
        if (!light.ours) return;
        light.ours = false;
        if (Cascades.Get(updater) > 3) return;  // now the game itself wants it so
        TakesTurns.Set(updater, false);
        Obj* data = Data.Get(updater);
        if (unity::Alive(data) && UpdateMode(data) == kOnDemand) SetUpdateMode(data, kEveryFrame);
    }

    void Layers(float factor) {
        if (factor == 1.0f && layers_.empty()) return;
        Obj* manager = unity::OrNull(CullInstance.Get());
        Obj* asset = manager ? unity::OrNull(CullAsset.Get(manager)) : nullptr;
        if (!asset) return;
        for (Obj* setting : unity::ListItems(CullLayers.Get(asset))) {
            const int32_t layer = LayerOf.Get(setting);
            float* distance = ShadowDistance.In(setting);
            // 0 means "as far as shadows go".
            if (!distance || layer == kTreeLayer || layer == kNeverCulledLayer || layer == kTerrainLayer) continue;
            Find(setting).distance.Update(
                *distance, [&](float game) { return game * factor; }, [&](float v) { *distance = v; });
        }
    }

    Layer& Find(Obj* setting) {
        for (Layer& layer : layers_)
            if (layer.object.Get() == setting) return layer;
        Layer& layer = layers_.emplace_back();
        layer.object.Set(setting);
        return layer;
    }

    double lookAt_ = 0;
    std::vector<Light> lights_;
    std::vector<Layer> layers_;
    double layersAt_ = 0;
    bool told_ = false;
};
SC_FEATURE(ShadowCache);

}  // namespace
}  // namespace sc
