// The ripples on the sea are computed in full only close to the sea.
//
// The game's water (Crest) simulates the waves that swimmers and boats make in
// five squares around the camera, three steps per frame, wherever the player
// is: on a mountain and in the middle of the forest too. High above the water
// one step is enough to keep it going.
#include "feature.h"

namespace sc {
namespace {

SC_BINDINGS("ripple_sim");
SC_CLASS(Ocean, "Crest", "OceanRenderer");
SC_FIELD(OceanInstance, Ocean, "static Crest.OceanRenderer <Instance>k__BackingField", Obj*);
SC_FIELD(HeightAboveWater, Ocean, "System.Single <ViewerHeightAboveWater>k__BackingField", float);
SC_FIELD(RippleSettings, Ocean, "Crest.SimSettingsWave _simSettingsDynamicWaves", Obj*);
SC_CLASS(WaveSettings, "Crest", "SimSettingsWave");
SC_FIELD(MaxSteps, WaveSettings, "System.Int32 _maxSimStepsPerFrame", int32_t);

constexpr float kFar = 12, kFarOnLow = 5;  // metres above the water
constexpr float kBack = 3;                 // so many lower it is near again

class RippleSim final : public Feature {
public:
    RippleSim()
        : Feature({.id = "ripple_sim",
                   .section = "speed",
                   .kind = Kind::kLocal,
                   .title = {"Ripples near the sea only", "Рябь только у моря"},
                   .help = {"Ripples from swimming and boats are computed in full only close to the sea, not on a "
                            "mountain or in the forest",
                            "Рябь от плавания и лодок считается полностью только у моря, а не в горах и не в лесу"},
                   .interval = 0.5f,
                   .bindings = &sc_bindings}) {}

    void Tick(const Frame& frame) override {
        Obj* ocean = unity::OrNull(OceanInstance.Get());
        Obj* settings = ocean ? unity::OrNull(RippleSettings.Get(ocean)) : nullptr;
        if (!settings) return;
        if (settings_.Get() != settings) {
            settings_.Set(settings);
            steps_.Forget();
        }
        const float height = HeightAboveWater.Get(ocean);
        const float limit = frame.tier == Tier::kLow ? kFarOnLow : kFar;
        far_ = height > (far_ ? limit - kBack : limit);
        int32_t* steps = MaxSteps.In(settings);
        steps_.Update(
            *steps, [&](int32_t game) { return far_ ? std::min(game, 1) : game; }, [&](int32_t v) { *steps = v; });
        if (far_ && !told_) {
            told_ = true;
            LOGI("ripple_sim: %.0f m above the sea, 1 step per frame instead of %d", static_cast<double>(height),
                 steps_.Base());
        }
    }

    void Reset() override {
        // An asset: it outlives the world, so it must not keep the mod's number.
        if (Obj* settings = settings_.Get(); unity::Alive(settings)) {
            int32_t* steps = MaxSteps.In(settings);
            steps_.Restore(*steps, [&](int32_t v) { *steps = v; });
        }
        steps_.Forget();
        settings_.Set(nullptr);
        far_ = false;
    }

private:
    ManagedRef settings_;
    Borrowed<int32_t> steps_;
    bool far_ = false, told_ = false;
};
SC_FEATURE(RippleSim);

}  // namespace
}  // namespace sc
