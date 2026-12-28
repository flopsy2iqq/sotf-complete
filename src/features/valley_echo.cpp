// The hills answer: a shot, a blast, a falling tree or an axe on wood comes back
// from slopes and cliffs that are really there, late, dull and from their side.
//
// Two rays per tick look for slopes that face the listener, 24 directions around
// and two heights, up to 430 m away, and again after 15 m of walking. A sound is
// answered by the one or two of them that would be heard best. The way it takes
// decides when it comes back and how dull it is. Trees around swallow it, so in
// a dense forest nothing answers, nor in a cave, under water or in a closed room.
#include <algorithm>
#include <array>

#include "feature.h"
#include "sound_loud.h"
#include "sound_space.h"

namespace sc {
namespace {

SC_BINDINGS("valley_echo");

constexpr float kReach = 430;
constexpr float kNearest = 33;   // metres: an echo from there comes 0.2 s after the sound
constexpr int kAround = 24, kHeights = 2, kRays = kAround * kHeights;
constexpr float kMoved = 15;     // metres until the hills are looked for again
constexpr float kWood = 25;      // metres around the listener in which trees count
constexpr float kFewTrees = 12, kManyTrees = 55;  // full echo, and none
constexpr size_t kMost = 6;      // echoes at a time

struct Hill {
    Vec3 point{};
    float faces = 0;  // 0..1: how squarely it faces the listener; 0: no hill
};

class ValleyEcho final : public Feature {
public:
    ValleyEcho()
        : Feature({.id = "valley_echo",
                   .section = "sound",
                   .title = {"The hills answer", "Эхо от холмов"},
                   .help = {"Shots, explosions, falling trees and the axe come back as an echo from the hills and "
                            "cliffs around you: strong in open country, not at all in a dense forest or indoors.",
                            "Выстрелы, взрывы, падающие деревья и удары топора возвращаются эхом от холмов и скал "
                            "вокруг: на просторе сильно, в густом лесу и в помещении эха нет."},
                   .everyFrame = true,
                   .bindings = &sc_bindings,
                   .needs = {fmod::Ready},
                   .yields = {compat::kSoundPhysics}}) {}

    Option<float> loudness{this, "loudness_db", 0, -12, 9,
                           {"Louder or quieter, dB", "Громче или тише, дБ"}, 1};

    void Tick(const Frame& frame) override {
        sound::Space& space = sound::Space::Get();
        sound::Loud& loud = sound::Loud::Get();
        space.Update(frame);
        loud.Update(frame);
        sound::TickAll(&echoes_, frame);
        rehearsal_.Tick(frame);
        const float open = frame.inCave || frame.underwater || space.Underground() ? 0 : space.Exposure();
        if (open < 0.3f) return;
        Look(frame);
        for (const sound::Loud::Sound& s : loud.New()) Answer(s, open, frame);
    }

    void Reset() override {
        for (sound::Distant& echo : echoes_) echo.Stop();
        echoes_.clear();
        rehearsal_.Stop();
        hills_ = found_ = {};
        ray_ = 0;
        looking_ = known_ = false;
        around_ = unity::Overlap{64};
        nextChop_ = -1e9;
    }

private:
    void Look(const Frame& frame) {
        if (!looking_) {
            if (known_ && Distance(frame.cameraPos, eye_) < kMoved) return;
            looking_ = true;
            ray_ = 0;
            found_ = {};
            if (mask_ == 0) {
                mask_ = unity::LayerMaskOf({"Default", "BasicCollider", "Terrain"});
                trees_ = unity::LayerMaskOf({"TreeWS"});
            }
            // From above the bushes, the player's own walls and the nearest hump.
            RaycastHit over{};
            const float up = unity::Raycast(frame.cameraPos, {0, 1, 0}, 8, mask_, &over) ? over.distance - 0.5f : 8;
            eye_ = frame.cameraPos + Vec3{0, std::max(up, 0.0f), 0};
            wood_ = static_cast<float>(around_.Sphere(frame.cameraPos, kWood, trees_).size());
        }
        for (int i = 0; i < 2 && ray_ < kRays; ++i, ++ray_) {
            const float a = 6.2831853f * (static_cast<float>(ray_ / kHeights) + 0.5f * static_cast<float>(ray_ % kHeights)) /
                            kAround;
            const Vec3 way = Normalized({std::cos(a), ray_ % kHeights ? 0.12f : 0.01f, std::sin(a)});
            RaycastHit hit{};
            if (!unity::Raycast(eye_, way, kReach, mask_, &hit) || hit.distance < kNearest) continue;
            const float faces = -Dot(way, hit.normal);
            if (faces > 0.25f) found_[static_cast<size_t>(ray_)] = {hit.point, std::min(faces, 1.0f)};
        }
        if (ray_ < kRays) return;
        looking_ = false;
        known_ = true;
        hills_ = found_;
    }

    // How loud it would be, in dB above an echo that has gone 200 m, and how late.
    struct Way {
        const Hill* hill = nullptr;
        float metres = 0, late = 0, db = -100;
    };
    Way WayOver(const Hill& hill, const sound::Loud::Sound& s, const Frame& frame) const {
        Way way{&hill};
        way.metres = Distance(s.position, hill.point) + Distance(hill.point, frame.cameraPos);
        way.late = (way.metres - s.distance) / sound::kSpeedOfSound;
        way.db = 14 * std::log10(200 / std::max(way.metres, 60.0f)) + 20 * std::log10(0.4f + 0.6f * hill.faces);
        return way;
    }

    void Answer(const sound::Loud::Sound& s, float open, const Frame& frame) {
        const bool chop = s.what->noise == sound::Noise::kChop;
        if (s.suppressed || s.distance > 150 || (chop && frame.now < nextChop_)) return;
        const float wood = 1 - InverseLerp(kFewTrees, kManyTrees, wood_);
        const float passes = wood * open;
        if (passes < 0.08f) return;
        const float shortest = chop ? 0.24f : 0.18f;
        Way first, second;
        for (const Hill& hill : hills_) {
            if (hill.faces <= 0) continue;
            const Way way = WayOver(hill, s, frame);
            if (way.late >= shortest && way.db > first.db) first = way;
        }
        if (!first.hill) return;
        const Vec3 side = Normalized(first.hill->point - frame.cameraPos);
        for (const Hill& hill : hills_) {
            if (hill.faces <= 0) continue;
            const Way way = WayOver(hill, s, frame);
            if (way.db > second.db && way.late > first.late + 0.22f &&
                Dot(side, Normalized(hill.point - frame.cameraPos)) < 0.64f)
                second = way;
        }
        const float itself = sound::Loud::Get().Heard(s);
        const float below = chop ? 10.0f : s.what->noise == sound::Noise::kTree ? 9.0f : 13.0f;
        const float base = s.what->db[0] - below + 20 * std::log10(passes) + loudness;
        Send(s, first, std::min(base + first.db, itself - 5), frame);
        if (second.hill) Send(s, second, std::min(base + second.db - 4, itself - 8), frame);
        if (chop) nextChop_ = frame.now + 0.3;
    }

    void Send(const sound::Loud::Sound& s, const Way& way, float db, const Frame& frame) {
        if (db < -48 || echoes_.size() >= kMost) return;
        sound::Distant echo;
        // Without far_sounds the sound itself is heard at once.
        const float wait = sound::Loud::Get().IsDirectLate() ? way.metres / sound::kSpeedOfSound : way.late;
        const float cutoff = 2800 * std::pow(100 / std::max(way.metres, 100.0f), 0.45f);
        if (!echo.Start(s, {way.hill->point, wait, db, cutoff, -7}, frame)) return;
        echoes_.push_back(std::move(echo));
        if (told_) return;
        told_ = true;
        LOGI("valley_echo: %d slopes around, %.0f trees near; the first echo comes from %.0f m, %.1f s later",
             static_cast<int>(std::count_if(hills_.begin(), hills_.end(), [](const Hill& h) { return h.faces > 0; })),
             wood_, Distance(way.hill->point, frame.cameraPos), wait);
    }

    std::vector<sound::Distant> echoes_;
    sound::Rehearsal rehearsal_;
    std::array<Hill, kRays> hills_{}, found_{};
    Vec3 eye_{};
    int ray_ = 0;
    bool looking_ = false, known_ = false, told_ = false;
    float wood_ = 0;
    int32_t mask_ = 0, trees_ = 0;
    unity::Overlap around_{64};
    double nextChop_ = -1e9;
};

SC_FEATURE(ValleyEcho);

}  // namespace
}  // namespace sc
