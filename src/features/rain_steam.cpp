// Steam after the rain.
//
// When the sun comes out over wet ground, thin steam rises from it for some
// minutes: the more, the wetter the world still is and the higher the sun stands.
// Only where the sun reaches: a second ray goes from the spot towards it, so the
// shadow side of a house stays clear.
//
// It is made of many wisps, each some metres wide, torn, and so thin that none of
// them can be made out by itself: only where several overlap is there a veil. They
// lie at the ground and melt into it. Close to the eye there are none.
#include "life_fx.h"
#include "sky_fx.h"

namespace sc {
namespace {

const life::Recipe kSteam{.look = {.name = "sotf-complete steam",
                                   .maxParticles = 240,
                                   .rate = 0,
                                   .turbulence = 0.09f,
                                   .turbulenceScale = 0.15f,
                                   .fade = 0.35f,
                                   .fadeOut = 0.6f},
                          .shape = life::Shape::kWisp,
                          .tint = {1.1f, 1.1f, 1.12f, 0.085f},
                          .soft = 1.0f,
                          .nearFrom = 3.2f,
                          .nearTo = 8,
                          .growFrom = 0.75f,
                          .growTo = 1.4f,
                          .largest = 0.9f};

constexpr float kSunReach = 45;  // metres in which something can throw a shadow

class RainSteam final : public Feature {
public:
    RainSteam()
        : Feature({.id = "rain_steam",
                   .section = "particles",
                   .title = {"Steam after the rain", "Пар после дождя"},
                   .help = {"When the sun comes out after the rain, a thin veil of steam lies over the wet, sunlit ground "
                            "for a few minutes",
                            "Когда после дождя выходит солнце, над мокрой землёй, куда светит солнце, несколько минут "
                            "стелется лёгкий пар"},
                   .needs = {life::Ready, sky::Ready}}) {}

    Option<float> amount{this, "amount", 1, 0.25f, 3, {"How much steam", "Сколько пара"}, 0.25f};
    Option<float> minutes{this, "minutes", 5, 1, 20, {"Minutes it lasts at most", "Сколько минут держится, самое большее"}, 1};

    void Tick(const Frame& frame) override {
        steam_.WarmUp(kSteam, frame);
        const bool raining = frame.rain != Rain::kNone;
        if (raining) dry_ = frame.snowing ? -1.0f : 0.0f;
        else if (dry_ >= 0) dry_ += frame.gameDt;
        if (frame.gameDt <= 0) return;
        sky::State sky;
        const float wanted = !raining && dry_ >= 0 && dry_ < minutes * 60 ? Wanted(frame, &sky) : 0;
        power_ = MoveTowards(power_, wanted, frame.gameDt / 10);
        if (power_ <= 0 || !sky.known) {
            owed_ = 0;
            return;
        }
        if (!steam_.Make(kSteam, frame.now)) return;
        const float rate = ByTier(frame.tier, 5.0f, 12.0f, 20.0f, 28.0f) * power_ * amount;
        owed_ = std::min(owed_ + rate * frame.gameDt, 3.0f);
        for (; owed_ >= 1; owed_ -= 1) Rise(frame, sky);
        if (!told_) LOGI("rain_steam: %.0f wisps a second, the world is %.0f %% wet", rate, frame.wetness * 100);
        told_ = true;
    }

    void Reset() override {
        steam_.Destroy();
        dry_ = -1;
        power_ = owed_ = 0;
        told_ = false;
    }

private:
    float Wanted(const Frame& frame, sky::State* sky) const {
        if (frame.inCave || !frame.inOutsideWorld || frame.underwater || frame.inInventory ||
            frame.season == Season::kWinter)
            return 0;
        *sky = sky::Look();
        const float sun = SmoothStep(InverseLerp(3, 16, sky->sunHeight)) * (1 - SmoothStep(InverseLerp(0.12f, 0.4f, sky->storm)));
        const float end = minutes * 60;
        return sun * SmoothStep(InverseLerp(0.05f, 0.45f, frame.wetness)) * SmoothStep(InverseLerp(end, end * 0.6f, dry_)) *
               (1 - 0.6f * frame.wind);
    }

    void Rise(const Frame& frame, const sky::State& sky) {
        RaycastHit hit{};
        const Vec3 spot = sky::Ahead(frame, dice_, 1.2f, 7, 40);
        if (!sky::Below(spot, 14, 34, &hit) || life::InWater(hit.point)) return;
        RaycastHit shade{};
        static const int32_t mask = unity::LayerMaskOf({"Default", "BasicCollider", "Prop", "Terrain"});
        if (unity::Raycast(hit.point + hit.normal * 0.15f, sky.toSun, kSunReach, mask, &shade)) return;
        steam_.Put({.position = hit.point + Vec3{0, 0.35f, 0},
                    .velocity = life::Wind(frame) * 0.3f + dice_.Sideways() * 0.05f + Vec3{0, dice_.In(0.05f, 0.17f), 0},
                    .size = dice_.In(2.4f, 4.6f),
                    .lifetime = dice_.In(6, 10),
                    .rotation = dice_.Around(0.3f) + (dice_.Next() < 0.5f ? 0 : 3.1416f),
                    .color = {1, 1, 1, dice_.In(0.5f, 1.0f)}});
    }

    life::Emitter steam_;
    life::Dice dice_;
    float dry_ = -1;  // seconds since the rain, below 0: it has not rained yet
    float power_ = 0, owed_ = 0;
    bool told_ = false;
};
SC_FEATURE(RainSteam);

}  // namespace
}  // namespace sc
