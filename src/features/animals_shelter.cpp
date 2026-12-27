// In heavy rain the woods get quiet: fewer animals come out.
//
// The game keeps far more animals than it shows. The server lets one appear
// near a player only while there are fewer than a limit of its kind around, and
// multiplies those limits by one number, VailActorManager._animalLimitMult.
// This feature lowers that number while it rains hard. Animals that are out
// already stay out; when the rain ends the game lets the others come again.
//
// The number is not saved and not sent anywhere: guests see fewer animals
// because the host has fewer. No animal is removed, moved or made.
#include "feature.h"

namespace sc {
namespace {

SC_BINDINGS("animals_shelter");
SC_CLASS(ActorManager, "Sons.Ai.Vail", "VailActorManager");
SC_FIELD(LimitFactor, ActorManager, "static System.Single _animalLimitMult", float);

// The smallest limit of a kind of animal is 3, and a limit that is rounded down
// to 0 means "no limit" to the game. So never below this.
constexpr float kLowest = 0.4f;

class AnimalsShelter final : public Feature {
public:
    AnimalsShelter()
        : Feature({.id = "animals_shelter",
                   .section = "world",
                   .kind = Kind::kHost,
                   .mode = Mode::kOn,
                   .title = {"Animals hide from heavy rain", "Звери прячутся от ливня"},
                   .help = {"Fewer animals and birds come out while it rains hard; they return when it clears up",
                            "Во время ливня выходит меньше зверей и птиц; они вернутся, когда прояснится"},
                   .interval = 1,
                   .bindings = &sc_bindings}) {}

    Option<float> heavy{this, "in_heavy_rain", 0.5f, 0.4f, 1,
                        {"How many animals are out in heavy rain, 1 = as always", "Сколько зверей снаружи в ливень, 1 — как обычно"}};
    Option<float> medium{this, "in_rain", 0.75f, 0.4f, 1,
                         {"How many are out in ordinary rain", "Сколько снаружи в обычный дождь"}};

    void Tick(const Frame& frame) override {
        const float target = frame.snowing                 ? 1.0f
                             : frame.rain == Rain::kHeavy  ? heavy
                             : frame.rain == Rain::kMedium ? medium
                                                           : 1.0f;
        // A shower of a minute changes little: it takes them time to go and to come.
        share_ = MoveTowards(share_, target, frame.gameDt / 90);
        factor_.Update(
            LimitFactor.Get(),
            [&](float base) { return base * share_ < kLowest ? std::fmin(base, kLowest) : base * share_; },
            [](float value) { LimitFactor.Set(value); });
        if (share_ < 1 && !said_) LOGI("%s: it rains, animals come out up to %.0f %% of the usual number", Id(), target * 100);
        said_ = share_ < 1;
    }

    void Reset() override {
        if (factor_.Held()) factor_.Restore(LimitFactor.Get(), [](float value) { LimitFactor.Set(value); });
        share_ = 1;
        said_ = false;
    }

private:
    Borrowed<float> factor_;
    float share_ = 1;
    bool said_ = false;
};
SC_FEATURE(AnimalsShelter);

}  // namespace
}  // namespace sc
