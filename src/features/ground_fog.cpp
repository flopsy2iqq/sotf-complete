// Fog in the valleys, in the morning and after rain.
//
// The game has fog that hugs the ground already. Its shader for the fog between
// 60 m and 2 km reads a map of the island that says where fog may lie, and four
// global values: how dense it is, how fast it thins out with the height above
// the ground, and up to which altitude it exists. They are set once at the
// start and never change: the same fog at noon and at dawn, dry or wet. This
// feature moves them with the hour, the season, the rain and the wind. It costs
// nothing, because the shader does the same work with other numbers.
//
// The map leaves out the first 60 m, so a thin haze is added there through the
// ordinary fog of the volumes, denser than the game's by day and never thinner.
#include "feature.h"
#include "hdrp.h"

namespace sc {
namespace {

SC_BINDINGS("ground_fog");
SC_CLASS(Fog, "UnityEngine.Rendering.HighDefinition", "Fog");
SC_FIELD(MeanFreePath, Fog, "UnityEngine.Rendering.MinFloatParameter meanFreePath", Obj*);

// How much fog the hour gives, 0..1: from before dawn until the sun has warmed
// the ground, and a little on the evening's cool ground.
float OfHour(float hour) {
    const float morning = std::min(InverseLerp(3.0f, 5.5f, hour), 1 - InverseLerp(7.5f, 10.5f, hour));
    const float evening = std::min(InverseLerp(18.5f, 21.0f, hour), 1 - InverseLerp(22.5f, 24.0f, hour));
    return std::max(SmoothStep(morning), 0.4f * SmoothStep(evening));
}

float OfSeason(Season season) {
    switch (season) {
        case Season::kAutumn: return 1.2f;
        case Season::kSummer: return 0.7f;
        case Season::kWinter: return 0.75f;
        default: return 1;
    }
}

class GroundFog final : public Feature {
public:
    GroundFog()
        : Feature({.id = "ground_fog",
                   .section = "light",
                   .title = {"Morning fog", "Утренний туман"},
                   .help = {"Fog lies in the valleys in the morning, in the evening and after rain. Wind and sun drive it "
                            "away.",
                            "Утром, вечером и после дождя в низинах лежит туман. Ветер и солнце его разгоняют."},
                   .interval = 0.1f,
                   .bindings = &sc_bindings,
                   .needs = {hdrp::Ready},
                   .yields = {compat::kRealFog, compat::kRealWeather}}) {}

    Option<float> amount{this, "amount", 1, 0, 2, {"Amount of fog", "Сколько тумана"}, 0.1f};
    Option<float> haze{this, "haze", 1, 0, 2, {"Thin haze close to you", "Лёгкая дымка вблизи"}, 0.1f};

    bool Resolve(std::string*) override {
        ids_[kDensity] = unity::PropertyId("_HeightBasedFogIntensity");
        ids_[kFalloff] = unity::PropertyId("_HeightBasedFogElevation");
        ids_[kTop] = unity::PropertyId("_HeightBasedFogMaxHeight");
        return true;
    }

    void Tick(const Frame& frame) override {
        const float wanted = Mist(frame);
        // Fog comes and goes over a minute or two, but it is there when the
        // player arrives in the world.
        mist_ = started_ ? MoveTowards(mist_, wanted, frame.dt / 90) : wanted;
        started_ = true;
        const float m = mist_ * amount;

        Global(kDensity, 1 + 1.8f * m);
        Global(kFalloff, 1 / (1 + 1.1f * m));  // one divided by a height in metres
        Global(kTop, 1 + 0.4f * m);
        if (!told_ && base_[kDensity].Held()) {
            told_ = true;
            if (base_[kDensity].Base() > 0)
                LOGI("ground_fog: the game's valley fog is %.2f dense, now times %.1f", base_[kDensity].Base(),
                     1 + 1.8f * m);
            else
                LOGW("ground_fog: this version of the game has no valley fog; only the haze is left");
        }

        // Towards a view of about 1300 m, which is denser than any of the
        // game's by day (2000 to 5000 m) and hardly thinner than by night (500).
        const float thin = frame.inOutsideWorld && !frame.inCave ? 0.5f * mist_ * haze : 0;
        if (thin > 0.005f && !volume_ && frame.now >= retry_) {
            retry_ = frame.now + 5;
            if (volume_.Create("sotf-complete haze", -5, frame.camera))
                hdrp::Override(MeanFreePath.Get(volume_.Add(Fog)), 450.0f);
        }
        volume_.SetWeight(thin);
    }

    void Reset() override {
        for (int i = 0; i < kGlobals; ++i)
            if (base_[i].Held())
                base_[i].Restore(unity::GetGlobalFloat(ids_[i]), [&](float v) { unity::SetGlobalFloat(ids_[i], v); });
        volume_.Destroy();
        started_ = false;
        retry_ = 0;
    }

private:
    enum { kDensity, kFalloff, kTop, kGlobals };

    static float Mist(const Frame& f) {
        // While it rains the game has fog of its own around the player.
        const float wet = f.rain == Rain::kNone ? 0.6f * Clamp01(f.wetness) : 0.25f;
        const float calm = 1 - 0.7f * Clamp01(f.wind);
        const float hour = OfHour(f.hour);
        // Wet ground steams longer than the morning, but hardly at noon.
        return Clamp01((hour + wet * (0.35f + 0.65f * hour)) * OfSeason(f.season) * calm);
    }

    void Global(int which, float factor) {
        base_[which].Update(unity::GetGlobalFloat(ids_[which]), [&](float base) { return base * factor; },
                            [&](float v) { unity::SetGlobalFloat(ids_[which], v); });
    }

    int32_t ids_[kGlobals]{};
    Borrowed<float> base_[kGlobals];
    hdrp::OwnVolume volume_;
    float mist_ = 0;
    double retry_ = 0;
    bool started_ = false, told_ = false;
};
SC_FEATURE(GroundFog);

}  // namespace
}  // namespace sc
