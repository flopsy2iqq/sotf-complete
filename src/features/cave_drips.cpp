// Drops fall from the ceiling of a cave, all around the player.
//
// The game has drips in its caves, but at fixed places, some 13 to 22 m from
// where one happens to stand, and their sound is a loop beside them that knows
// nothing of any drop. These fill what lies between: a drop leaves the ceiling
// that is really there, falls to the floor or the water that is really there,
// and splashes. Now and then one is heard, where and when it lands. That is the
// game's own recording, with the echo of a cave in it: the event is a loop of
// single drops many seconds apart that begins with one at once, so it is ended
// before the second.
//
// The drops are lit like everything else. Without a lamp there is only the sound.
#include "cave_space.h"
#include "life_voice.h"

#include <vector>

namespace sc {
namespace {

constexpr float kFrom = 1.6f, kAround = 12;  // metres from the eye in which they fall
constexpr float kForget = 17;
constexpr double kKeep = 45;                 // seconds until a place dries up
constexpr float kHighest = 16;               // of a ceiling over the eye
constexpr float kLeastFall = 1.2f;
constexpr float kApart = 0.8f;
constexpr float kGravity = 9.81f;
constexpr double kRing = 1.7;                // seconds a drop and its echo last
constexpr float kEar = 9;                    // the event is silent from 15 m on

constexpr const char* kDrop = "event:/ambient/caves/cave_drips_loud";

const life::Recipe kDrops{.look = {.name = "sotf-complete cave drips",
                                   .maxParticles = 120,
                                   .rate = 0,
                                   .gravity = 1,
                                   .fade = 0,
                                   .stretch = 1.6f},
                          .tint = {1, 1, 1, 0.8f},
                          .nearFrom = 0.25f,
                          .nearTo = 0.6f,
                          .speedStretch = 0.014f};
const life::Recipe kSplashes{.look = {.name = "sotf-complete cave splashes",
                                      .maxParticles = 60,
                                      .rate = 0,
                                      .fade = 0.1f,
                                      .fadeOut = 0.6f},
                             .shape = life::Shape::kCrown,
                             .tint = {1, 1, 1, 0.6f},
                             .nearFrom = 0.3f,
                             .nearTo = 0.8f,
                             .growFrom = 0.4f,
                             .growTo = 1.25f};

class CaveDrips final : public Feature {
public:
    CaveDrips()
        : Feature({.id = "cave_drips",
                   .section = "particles",
                   .title = {"Dripping caves", "Капель в пещерах"},
                   .help = {"Drops fall from the ceiling of the caves around you and splash; now and then one is heard, "
                            "with an echo",
                            "В пещерах вокруг вас с потолка падают и разбиваются капли; порой слышно, как одна из них "
                            "упала, с эхом"},
                   .needs = {cave::Ready, life::SoundIfAny}}) {}

    Option<float> amount{this, "amount", 1, 0.25f, 3, {"How much it drips", "Насколько сильно капает"}, 0.25f};
    Option<float> loudness{this, "volume_db", -4, -24, 6, {"Loudness of a drop, dB", "Громкость капли, дБ"}, 1};

    void Tick(const Frame& frame) override {
        drops_.WarmUp(kDrops, frame);
        splashes_.WarmUp(kSplashes, frame);
        voice_.WarmUp(frame);
        for (Sound& s : sounds_)
            if (s.until > 0 && frame.now >= s.until) Quiet(s);
        if (frame.gameDt <= 0) return;
        if (!cave::InRock(frame) || frame.underwater || frame.inInventory) {
            places_.clear();
            falling_.clear();
            return;
        }
        Land(frame);
        if (!drops_.Make(kDrops, frame.now) || !splashes_.Make(kSplashes, frame.now)) return;
        for (size_t i = 0; i < places_.size();) {
            Place& p = places_[i];
            if (frame.now > p.until || SqrDistance(p.air, frame.cameraPos) > kForget * kForget) {
                p = places_.back();
                places_.pop_back();
                continue;
            }
            if (frame.now >= p.next) Drip(p, frame);
            ++i;
        }
        if (frame.now >= searchAt_ && places_.size() < ByTier<size_t>(frame.tier, 5, 13, 22, 30)) {
            searchAt_ = frame.now + 1.0 / 25;
            Search(frame);
        }
    }

    void Reset() override {
        drops_.Destroy();
        splashes_.Destroy();
        for (Sound& s : sounds_) Quiet(s);
        voice_.Forget();
        places_.clear();
        falling_.clear();
        searchAt_ = -1e9;
        heardAt_ = -1e9;
    }

private:
    struct Place {
        Vec3 ceiling{}, air{};
        float fall = 1;     // metres
        float every = 3;    // seconds between two drops
        double next = 0, until = 0;
    };
    struct Falling {
        Vec3 at{};
        double when = 0;
    };
    struct Sound {
        fmod::OwnEvent event;
        double until = 0;
    };

    static void Quiet(Sound& s) {
        s.event.Stop();
        s.until = 0;
    }

    void Search(const Frame& frame) {
        cave::Spot spot;
        if (!cave::Look(frame, dice_, kFrom, kAround, &spot)) return;
        for (const Place& p : places_)
            if (SqrDistance(p.air, spot.air) < kApart * kApart) return;
        Place p;
        if (!cave::Ceiling(spot.air, kHighest, &p.ceiling)) return;
        p.fall = p.ceiling.y - spot.floor.y;
        if (p.fall < kLeastFall) return;
        p.air = spot.air;
        // Some crevices run, most only drip.
        p.every = Lerp(1.1f, 6, dice_.Next()) / amount;
        p.next = frame.now + dice_.In(0.1f, 1) * p.every;  // or all would start with the search
        p.until = frame.now + kKeep * dice_.In(0.6f, 1.4f);
        places_.push_back(p);
        if (!told_)
            LOGI("cave_drips: it drips from a ceiling %.1f m above the %s", p.fall, spot.water ? "water" : "floor");
        told_ = true;
    }

    void Drip(Place& p, const Frame& frame) {
        p.next = frame.now + p.every * dice_.In(0.75f, 1.25f);
        const float time = std::sqrt(2 * p.fall / kGravity);
        const Vec3 at = p.ceiling + Vec3{dice_.Around(0.02f), -0.01f, dice_.Around(0.02f)};
        const float shade = dice_.In(0.85f, 1.0f);
        drops_.Put({.position = at,
                    .velocity = {0, 0, 0},
                    .size = dice_.In(0.012f, 0.018f),
                    .lifetime = time,
                    .color = {0.84f * shade, 0.9f * shade, 0.95f * shade, 1}});
        if (falling_.size() < 128) falling_.push_back({{at.x, p.ceiling.y - p.fall, at.z}, frame.now + time});
    }

    // The drops that arrive now.
    void Land(const Frame& frame) {
        for (size_t i = 0; i < falling_.size();) {
            if (frame.now < falling_[i].when) {
                ++i;
                continue;
            }
            const Vec3 at = falling_[i].at;
            falling_[i] = falling_.back();
            falling_.pop_back();
            const float size = dice_.In(0.045f, 0.08f);
            splashes_.Put({.position = at + Vec3{0, size * 0.36f, 0},
                           .velocity = {0, 0, 0},
                           .size = size,
                           .lifetime = dice_.In(0.14f, 0.24f),
                           .color = {0.84f, 0.9f, 0.95f, dice_.In(0.7f, 1.0f)}});
            if (frame.now >= heardAt_ && SqrDistance(at, frame.cameraPos) < kEar * kEar) Hear(at, frame);
        }
    }

    void Hear(Vec3 at, const Frame& frame) {
        for (Sound& s : sounds_) {
            if (s.until > 0) continue;
            heardAt_ = frame.now + dice_.In(1.5f, 6) / std::clamp<float>(amount, 0.5f, 2);
            if (!s.event.Start(voice_.Event(frame), at, DbToGain(loudness) * dice_.In(0.55f, 1))) return;
            s.event.Get().SetPitch(dice_.In(0.86f, 1.22f));  // small drops ring higher
            s.until = frame.now + kRing;
            if (!heard_) LOGI("cave_drips: the first drop is heard, %.1f m away", Distance(at, frame.cameraPos));
            heard_ = true;
            return;
        }
    }

    life::Emitter drops_, splashes_;
    life::Dice dice_;
    life::Voice voice_{kDrop};
    Sound sounds_[3];
    std::vector<Place> places_;
    std::vector<Falling> falling_;
    double searchAt_ = -1e9, heardAt_ = -1e9;
    bool told_ = false, heard_ = false;
};
SC_FEATURE(CaveDrips);

}  // namespace
}  // namespace sc
