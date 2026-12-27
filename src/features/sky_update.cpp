// The light that comes from the sky is computed a few times a second instead
// of on every frame.
//
// HDRP draws the sky into a small cube, with the clouds, filters that cube for
// reflections and gets the ambient light out of it whenever the sky "changed"
// (SkyManager.UpdateEnvironment). What changed is decided by a hash which
// contains the rotation of the sun, and in this game the sun moves on every
// frame: so all of that is done on every frame, day and night. HDRP has a mode
// that does it once per period; the feature switches it on with a volume of
// its own. In a fifth of a second the sun moves by 0.04 degrees at most. The
// sky one looks at is drawn on every frame as before.
#include "feature.h"
#include "hdrp.h"

#include <algorithm>

namespace sc {
namespace {

SC_BINDINGS("sky_update");
SC_CLASS(PhysicalSky, "UnityEngine.Rendering.HighDefinition", "PhysicallyBasedSky");
SC_CLASS(SkySettings, "UnityEngine.Rendering.HighDefinition", "SkySettings");
SC_FIELD(UpdateWhen, SkySettings, "UnityEngine.Rendering.HighDefinition.EnvUpdateParameter updateMode", Obj*);
SC_FIELD(UpdatePeriod, SkySettings, "UnityEngine.Rendering.MinFloatParameter updatePeriod", Obj*);
SC_ENUM(kRealtime, "UnityEngine.Rendering.HighDefinition.EnvironmentUpdateMode.Realtime", 2);

constexpr float kLowSeconds = 0.5f;

class SkyUpdate final : public Feature {
public:
    SkyUpdate()
        : Feature({.id = "sky_update",
                   .section = "speed",
                   .kind = Kind::kLocal,
                   .title = {"Sky light less often", "Свет неба реже"},
                   .help = {"The light and the reflections of the sky are computed a few times a second. The game "
                            "does it on every frame, because its sun never stands still",
                            "Свет и отражения неба считаются несколько раз в секунду. Игра считает их каждый кадр, "
                            "потому что солнце в ней всё время движется"},
                   .interval = 0.25f,
                   .bindings = &sc_bindings,
                   .needs = {hdrp::Ready}}) {}

    Option<float> seconds{this, "seconds", 0.2f, 0.05f, 2,
                          {"Seconds between two updates", "Секунд между обновлениями"}, 0.05f};

    void Tick(const Frame& frame) override {
        if (!volume_) {
            settings_.Set(nullptr);
            if (!volume_.Create("sotf-complete sky", 100, frame.camera)) return;
            Obj* sky = volume_.Add(PhysicalSky);
            settings_.Set(sky);
            hdrp::Override(UpdateWhen.Get(sky), kRealtime);
            volume_.SetWeight(1);
            period_ = 0;
            checkAt_ = frame.now + 2;
        }
        const float wanted = frame.tier == Tier::kLow ? std::max<float>(seconds, kLowSeconds) : static_cast<float>(seconds);
        if (wanted != period_) {
            period_ = wanted;
            hdrp::Override(UpdatePeriod.Get(settings_.Get()), wanted);
        }
        if (told_ || frame.now < checkAt_) return;
        // What the camera drawn last got from all volumes together. That may
        // have been one that does not see the sky, so a no is asked again.
        checkAt_ = frame.now + 2;
        if (hdrp::Value<int32_t>(UpdateWhen.Get(hdrp::Blended(PhysicalSky))) == kRealtime) {
            told_ = true;
            LOGI("sky_update: the light of the sky is computed every %.2f s", static_cast<double>(wanted));
        } else if (++missed_ == 15) {
            told_ = true;
            LOGW("sky_update: the camera does not take the setting; the sky is computed as before");
        }
    }

    void Reset() override {
        volume_.Destroy();
        settings_.Set(nullptr);
        period_ = 0;
    }

private:
    hdrp::OwnVolume volume_;
    ManagedRef settings_;
    float period_ = 0;
    double checkAt_ = 0;
    int missed_ = 0;
    bool told_ = false;
};
SC_FEATURE(SkyUpdate);

}  // namespace
}  // namespace sc
