// Shadows that reach further on a computer that can afford it.
//
// With the shadow quality on High the shadows of the sun end 150 m from the
// player, those of the moon at 180 m, and trees beyond stand on bare light
// ground. Here they go on to 1.5 times that. The game cuts the distance into
// cascades, each with a map of its own; the splits are fractions of the
// distance, so they are made smaller by the same factor. The close cascades
// then cover the same ground as before and stay exactly as sharp, and only the
// last one gets longer.
//
// The softness of an edge is not touched: it comes from the filter that is
// compiled into the game's shaders.
#include "feature.h"
#include "light_look.h"

namespace sc {
namespace {

SC_BINDINGS("soft_shadows");
SC_CLASS(Manager, "Sons.PostProcessing", "PostProcessingManager");
SC_FIELD(ManagerInstance, Manager, "static Sons.PostProcessing.PostProcessingManager _instance", Obj*);
SC_FIELD(TwilightVolume, Manager, "UnityEngine.Rendering.Volume _shadowTwilightVolume", Obj*);
SC_FIELD(NightVolume, Manager, "UnityEngine.Rendering.Volume _shadowNightVolume", Obj*);
SC_CLASS(Volume, "UnityEngine.Rendering", "Volume");
SC_FIELD(Weight, Volume, "System.Single weight", float);
SC_CLASS(Shadows, "UnityEngine.Rendering.HighDefinition", "HDShadowSettings");
SC_FIELD(MaxDistance, Shadows, "UnityEngine.Rendering.NoInterpMinFloatParameter maxShadowDistance", Obj*);
SC_FIELD(Cascades, Shadows, "UnityEngine.Rendering.NoInterpClampedIntParameter cascadeShadowSplitCount", Obj*);
SC_FIELD(Split0, Shadows, "UnityEngine.Rendering.HighDefinition.CascadePartitionSplitParameter cascadeShadowSplit0",
         Obj*);
SC_FIELD(Split1, Shadows, "UnityEngine.Rendering.HighDefinition.CascadePartitionSplitParameter cascadeShadowSplit1",
         Obj*);
SC_FIELD(Split2, Shadows, "UnityEngine.Rendering.HighDefinition.CascadePartitionSplitParameter cascadeShadowSplit2",
         Obj*);

constexpr float kFarthest = 400;  // what the game itself uses at the most, on Ultra

class SoftShadows final : public Feature {
public:
    SoftShadows()
        : Feature({.id = "soft_shadows",
                   .section = "light",
                   .title = {"Shadows reach further", "Тени видны дальше"},
                   .help = {"On a fast computer trees further away cast shadows too. Close shadows stay as sharp.",
                            "На быстром компьютере тени отбрасывают и далёкие деревья. Ближние тени остаются такими "
                            "же чёткими."},
                   .interval = 0.25f,
                   .bindings = &sc_bindings,
                   .needs = {light::LookReady}}) {}

    Option<float> distance{this, "distance", 1.5f, 1, 2.5f,
                           {"How much further than the game's setting", "Во сколько раз дальше, чем в настройках игры"}, 0.1f};

    void Tick(const Frame& frame) override {
        Obj* game = frame.tier == Tier::kHigh && frame.inOutsideWorld ? GameSettings() : nullptr;
        const float reach = game ? hdrp::Value<float>(MaxDistance.Get(game)) : 0;
        const float factor = reach > 1 ? std::min(static_cast<float>(distance), kFarthest / reach) : 1;
        if (factor <= 1.01f) {
            if (frame.tier != Tier::kHigh && !toldIdle_) {
                toldIdle_ = true;
                LOGI("soft_shadows: only for a fast computer, nothing changes on this one");
            }
            volume_.SetWeight(0);
            return;
        }
        if (!volume_ && !Start(frame, reach, factor)) return;
        Obj* own = own_.Get();
        hdrp::Override(MaxDistance.Get(own), reach * factor);
        // Of n cascades only the first n - 1 have a split.
        const int32_t cascades = hdrp::Value<int32_t>(Cascades.Get(game));
        const Field<Obj*, false>* splits[] = {&Split0, &Split1, &Split2};
        for (int i = 0; i < 3; ++i) {
            Obj* to = splits[i]->Get(own);
            if (i < cascades - 1) hdrp::Override(to, hdrp::Value<float>(splits[i]->Get(game)) / factor);
            else hdrp::ClearOverride(to);
        }
        volume_.SetWeight(1);
    }

    void Reset() override {
        volume_.Destroy();
        own_.Reset();
    }

private:
    // The settings that apply now. Their parameters do not blend: the volume of
    // the highest priority with any weight wins, twilight before night before day.
    static Obj* GameSettings() {
        Obj* manager = unity::OrNull(ManagerInstance.Get());
        if (!manager) return nullptr;
        for (Obj* volume : {TwilightVolume.Get(manager), NightVolume.Get(manager)}) {
            if (!unity::Alive(volume) || !unity::IsActive(volume) || Weight.Get(volume) <= 0) continue;
            Obj* settings = light::ActiveComponent(volume, Shadows);
            if (settings && hdrp::Overridden(MaxDistance.Get(settings))) return settings;
        }
        return light::ActiveComponent(light::BaseVolume(), Shadows);
    }

    bool Start(const Frame& frame, float reach, float factor) {
        if (!volume_.Create("sotf-complete shadows", -5, frame.camera)) return false;
        own_.Set(volume_.Add(Shadows));
        if (!told_) {
            told_ = true;
            LOGI("soft_shadows: shadows reach %.0f m instead of %.0f", reach * factor, reach);
        }
        return true;
    }

    hdrp::OwnVolume volume_;
    ManagedRef own_;
    bool told_ = false, toldIdle_ = false;
};
SC_FEATURE(SoftShadows);

}  // namespace
}  // namespace sc
