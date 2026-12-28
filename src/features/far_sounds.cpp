// Shots, blasts, falling trees and axes far away are heard after they are seen,
// one second for every 340 metres, and duller the farther they are.
//
// A new sound more than 25 m away is held for that time and goes on behind a
// low-pass filter. The game's own curves also end too early: the blast of an
// explosive arrow or of a gas bottle is silent from 30 m on, a time bomb from 200.
// Where the game would let a blast, a shot or a tree get lost, a dull copy carries
// it on, from its side.
#include <algorithm>

#include "feature.h"
#include "sound_loud.h"
#include "sound_space.h"

namespace sc {
namespace {

SC_BINDINGS("far_sounds");

constexpr float kFar = 25;        // metres from which on a sound is late
constexpr float kLongestWait = 2;  // seconds
constexpr float kCarried = 400;   // metres after which nothing is carried on
constexpr size_t kMost = 12;

// The highs are lost on the way.
float Cutoff(float metres) { return std::clamp(4200 * 100 / metres, 900.0f, 20000.0f); }

class FarSounds final : public Feature {
public:
    FarSounds()
        : Feature({.id = "far_sounds",
                   .section = "sound",
                   .title = {"Far sounds arrive late", "Далёкие звуки приходят позже"},
                   .help = {"A far shot, explosion or falling tree is heard after you see it, and dull: the farther, "
                            "the later. Explosions carry much farther than before.",
                            "Далёкий выстрел, взрыв или падение дерева слышно позже, чем видно, и глухо: чем "
                            "дальше, тем позже. Взрывы слышны гораздо дальше, чем раньше."},
                   .everyFrame = true,
                   .bindings = &sc_bindings,
                   .needs = {fmod::Ready}}) {}

    Option<bool> carry{this, "carry", true,
                       {"Explosions and shots carry farther", "Взрывы и выстрелы слышны дальше"}};

    void Tick(const Frame& frame) override {
        sound::Space::Get().Update(frame);
        sound::Loud& loud = sound::Loud::Get();
        loud.Update(frame);
        loud.DirectIsLate(frame.now, carry);
        sound::TickAll(&copies_, frame);
        rehearsal_.Tick(frame);
        for (size_t i = 0; i < held_.size();) {
            if (Step(&held_[i], frame)) {
                ++i;
                continue;
            }
            held_[i].dull.Remove();
            if (i + 1 < held_.size()) held_[i] = std::move(held_.back());
            held_.pop_back();
        }
        for (const sound::Loud::Sound& s : loud.New())
            if (s.distance > kFar) Hold(s, frame);
    }

    void Reset() override {
        for (Held& h : held_) {
            if (h.waits) h.sound.SetPaused(false);
            h.dull.Remove();
        }
        held_.clear();
        for (sound::Distant& copy : copies_) copy.Stop();
        copies_.clear();
        rehearsal_.Stop();
    }

private:
    struct Held {
        fmod::Instance sound;
        fmod::Filter dull;
        float wait = 0;
        bool waits = false;
    };

    void Hold(const sound::Loud::Sound& s, const Frame& frame) {
        const float wait = std::min(s.distance / sound::kSpeedOfSound, kLongestWait);
        if (held_.size() < kMost && sound::LoudnessAt(*s.what, s.distance) > -70) {
            Held h;
            h.sound = s.instance;
            h.wait = wait;
            h.waits = s.instance.SetPaused(true);
            h.dull.SetBand(0, fmod::Band::kLowPass12, Cutoff(s.distance));
            h.dull.On(s.instance);
            held_.push_back(std::move(h));
        }
        const bool carried = Carry(s, wait, frame);
        if (told_) return;
        told_ = true;
        LOGI("far_sounds: a sound %.0f m away is heard %.2f s later%s", s.distance, wait,
             carried ? ", carried on by a copy" : "");
    }

    bool Carry(const sound::Loud::Sound& s, float wait, const Frame& frame) {
        if (!carry || s.suppressed || s.what->noise == sound::Noise::kChop || s.distance > kCarried ||
            frame.inCave || frame.underwater || copies_.size() >= kMost)
            return false;
        // Walls keep the highs out, not the thump.
        const float closed = sound::Space::Get().Closed();
        const float db = sound::Carried(s.what->noise, s.distance) - 7 * closed;
        if (db < -46 || db < sound::LoudnessAt(*s.what, s.distance) + 4) return false;
        sound::Distant copy;
        if (!copy.Start(s, {s.position, wait, db, Lerp(Cutoff(s.distance), 500, 0.8f * closed), -9}, frame)) return false;
        copies_.push_back(std::move(copy));
        return true;
    }

    // False when it has ended.
    static bool Step(Held* h, const Frame& frame) {
        if (!h->sound.IsPlaying()) return false;
        const bool ready = h->dull.Update();
        if (!h->waits) return true;
        if (!frame.paused) h->wait -= frame.dt;
        if (h->wait <= 0 && (ready || h->wait < -0.1f)) {
            h->sound.SetPaused(false);
            h->waits = false;
        }
        return true;
    }

    std::vector<Held> held_;
    std::vector<sound::Distant> copies_;
    sound::Rehearsal rehearsal_;
    bool told_ = false;
};

SC_FEATURE(FarSounds);

}  // namespace
}  // namespace sc
