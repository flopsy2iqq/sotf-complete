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
// The map leaves out the first 60 m. What the game has there is an even haze,
// which swallows the sun: a grey veil and no light in it. In its place comes a
// layer: dense at the bottom of the valley, gone at the height of the treetops.
// The sun shines into it from above, and so it draws its shafts between the
// trees, and mist lies on the lakes with clear mountains behind. The bottom of
// the valley is looked up in the terrain, so on a mountain one stands above the
// mist and does not carry it along. At night there is none: it would catch the
// moonlight, and the nights are to stay dark.
#include "feature.h"
#include "light_look.h"

#include <algorithm>
#include <cmath>

namespace sc {
namespace {

SC_BINDINGS("ground_fog");
SC_CLASS(Fog, "UnityEngine.Rendering.HighDefinition", "Fog");
SC_FIELD(MeanFreePath, Fog, "UnityEngine.Rendering.MinFloatParameter meanFreePath", Obj*);
SC_FIELD(DepthExtent, Fog, "UnityEngine.Rendering.MinFloatParameter depthExtent", Obj*);
SC_FIELD(BaseHeight, Fog, "UnityEngine.Rendering.FloatParameter baseHeight", Obj*);
SC_FIELD(TopHeight, Fog, "UnityEngine.Rendering.FloatParameter maximumHeight", Obj*);
SC_FIELD(Anisotropy, Fog, "UnityEngine.Rendering.ClampedFloatParameter anisotropy", Obj*);
SC_FIELD(SkyShare, Fog, "UnityEngine.Rendering.ClampedFloatParameter globalLightProbeDimmer", Obj*);
SC_CLASS(Terrain, "UnityEngine", "Terrain");
SC_METHOD(ActiveTerrain, Terrain, "static UnityEngine.Terrain get_activeTerrain()", Obj*());
SC_METHOD(SampleHeight, Terrain, "System.Single SampleHeight(UnityEngine.Vector3)", float(Obj*, Vec3));
SC_METHOD(TerrainPosition, Terrain, "UnityEngine.Vector3 GetPosition()", Vec3(Obj*));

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

// The same for the layer around the player: hardly any by day, when one looks
// far, and back when the sun is low.
constexpr float kDay = 0.08f, kEvening = 0.4f;
float LayerOfHour(float hour) {
    if (hour < 3.5f || hour > 21) return 0;
    if (hour < 6) return SmoothStep(InverseLerp(3.5f, 6, hour));
    if (hour < 11) return Lerp(1, kDay, SmoothStep(InverseLerp(8.3f, 11, hour)));
    if (hour < 19) return Lerp(kDay, kEvening, SmoothStep(InverseLerp(16, 18.5f, hour)));
    return Lerp(kEvening, 0, SmoothStep(InverseLerp(19.5f, 21, hour)));
}

// The layer at full strength, in metres. HDRP lets fog thin out by a factor of
// 1000 between the base and the top.
constexpr float kNear = 60;     // the mean free path at the bottom
constexpr float kHeight = 90;   // from the bottom to the top
// Mist fills valleys, not mountains. Up there one looks down on it, instead of
// standing in it with the sun in the eyes. The highest lake lies at 245 m.
constexpr float kHighest = 243;
constexpr float kShafts = 120;  // how far from the camera light shafts are drawn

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
    Option<float> haze{this, "haze", 1, 0, 2, {"Mist and sun shafts around you", "Дымка и лучи солнца вокруг вас"}, 0.1f};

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
        const bool arrived = leap_.Happened(frame) || !started_;
        mist_ = arrived ? wanted : MoveTowards(mist_, wanted, frame.dt / 90);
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

        const float layer = LayerNow(frame);
        layer_ = arrived ? layer : MoveTowards(layer_, layer, frame.dt / 45);
        Haze(frame.inOutsideWorld && !frame.inCave && !frame.underwater ? layer_ * haze : 0, frame);
    }

    void Reset() override {
        for (int i = 0; i < kGlobals; ++i)
            if (base_[i].Held())
                base_[i].Restore(unity::GetGlobalFloat(ids_[i]), [&](float v) { unity::SetGlobalFloat(ids_[i], v); });
        volume_.Destroy();
        distance_.Reset();
        for (ManagedRef* p : {&extent_, &bottom_, &top_, &forward_, &sky_}) p->Reset();
        look_.Reset();
        valleyAt_ = 0;
        sea_ = 0;
        layer_ = 0;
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

    float LayerNow(const Frame& f) const {
        // Falling rain and snow have fog of the game's own. Wet ground steams
        // afterwards, as long as the sun is up.
        if (f.rain != Rain::kNone || f.snowing) return 0;
        // Nothing holds it at the coast, where one looks over the open sea.
        const float hour = LayerOfHour(f.hour);
        const float wet = 0.45f * SmoothStep(InverseLerp(0.3f, 0.9f, f.wetness)) * std::min(hour / kDay, 1.0f);
        return Clamp01((hour + wet) * OfSeason(f.season)) * (1 - 0.6f * Clamp01(f.wind)) * (1 - 0.75f * sea_);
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
                bottom_.Set(BaseHeight.Get(fog));
                top_.Set(TopHeight.Get(fog));
                forward_.Set(Anisotropy.Get(fog));
                sky_.Set(SkyShare.Get(fog));
            }
        }
        if (!volume_) return;
        volume_.SetWeight(shown_ > 0.005f ? 1.0f : 0.0f);
        if (shown_ <= 0.005f) return;
        if (frame.now >= lookAt_) {
            lookAt_ = frame.now + 0.5;
            look_.Update(frame.now);
            game_.distance = std::max(look_.Below(kPriority, Fog, MeanFreePath, 2000.0f), 1.0f);
            game_.extent = look_.Below(kPriority, Fog, DepthExtent, 36.0f);
            game_.bottom = look_.Below(kPriority, Fog, BaseHeight, 0.0f);
            game_.top = look_.Below(kPriority, Fog, TopHeight, 50.0f);
            game_.forward = look_.Below(kPriority, Fog, Anisotropy, 0.0f);
            game_.sky = look_.Below(kPriority, Fog, SkyShare, 1.0f);
        }
        FollowValley(frame);
        // The game's haze turns into the layer while the first fifth of it comes.
        const float ours = Clamp01(shown_ * 5);
        // Fog that throws the light forward makes the shafts, but in a clearing
        // with the sun ahead it burns the picture out: 0.5 did. In the evening
        // the sun is always low, right in the picture.
        const float evening = InverseLerp(15, 18, frame.hour);
        hdrp::Override(distance_.Get(), 1 / ((1 - ours) / game_.distance + shown_ / kNear));
        hdrp::Override(bottom_.Get(), Lerp(game_.bottom, valley_, ours));
        hdrp::Override(top_.Get(), Lerp(game_.top, valley_ + kHeight, ours));
        hdrp::Override(forward_.Get(), Lerp(game_.forward, Lerp(0.3f, 0.05f, evening), ours));
        hdrp::Override(sky_.Get(), Lerp(game_.sky, std::min(game_.sky, 0.5f), ours));
        // Light shafts exist only this far from the camera. The number of cells
        // stays the same, they get longer.
        if (frame.tier != Tier::kLow)
            hdrp::Override(extent_.Get(), std::max(game_.extent, Lerp(game_.extent, kShafts, ours)));
        else hdrp::ClearOverride(extent_.Get());
    }

    // The bottom of the valley: the height that a quarter of the ground around
    // lies below. Never far below the player, and never above their feet.
    void FollowValley(const Frame& frame) {
        if (frame.now >= valleyAt_) {
            const bool first = valleyAt_ == 0;
            valleyAt_ = frame.now + 1;
            const float feet = frame.playerPos.y;
            float wanted = std::min(feet - 2, kHighest);
            if (Obj* terrain = ActiveTerrain()) {
                const float ground = TerrainPosition(terrain).y;
                float heights[16];
                for (int i = 0; i < 16; ++i) {
                    const float angle = static_cast<float>(i) * 0.3926991f, away = i % 2 ? 70.0f : 150.0f;
                    heights[i] = ground + SampleHeight(terrain, frame.playerPos + Vec3{std::cos(angle) * away, 0,
                                                                                      std::sin(angle) * away});
                }
                // The sea is at height 0; a third of what is around is enough.
                sea_ = std::min(static_cast<float>(std::count_if(heights, heights + 16, [](float h) { return h < -1; })) / 5.0f, 1.0f);
                std::nth_element(heights, heights + 4, heights + 16);
                wanted = std::min(std::clamp(heights[4], feet - 45, feet - 2), kHighest);
            }
            valleyTo_ = wanted;
            if (first) valley_ = wanted;
        }
        // A teleport takes the layer along at once, a walk slowly.
        valley_ = std::fabs(valleyTo_ - valley_) > 60 ? valleyTo_ : MoveTowards(valley_, valleyTo_, frame.dt * 2);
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
    ManagedRef distance_, extent_, bottom_, top_, forward_, sky_;
    float mist_ = 0, layer_ = 0, shown_ = 0;
    struct {  // the game's fog at this hour, in metres
        float distance = 2000, extent = 36, bottom = 0, top = 50, forward = 0, sky = 1;
    } game_;
    float valley_ = 0, valleyTo_ = 0, sea_ = 0;
    double retry_ = 0, lookAt_ = 0, valleyAt_ = 0;
    bool started_ = false, told_ = false;
};
SC_FEATURE(GroundFog);

}  // namespace
}  // namespace sc
