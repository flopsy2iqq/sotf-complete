// A blast nearby, or a shot in a closed room, dulls the hearing for a moment.
//
// The game has a snapshot (explosion_deaf) and a ringing (concussed) for this and
// starts neither. The snapshot leaves everything up to 4 kHz as it is, so an
// equalizer on the bus of all sounds does it: the blast itself is heard, then the
// highs go and come back over a few seconds. Thunder and the wind in the trees miss
// that bus and get an equalizer each. Music and menus are on other buses.
#include <algorithm>

#include "feature.h"
#include "sound_instances.h"
#include "sound_loud.h"
#include "sound_space.h"

namespace sc {
namespace {

SC_BINDINGS("stunned_ears");

constexpr float kDeafest = 650;   // Hz: what is left at the worst moment
constexpr float kQuieter = -9;    // dB, then
constexpr float kStrike = 0.16f;  // seconds in which it comes: the bang itself stays a bang

class StunnedEars final : public Feature {
public:
    StunnedEars()
        : Feature({.id = "stunned_ears",
                   .section = "sound",
                   .title = {"Stunned by explosions", "Оглушение от взрывов"},
                   .help = {"After an explosion nearby everything sounds dull for a few seconds, after a shot in a "
                            "closed room or a cave for about one. Your hearing comes back by itself.",
                            "После близкого взрыва всё несколько секунд слышно глухо, после выстрела в закрытом "
                            "помещении или пещере около секунды. Слух возвращается сам."},
                   .everyFrame = true,
                   .bindings = &sc_bindings,
                   .needs = {fmod::Ready}}) {}

    Option<float> strength{this, "strength", 1, 0.25f, 1.5f, {"How strong", "Насколько сильно"}, 0.25f};
    Option<float> seconds{this, "recovery_s", 5, 1, 12,
                          {"Seconds until you hear well again after an explosion",
                           "Секунды, за которые слух возвращается после взрыва"}, 0.5f};
    Option<bool> shots{this, "shots", true, {"Shots in closed rooms too", "И выстрелы в закрытых помещениях"}};
    Option<float> ringing{this, "ringing", 0, 0, 1, {"Ringing in the ears", "Звон в ушах"}, 0.1f};

    void Tick(const Frame& frame) override {
        sound::Space& space = sound::Space::Get();
        sound::Loud& loud = sound::Loud::Get();
        space.Update(frame);
        loud.Update(frame);
        const float closed = frame.inCave ? 0.8f : space.Closed();
        for (const sound::Loud::Sound& s : loud.New()) Hear(s, closed);
        if (!frame.paused) Recover(frame.dt);
        if (dull_ < 0.01f && target_ < 0.01f) {
            filter_.Remove();
            past_.Clear(PutBack);
            ring_.Stop();
            return;
        }
        if (!bus_) {
            bus_ = fmod::FindBus("bus:/SFX");
            for (const char* path : sound::kPastTheBus)
                if (const fmod::Event event = fmod::Find(path)) events_.push_back(event);
        }
        Shape(&filter_);
        filter_.On(bus_);
        past_.Step(
            events_, 12,
            [&](const fmod::Instance& sound, fmod::Filter& filter) {
                Shape(&filter);
                filter.On(sound);
                filter.Update();
            },
            PutBack);
        if (filter_.Update() && !told_) {
            told_ = true;
            LOGI("stunned_ears: the first blow, %.0f%% deaf", 100 * blow_);
        }
        if (ring_.Get()) ring_.Get().SetVolume(ringing * dull_);
    }

    void Reset() override {
        filter_.Remove();
        past_.Clear(PutBack);
        ring_.Stop(false);
        bus_ = {};
        events_.clear();
        dull_ = target_ = 0;
        slow_ = false;
    }

private:
    static void PutBack(const fmod::Instance&, fmod::Filter& filter) { filter.Remove(); }

    void Shape(fmod::Filter* filter) const {
        const float t = std::pow(dull_, 0.75f);
        filter->SetBand(0, fmod::Band::kLowPass24, 22000 * std::pow(kDeafest / 22000, t));
        // A shelf from 30 Hz up is a volume that nobody else has to share.
        filter->SetBand(1, fmod::Band::kHighShelf, 30, kQuieter * t);
    }

    void Hear(const sound::Loud::Sound& s, float closed) {
        float blow = 0;
        if (s.what->noise == sound::Noise::kBlast) {
            // 4 m away it is at its worst; walls keep the pressure in.
            const float reach = Lerp(17.0f, 26.0f, closed);
            blow = Lerp(0, 1, InverseLerp(reach, 4, s.distance));
        } else if (shots && s.what->noise == sound::Noise::kShot && !s.suppressed && s.distance < 6) {
            blow = 0.5f * InverseLerp(0.55f, 0.85f, closed);
        }
        blow = std::min(blow * strength, 1.0f);
        if (blow < 0.08f || blow <= std::max(target_, dull_)) return;
        target_ = blow_ = blow;
        slow_ = s.what->noise == sound::Noise::kBlast;
        if (slow_ && ringing > 0 && !ring_.IsPlaying())
            ring_.Start(fmod::Find("event:/combat/bombs/concussed"), {}, 0);
    }

    void Recover(float dt) {
        if (target_ > dull_) {
            dull_ = std::min(dull_ + dt / kStrike, target_);
            if (dull_ < target_) return;
        }
        target_ = 0;
        // A shot is forgotten at 0.45 per second, a blast in the time that is set.
        dull_ = std::max(dull_ - dt * (slow_ ? 1 / seconds : 0.45f), 0.0f);
    }

    fmod::Filter filter_;
    std::vector<fmod::Event> events_;
    sound::Followers<fmod::Filter> past_;  // what the bus does not reach
    fmod::Bus bus_;
    fmod::OwnEvent ring_;
    float dull_ = 0, target_ = 0, blow_ = 0;
    bool slow_ = false, told_ = false;
};

SC_FEATURE(StunnedEars);

}  // namespace
}  // namespace sc
