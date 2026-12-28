// A rainbow where one would be.
//
// The game has one of its own, but hardly anybody has seen it: it hangs 34 to 40
// degrees from the point opposite the sun instead of 42, the mist dims it, and it
// is gone a minute and a half after the rain. This feature hides that one and
// draws its own: red on the outside at 42.4 degrees, a faint second bow with the
// colours the other way round at 50 to 53, a little light inside the first one.
//
// A bow is light from falling drops at every distance. So it is drawn as several
// rings one behind the other, each with its part of the light: far mountains have
// the whole bow in front of them, a near forest only some of it, and what stands
// close to the player none. All rings are one mesh, one draw call, without light
// or fog. By the same geometry there is none while the sun is higher than 42
// degrees: rainbows belong to the morning and the evening.
#include "sky_fx.h"

namespace sc {
namespace {

SC_BINDINGS("rainbow");
SC_CLASS(WeatherSystem, "TheForest.World", "WeatherSystem");
SC_FIELD(WeatherInstance, WeatherSystem, "static TheForest.World.WeatherSystem Instance", Obj*);
// The game's own, next to the weather in the scene.
SC_CLASS(GameRainbow, "", "Rainbow");
SC_FIELD(GameRenderer, GameRainbow, "UnityEngine.Renderer _thisRend", Obj*);
SC_CLASS(Renderer, "UnityEngine", "Renderer");
SC_METHOD(RendererEnabled, Renderer, "System.Boolean get_enabled()", bool(Obj*));
SC_METHOD(EnableRenderer, Renderer, "System.Void set_enabled(System.Boolean)", void(Obj*, bool));

// Degrees from the point opposite the sun.
constexpr float kInside = 36.5f, kPrimary = 42.9f, kSecondary = 49.6f, kOutside = 54.4f;
constexpr float kBrightest = 0.55f;   // linear; the bright clouds of an evening have 0.4 to 1.4
constexpr float kComes = 14;          // seconds
constexpr float kInTheRain = 0.55f;   // of its strength while it still rains

float Bell(float x, float middle, float half) {
    const float d = (x - middle) / half;
    return std::exp(-d * d);
}
// The colours over a bow, from its red edge (0) to its violet one (1), already
// blurred by the width of the sun.
Color Spectrum(float t) {
    return {Bell(t, 0.17f, 0.21f) + 0.28f * Bell(t, 0.98f, 0.13f), 0.86f * Bell(t, 0.45f, 0.21f),
            0.95f * Bell(t, 0.79f, 0.2f), 1};
}
Color Bows(float u, float) {
    const float angle = Lerp(kInside, kOutside, u);
    const Color first = Spectrum((42.4f - angle) / 1.9f), second = Spectrum((angle - 50.2f) / 3.1f);
    // All colours together inside the first bow, less and less towards its middle.
    const float white = 0.07f * SmoothStep(InverseLerp(kInside, 40.6f, angle)) * SmoothStep(InverseLerp(42.3f, 41, angle));
    // Clear at every edge of the mesh, so that none can be seen.
    const float edge = SmoothStep(InverseLerp(kInside, kInside + 1, angle)) *
                       SmoothStep(InverseLerp(kOutside, kOutside - 0.6f, angle));
    const auto mix = [&](float a, float b) { return Clamp01((a + 0.3f * b + white) * edge); };
    return {mix(first.r, second.r), mix(first.g, second.g), mix(first.b, second.b), 1};
}

class Rainbow final : public Feature {
public:
    Rainbow()
        : Feature({.id = "rainbow",
                   .section = "light",
                   .title = {"Rainbow", "Радуга"},
                   .help = {"A rainbow with a faint second one opposite a low sun, while the rain is light and for some "
                            "minutes after it",
                            "Радуга и бледная вторая над ней, напротив низкого солнца: в слабый дождь и ещё несколько "
                            "минут после дождя"},
                   .bindings = &sc_bindings,
                   .needs = {sky::Ready}}) {}

    Option<float> strength{this, "strength", 1, 0.25f, 3, {"How bright it is", "Яркость"}, 0.25f};
    Option<float> minutes{this, "minutes", 6, 1, 30, {"Minutes it lasts after the rain", "Сколько минут держится после дождя"}, 1};

    void Tick(const Frame& frame) override {
        if (frame.unseen) Make(frame);  // not in the moment in which it appears
        HideTheGames(frame);
        const bool raining = frame.rain != Rain::kNone && !frame.snowing;
        if (raining) dry_ = 0;
        else if (dry_ >= 0) dry_ += frame.gameDt;

        const sky::State sky = sky::Look();
        const float wanted = sky.known ? Wanted(sky, raining) : 0;
        amount_ = MoveTowards(amount_, wanted, frame.gameDt / kComes);
        const bool outside = frame.inOutsideWorld && !frame.inCave && !frame.underwater;
        if (amount_ <= 0 || !outside || !Make(frame)) return bows_.Hide();
        // A low sun has no blue left to break.
        const Color sun = Lerp(Color{1, 0.62f, 0.34f, 1}, Color{1, 1, 1, 1}, InverseLerp(1, 14, sky.sunHeight));
        const float light = kBrightest * strength * SmoothStep(amount_) / static_cast<float>(rings_);
        bows_.Show(frame.cameraPos, sky.sunRotation, {1, 1, 1},
                   {sun.r * light, sun.g * light, sun.b * light, 1});
        if (!told_ && amount_ > 0.5f) {
            told_ = true;
            LOGI("rainbow: up, the sun stands %.0f degrees high, the bow reaches %.0f", sky.sunHeight,
                 42.4f - sky.sunHeight);
        }
    }

    void Reset() override {
        bows_.Destroy();
        if (Obj* own = unity::OrNull(games_.Get()); own && hidden_) {
            // Its component switches the renderer by itself from here on.
            if (Obj* renderer = unity::OrNull(GameRenderer.Get(own))) EnableRenderer(renderer, rendererWas_);
            unity::SetEnabled(own, true);
        }
        games_.Reset();
        hidden_ = false;
        lookAt_ = 0;
        amount_ = 0;
        dry_ = -1;
        rings_ = 0;
        told_ = false;
    }

private:
    float Wanted(const sky::State& sky, bool raining) const {
        const float last = minutes * 60;
        const float time = raining ? kInTheRain : dry_ < 0 ? 0 : SmoothStep(InverseLerp(last, last * 0.7f, dry_));
        const float sun = SmoothStep(InverseLerp(1, 5, sky.sunHeight));
        // The second bow is the last to go under the horizon.
        const float up = InverseLerp(54, 50, sky.sunHeight);
        return time * sun * up * (1 - SmoothStep(InverseLerp(0.14f, 0.42f, sky.storm)));
    }

    bool Make(const Frame& frame) {
        if (rings_ && frame.tier != tier_) bows_.Destroy();
        if (!bows_) {
            tier_ = frame.tier;
            const std::vector<float> distances =
                ByTier<std::vector<float>>(tier_, {450}, {220, 900}, {150, 450, 1300}, {120, 300, 700, 1700});
            rings_ = static_cast<int>(distances.size());
            bows_.Make("sotf-complete rainbow",
                       sky::Rings({{kInside, kPrimary}, {kSecondary, kOutside}}, distances, ByTier(tier_, 72, 96, 120, 144)),
                       512, 4, Bows, frame.now);
        }
        return static_cast<bool>(bows_);
    }

    void HideTheGames(const Frame& frame) {
        if (hidden_ || frame.now < lookAt_) return;
        lookAt_ = frame.now + 5;
        Obj* weather = unity::OrNull(WeatherInstance.Get());
        Obj* around = weather ? unity::Parent(unity::TransformOf(weather)) : nullptr;
        Obj* place = around ? unity::FindChild(around, "RainbowPF") : nullptr;
        Obj* own = place ? unity::GetComponent(place, GameRainbow) : nullptr;
        if (!own || !unity::Enabled(own)) return;
        games_.Set(own);
        unity::SetEnabled(own, false);
        Obj* renderer = unity::OrNull(GameRenderer.Get(own));
        rendererWas_ = renderer && RendererEnabled(renderer);
        if (renderer) EnableRenderer(renderer, false);
        hidden_ = true;
    }

    sky::Picture bows_;
    ManagedRef games_;  // the game's own
    Tier tier_ = Tier::kMedium;
    int rings_ = 0;
    float amount_ = 0;
    float dry_ = -1;  // seconds since the rain, below 0: it has not rained yet
    double lookAt_ = 0;
    bool hidden_ = false, rendererWas_ = false, told_ = false;
};
SC_FEATURE(Rainbow);

}  // namespace
}  // namespace sc
