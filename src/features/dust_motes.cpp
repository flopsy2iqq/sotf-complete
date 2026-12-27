// Specks of dust hang in the air of the player's own rooms and light up in a sun
// ray or near a lamp. The game has the same in its caves and cellars; there it
// is left alone. The motes are lit like everything else, so in the dark there
// are none to see.
#include "life_fx.h"

namespace sc {
namespace {

constexpr float kLife = 9;  // seconds, on average

class DustMotes final : public Feature {
public:
    DustMotes()
        : Feature({.id = "dust_motes",
                   .section = "particles",
                   .title = {"Dust in the light", "Пылинки в лучах света"},
                   .help = {"Specks of dust float in the air of your buildings and shine in the rays of the sun",
                            "В ваших постройках в воздухе висят пылинки и светятся в лучах солнца"},
                   .interval = 0.05f,
                   .needs = {life::Ready}}) {}

    Option<float> amount{this, "amount", 1, 0.25f, 3, {"How much dust", "Сколько пыли"}, 0.25f};

    void Tick(const Frame& frame) override {
        const bool room = frame.room >= Room::kCeiling && !frame.inCave && !frame.underwater;
        const float count = frame.tier == Tier::kLow ? 12.0f : frame.tier == Tier::kMedium ? 60.0f : 130.0f;
        const float damp = frame.rain != Rain::kNone && !frame.snowing ? 0.4f : 1.0f;
        const float rate = room ? count * damp * amount / kLife : 0;
        if (rate <= 0 && !motes_) return;
        static const life::Recipe kMotes{.look = {.name = "sotf-complete dust motes",
                                                  .maxParticles = 400,
                                                  .rate = 0,
                                                  .lifetimeMin = kLife - 2,
                                                  .lifetimeMax = kLife + 2,
                                                  .speedMax = 0.02f,
                                                  .sizeMin = 0.0035f,
                                                  .sizeMax = 0.0075f,
                                                  .colorMin = {1, 0.96f, 0.88f, 0.25f},
                                                  .colorMax = {1, 0.98f, 0.94f, 0.65f},
                                                  .gravity = 0.0002f,
                                                  .box = {6, 2.8f, 6},
                                                  .turbulence = 0.05f,
                                                  .turbulenceScale = 0.35f,
                                                  .fade = 0.25f},
                                         .nearFrom = 0.25f,
                                         .nearTo = 0.7f};
        if (!motes_.Make(kMotes, frame.now)) return;
        if (rate > 0) unity::SetPosition(motes_.System().Transform(), frame.cameraPos + frame.cameraForward * 1.2f);
        if (SameValue(rate, rate_)) return;
        motes_.System().SetRate(rate);  // outside, those that are there live out their time
        rate_ = rate;
    }

    void Reset() override {
        motes_.Destroy();
        rate_ = 0;
    }

private:
    life::Emitter motes_;
    float rate_ = 0;
};

SC_FEATURE(DustMotes);

}  // namespace
}  // namespace sc
