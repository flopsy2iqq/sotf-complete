// Mist lies on the floor of the caves and drifts slowly through the light.
//
// It is made of thin, torn wisps, as the steam after the rain is: none of them can
// be made out by itself, only where several overlap is there a veil. They are lit
// like the rock around them, so one sees them in the beam of the flashlight,
// around a lighter or a torch and near the lamps of a camp, and in the dark there
// is nothing: a cave without a lamp stays black. They reach to the hip at most and
// never come close to the eye, so what stands in the way stays to be seen. Over
// water there are more of them.
//
// The game has specks of dust and falling sand in its caves already; only the mist
// is missing.
#include "cave_space.h"

namespace sc {
namespace {

constexpr float kLife = 12;                  // seconds, on average
constexpr float kFrom = 2.6f, kAround = 14;  // metres from the eye
constexpr float kLeastRoom = 0.7f;           // to the wall

const life::Recipe kMist{.look = {.name = "sotf-complete cave mist",
                                  .maxParticles = 110,
                                  .rate = 0,
                                  .turbulence = 0.05f,
                                  .turbulenceScale = 0.15f,
                                  .fade = 0.35f,
                                  .fadeOut = 0.5f},
                         .shape = life::Shape::kWisp,
                         .tint = {0.95f, 0.98f, 1, 0.1f},
                         .soft = 0.7f,
                         .nearFrom = 1.4f,
                         .nearTo = 4,
                         .growFrom = 0.8f,
                         .growTo = 1.3f,
                         .largest = 0.9f};

class CaveMist final : public Feature {
public:
    CaveMist()
        : Feature({.id = "cave_mist",
                   .section = "particles",
                   .title = {"Mist in the caves", "Туман в пещерах"},
                   .help = {"Thin mist lies on the floor of the caves and shows in the light of your lamp. In the dark "
                            "there is nothing to see of it.",
                            "По полу пещер стелется тонкий туман, видный в свете вашего фонаря. В темноте его не "
                            "видно."},
                   .interval = 0.05f,
                   .needs = {cave::Ready}}) {}

    Option<float> amount{this, "amount", 1, 0.25f, 3, {"How much mist", "Сколько тумана"}, 0.25f};

    void Tick(const Frame& frame) override {
        mist_.WarmUp(kMist, frame);
        if (frame.gameDt <= 0) return;
        if (!cave::InRock(frame)) {
            here_ = false;
            return;
        }
        if (frame.underwater || frame.inInventory) return;
        if (!mist_.Make(kMist, frame.now)) return;
        // Whoever comes in finds it there already.
        const float count = ByTier(frame.tier, 8.0f, 22.0f, 36.0f, 48.0f) * std::min<float>(amount, 2);
        if (!here_) owed_ = count * 0.6f;
        here_ = true;
        owed_ = std::min(owed_ + count / kLife * frame.gameDt, count);
        for (int tries = 0; owed_ >= 1 && tries < 3; ++tries)
            if (Lie(frame)) owed_ -= 1;
        if (!told_) LOGI("cave_mist: about %.0f wisps around the player", count);
        told_ = true;
    }

    void Reset() override {
        mist_.Destroy();
        owed_ = 0;
        here_ = told_ = false;
    }

private:
    bool Lie(const Frame& frame) {
        cave::Spot spot;
        if (!cave::Look(frame, dice_, kFrom, kAround, &spot) || spot.room < kLeastRoom) return false;
        if (!spot.water && dice_.Next() < 0.35f) return false;
        // No wider than the tunnel, or it would hang in the rock and be cut off there.
        const float size = std::min(dice_.In(1.7f, 3.2f), 1.5f * spot.room);
        const float strength = amount > 2 ? amount / 2 : 1.0f;  // more of them than 2 cost too much
        mist_.Put({.position = spot.floor + Vec3{0, 0.12f + 0.09f * size, 0},
                   .velocity = dice_.Sideways() * dice_.In(0.02f, 0.09f) + Vec3{0, dice_.In(0, 0.012f), 0},
                   .size = size,
                   .lifetime = kLife * dice_.In(0.75f, 1.25f),
                   .rotation = dice_.Around(0.2f) + (dice_.Next() < 0.5f ? 0 : 3.1416f),
                   .color = {1, 1, 1, std::min(dice_.In(0.5f, 0.85f) * strength, 1.0f)}});
        return true;
    }

    life::Emitter mist_;
    life::Dice dice_;
    float owed_ = 0;
    bool here_ = false, told_ = false;
};
SC_FEATURE(CaveMist);

}  // namespace
}  // namespace sc
