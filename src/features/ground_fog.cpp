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
// ordinary fog of the volumes. That is the fog in which the sun draws its shafts
// between the trees, and the game thins it out at sunrise, when they would be at
// their best. The haze is added to the game's fog and never replaces it: without
// mist nothing of the feature is left in the picture.
#include "feature.h"
#include "light_look.h"

namespace sc {
namespace {

SC_BINDINGS("ground_fog");
SC_CLASS(Fog, "UnityEngine.Rendering.HighDefinition", "Fog");
SC_FIELD(MeanFreePath, Fog, "UnityEngine.Rendering.MinFloatParameter meanFreePath", Obj*);
SC_FIELD(DepthExtent, Fog, "UnityEngine.Rendering.MinFloatParameter depthExtent", Obj*);

// Above the volumes of the hour (-10 to -7), below the menu's colour grades: one
// of them has fog of its own.
constexpr float kPriority = -5;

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
                   .needs = {light::LookReady},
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
        mist_ = started_ && !leap_.Happened(frame) ? MoveTowards(mist_, wanted, frame.dt / 90) : wanted;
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

        Haze(frame.inOutsideWorld && !frame.inCave ? mist_ * haze : 0, frame);
    }

    void Reset() override {
        for (int i = 0; i < kGlobals; ++i)
            if (base_[i].Held())
                base_[i].Restore(unity::GetGlobalFloat(ids_[i]), [&](float v) { unity::SetGlobalFloat(ids_[i], v); });
        volume_.Destroy();
        distance_.Reset();
        extent_.Reset();
        look_.Reset();
        shown_ = 0;
        lookAt_ = 0;
        started_ = false;
        retry_ = 0;
    }

private:
    enum { kDensity, kFalloff, kTop, kGlobals };

    static float Mist(const Frame& f) {
        // The ground has to be really wet, and while it rains the game has fog of
        // its own around the player.
        const float wet = f.rain == Rain::kNone ? 0.6f * SmoothStep(InverseLerp(0.3f, 0.9f, f.wetness)) : 0.25f;
        const float calm = 1 - 0.7f * Clamp01(f.wind);
        const float hour = OfHour(f.hour);
        // Wet ground steams longer than the morning, but hardly at noon.
        const float mist = Clamp01((hour + wet * (0.25f + 0.75f * hour)) * OfSeason(f.season) * calm);
        return mist < 0.02f ? 0 : mist;  // a clear noon is the game's
    }

    // Fog adds up by its density, one divided by the mean free path.
    void Haze(float strength, const Frame& frame) {
        // In and out of a cave within a second and a half.
        shown_ = MoveTowards(shown_, strength, frame.dt * std::max(strength, 1.0f) / 1.5f);
        if (shown_ > 0.005f && !volume_ && frame.now >= retry_) {
            retry_ = frame.now + 5;
            if (volume_.Create("sotf-complete haze", kPriority, frame.camera)) {
                Obj* fog = volume_.Add(Fog);
                distance_.Set(MeanFreePath.Get(fog));
                extent_.Set(DepthExtent.Get(fog));
            }
        }
        if (!volume_) return;
        volume_.SetWeight(shown_ > 0.005f ? 1.0f : 0.0f);
        if (shown_ <= 0.005f) return;
        if (frame.now >= lookAt_) {
            lookAt_ = frame.now + 0.5;
            look_.Update(frame.now);
            game_ = std::max(look_.Below(kPriority, Fog, MeanFreePath, 2000.0f), 1.0f);
            gameExtent_ = look_.Below(kPriority, Fog, DepthExtent, 36.0f);
        }
        const bool fast = frame.tier == Tier::kHigh;
        hdrp::Override(distance_.Get(), 1 / (1 / game_ + shown_ / (fast ? 700.0f : 1000.0f)));
        // Light shafts exist only this far from the camera. The number of cells
        // stays the same, they get longer.
        if (fast) hdrp::Override(extent_.Get(), std::max(gameExtent_, Lerp(gameExtent_, 72.0f, shown_)));
        else hdrp::ClearOverride(extent_.Get());
    }

    void Global(int which, float factor) {
        base_[which].Update(unity::GetGlobalFloat(ids_[which]), [&](float base) { return base * factor; },
                            [&](float v) { unity::SetGlobalFloat(ids_[which], v); });
    }

    int32_t ids_[kGlobals]{};
    Borrowed<float> base_[kGlobals];
    hdrp::OwnVolume volume_;
    light::GameLook look_;
    light::Leap leap_;
    ManagedRef distance_, extent_;
    float mist_ = 0, shown_ = 0;
    float game_ = 2000, gameExtent_ = 36;  // the game's fog at this hour, in metres
    double retry_ = 0, lookAt_ = 0;
    bool started_ = false, told_ = false;
};
SC_FEATURE(GroundFog);

}  // namespace
}  // namespace sc
