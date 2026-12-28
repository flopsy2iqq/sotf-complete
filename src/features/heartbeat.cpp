// The player's own heart: heard when health is low, the faster and louder the less
// is left, and softly when the last strength is spent.
//
// The banks of the game have no heartbeat. It is a deep thud worked out from
// numbers, twice per beat, below everything an enemy sounds like: nothing of a
// fight gets lost under it.
#include <algorithm>

#include "feature.h"
#include "fmod.h"
#include "sound_body.h"
#include "unity.h"

namespace sc {
namespace {

SC_BINDINGS("heartbeat");
SC_CLASS(LocalPlayer, "TheForest.Utils", "LocalPlayer");
SC_METHOD(IsInWorld, LocalPlayer, "static System.Boolean get_IsInWorld()", bool());
SC_METHOD(GetVitals, LocalPlayer, "static Vitals get_Vitals()", Obj*());
SC_CLASS(Vitals, "", "Vitals");
SC_METHOD(HealthShare, Vitals, "System.Single GetHealthFactor()", float(Obj*));
SC_METHOD(StaminaShare, Vitals, "System.Single GetStaminaFactor()", float(Obj*));

constexpr float kWorst = 0.06f;                // share of health at which the heart races
constexpr float kTired = 0.2f;                 // share of stamina below which it is felt
constexpr float kCalmBeat = 74, kRacing = 132;  // beats per minute
constexpr float kSoft = -19, kLoud = -5;      // dB

class Heartbeat final : public Feature {
public:
    Heartbeat()
        : Feature({.id = "heartbeat",
                   .section = "sound",
                   .title = {"Heartbeat", "Стук сердца"},
                   .help = {"You hear your heart when your health is low, faster and louder the closer you are to "
                            "death, and softly when you are out of breath.",
                            "Когда здоровья мало, слышно, как бьётся ваше сердце: чем ближе смерть, тем чаще и "
                            "громче. Тихо оно стучит и тогда, когда кончаются силы."},
                   .bindings = &sc_bindings,
                   .needs = {fmod::Ready}}) {}

    Option<float> loudness{this, "loudness_db", 0, -12, 9,
                           {"Louder or quieter, dB", "Громче или тише, дБ"}, 1};
    Option<float> below{this, "health_percent", 35, 10, 70,
                        {"Heard below this health, percent", "Слышно, когда здоровья меньше, проценты"}, 5};
    Option<bool> tired{this, "when_tired", true, {"Also when you are out of breath", "И когда кончились силы"}};

    void Tick(const Frame& frame) override {
        if (frame.paused) return;
        const float wanted = Fear();
        // It comes within a second and calms down over several.
        fear_ = Glide(fear_, wanted, wanted > fear_ ? 0.6f : 4.0f, frame.dt);
        if (wanted < 0) fear_ = 0;  // dead, or in a film
        if (fear_ < 0.03f) {
            next_ = 0;
            second_ = false;
            return;
        }
        if (!thud_ && !Make(frame)) return;
        next_ -= frame.dt;
        if (next_ > 0) return;
        const float beat = 60 / Lerp(kCalmBeat, kRacing, fear_);
        const float gain = DbToGain(Lerp(kSoft, kLoud, fear_) + loudness);
        // The second sound of a heart is shorter, higher and softer, and follows
        // after a third of the beat.
        if (!thud_.Play(bus_, second_ ? gain * 0.62f : gain, second_ ? 1.22f : 1.0f)) {
            next_ = 0;  // the bus is not in the mix yet
            return;
        }
        next_ = second_ ? beat * 0.66f : beat * 0.34f;
        second_ = !second_;
        if (told_) return;
        told_ = true;
        LOGI("heartbeat: heard for the first time, %.0f beats per minute", 60 / beat);
    }

    void Reset() override {
        thud_.Release();
        bus_ = {};
        fear_ = next_ = 0;
        second_ = false;
        nextTry_ = 0;
    }

private:
    // 0 calm to 1; -1: there is no heart to hear.
    float Fear() const {
        if (!IsInWorld()) return -1;
        Obj* vitals = GetVitals();
        if (!unity::Alive(vitals)) return -1;
        const float health = HealthShare(vitals);
        if (!(health > 0.001f)) return -1;
        const float line = std::max(below / 100, kWorst + 0.02f);
        // The first step over the line can be heard already.
        const float hurt = health < line ? Lerp(0.2f, 1, InverseLerp(line, kWorst, health)) : 0;
        const float spent = tired ? 0.35f * InverseLerp(kTired, 0.02f, StaminaShare(vitals)) : 0;
        return std::max(hurt, spent);
    }

    bool Make(const Frame& frame) {
        if (frame.now < nextTry_) return false;
        nextTry_ = frame.now + 10;
        bus_ = fmod::FindBus("bus:/SFX");
        if (bus_ && thud_.Make(sound::Samples({.fromHz = 88, .toHz = 52, .seconds = 0.05f, .overtone = 0.6f,
                                               .attack = 0.007f})))
            return true;
        if (!failed_) LOGW("heartbeat: FMOD does not take the sound: %s", fmod::LastError().c_str());
        failed_ = true;
        return false;
    }

    fmod::OwnSound thud_;
    fmod::Bus bus_;
    float fear_ = 0, next_ = 0;
    double nextTry_ = 0;
    bool second_ = false, told_ = false, failed_ = false;
};

SC_FEATURE(Heartbeat);

}  // namespace
}  // namespace sc
