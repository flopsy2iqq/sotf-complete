// Crows that rise from the trees when there is a loud noise.
//
// A shot, a blast or a tree that comes down: out of the crowns near by burst a few
// crows, cawing, climb away from the noise, circle over the place for a while and
// then leave. After that the trees around are empty for some minutes, so the
// second magazine does not bring up a second flock.
//
// They come out of real trees of the game (life_places.h), and are pictures only
// (life_creatures.h): nobody can hit them, no enemy notices them.
#include "life_flight.h"
#include "life_places.h"
#include "life_voice.h"
#include "life_wings.h"
#include "sound_loud.h"

namespace sc {
namespace {

SC_BINDINGS("startled_crows");

constexpr float kHearing = 130;           // metres from the player to a noise that matters
constexpr float kEmpty = 90;              // metres around a tree they left
constexpr double kReturn = 300;           // seconds until others sit there
constexpr double kPause = 45;             // seconds between two alarms anywhere
constexpr float kFrom = 150, kTo = 230;   // metres in which a crow fades into the distance
constexpr life::Habit kHabit{2.5f, 6, 0.4f, 1.8f};
constexpr life::Paint kPaint{.name = "sotf-complete crows", .most = 18 * 29};

class StartledCrows final : public Feature {
public:
    StartledCrows()
        : Feature({.id = "startled_crows",
                   .section = "particles",
                   .title = {"Startled crows", "Вспугнутые вороны"},
                   .help = {"A shot, an explosion or a falling tree sends up the crows that sat in the trees near by",
                            "Выстрел, взрыв или упавшее дерево поднимают в воздух ворон, сидевших на деревьях рядом"},
                   .everyFrame = true,
                   .bindings = &sc_bindings,
                   .needs = {life::WingsReady, life::PlacesReady, fmod::Ready}}) {}

    void Tick(const Frame& frame) override {
        painter_.WarmUp(kPaint, frame);
        sound::Loud& loud = sound::Loud::Get();
        loud.Update(frame);
        if (!frame.inOutsideWorld || frame.inCave) return Clear();
        for (const sound::Loud::Sound& noise : loud.New())
            if (!noise.suppressed && noise.what->noise != sound::Noise::kChop) Rise(frame, noise);
        if (crows_.empty()) return;
        if (frame.gameDt > 0) {
            for (Crow& crow : crows_) Fly(crow, frame);
            std::erase_if(crows_, [&](const Crow& c) {
                return c.age > 4 && Distance(c.fly.at, frame.cameraPos) > kTo;
            });
            Call(frame);
        }
        if (crows_.empty()) return Clear();
        canvas_.Begin(frame.cameraPos);
        for (const Crow& c : crows_) {
            if (c.age < 0) continue;  // still sits
            const float distance = Distance(c.fly.at, frame.cameraPos);
            // Out of the leaves, not out of the air.
            const float alpha = life::Haze(distance, kFrom, kTo) * Clamp01(c.age * 5);
            const bool simple = frame.tier == Tier::kLow || distance > c.size * 75;
            life::DrawBird(canvas_, c.fly.Pose(c.size), life::kCrow, c.fly.beat, c.fly.power, alpha, simple);
        }
        painter_.Show(canvas_);
    }

    void Reset() override {
        Clear();
        painter_.Destroy();
        empty_.clear();
        next_ = -1e9;
        call_.Forget();
        flap_.Forget();
    }

private:
    struct Crow {
        life::Flyer fly;
        Vec3 home{}, away{};
        float age = 0;       // below 0: seconds until it flies up
        float size = 0.48f, radius = 0, turn = 1, high = 0, stays = 0, swerve = 0;
        bool heard = false;  // its wings
    };
    struct Left {
        Vec3 at;
        double until;
    };

    void Rise(const Frame& frame, const sound::Loud::Sound& noise) {
        if (frame.unseen || frame.now < next_ || frame.rain >= Rain::kHeavy || noise.distance > kHearing) return;
        // One's own shot startles what sits before one's eyes, not only overhead.
        const bool own = noise.distance < 6;
        const Vec3 ahead = Normalized({frame.cameraForward.x, 0, frame.cameraForward.z});
        const Vec3 around = own ? frame.playerPos + ahead * 34.0f : noise.position;
        life::Treetops(around, 42, 200, &trees_);
        std::erase_if(empty_, [&](const Left& l) { return l.until < frame.now; });
        std::erase_if(trees_, [&](const life::Treetop& t) {
            const Vec3 level{t.at.x - frame.cameraPos.x, 0, t.at.z - frame.cameraPos.z};
            const float distance = Length(level);
            return t.height < 9 || distance < 14 || distance > 85 ||
                   std::any_of(empty_.begin(), empty_.end(), [&](const Left& l) { return Distance(l.at, t.at) < kEmpty; });
        });
        if (trees_.empty() || !painter_.Make(kPaint, frame.now)) return;
        next_ = frame.now + kPause;
        const int trees = std::min(ByTier(frame.tier, 1, 2, 2, 3), static_cast<int>(trees_.size()));
        const size_t most = ByTier<size_t>(frame.tier, 6, 10, 14, 18);
        for (int i = 0; i < trees; ++i) {
            // Of a few trees the one that stands most in the picture.
            size_t best = 0;
            float good = -10;
            for (int t = 0; t < 4; ++t) {
                const auto n = static_cast<size_t>(dice_.Next() * static_cast<float>(trees_.size()));
                const float seen = Dot(Normalized(trees_[n].at - frame.cameraPos), frame.cameraForward);
                if (seen > good) {
                    good = seen;
                    best = n;
                }
            }
            const life::Treetop tree = trees_[best];
            const int count = static_cast<int>(dice_.In(3, 7.5f));
            Vec3 away = tree.at - noise.position;
            away.y = 0;
            away = Length(away) > 1 ? Normalized(away) : ahead;
            for (int c = 0; c < count && crows_.size() < most; ++c) {
                Crow crow;
                crow.home = tree.at;
                crow.away = Normalized(away + dice_.Sideways() * 0.7f);
                crow.fly.at = tree.at + Vec3{dice_.Around(1.6f), -dice_.In(0.8f, 3.5f), dice_.Around(1.6f)};
                crow.fly.velocity = crow.away * 2.5f + Vec3{0, 3.0f, 0};
                crow.fly.beat = dice_.In(0, 6.28f);
                crow.fly.change = 3;
                crow.age = -dice_.In(0.12f, 0.5f) - static_cast<float>(c) * dice_.In(0.04f, 0.3f);
                crow.size = life::kCrow.half * dice_.In(0.92f, 1.08f);
                crow.radius = dice_.In(16, 32);
                crow.turn = i % 2 ? 1.0f : -1.0f;
                crow.high = dice_.In(9, 22);
                crow.stays = dice_.In(14, 34);
                crow.swerve = dice_.In(0, 6.28f);
                crows_.push_back(crow);
            }
            empty_.push_back({tree.at, frame.now + kReturn});
        }
        calls_ = static_cast<int>(dice_.In(6, 11));
        nextCall_ = 0.35f;
        LOGI("startled_crows: %s %.0f m away, %zu crows rise from trees %.0f m away",
             noise.what->noise == sound::Noise::kTree ? "a falling tree" : "a shot", noise.distance, crows_.size(),
             Distance(crows_.back().home, frame.cameraPos));
    }

    void Fly(Crow& c, const Frame& frame) {
        const float dt = frame.gameDt;
        c.age += dt;
        if (c.age < 0) return;
        c.swerve += dt * 1.7f;
        const Vec3 restless{std::sin(c.swerve * 1.3f), 0.5f * std::sin(c.swerve * 2.3f), std::cos(c.swerve)};
        Vec3 wanted;
        if (c.age < 2.4f) {  // up and away
            wanted = c.away * 7.0f + Vec3{0, 4.2f, 0};
        } else if (c.age < c.stays) {
            wanted = life::Orbit(c.fly.at, c.home, c.radius, c.turn, 9) + life::Wind(frame) * 0.4f;
            wanted.y = std::clamp((c.home.y + c.high - c.fly.at.y) * 0.4f, -1.5f, 2.5f);
        } else {
            wanted = c.away * 10.5f + Vec3{0, 0.5f, 0};
        }
        c.fly.Steer(wanted + restless * 1.4f, c.age < 1 ? 4.0f : 2.0f, dt);
        c.fly.Beat(kHabit, life::kCrow.hertz * (c.age < 2.4f ? 1.5f : 1.0f), dice_, dt);
        if (!c.heard) {
            c.heard = true;
            Play(flap_, frame, c.fly.at, 2.5f);
        }
    }

    void Call(const Frame& frame) {
        if (calls_ <= 0 || crows_.empty() || (nextCall_ -= frame.gameDt) > 0) return;
        --calls_;
        nextCall_ = calls_ > 5 ? dice_.In(0.25f, 0.9f) : dice_.In(1.5f, 4.5f);
        const Crow& c = crows_[static_cast<size_t>(dice_.Next() * static_cast<float>(crows_.size()))];
        if (c.age > 0) Play(call_, frame, c.fly.at, 1.8f);
    }

    // The game's event is all but silent at 30 m, so it is played near the ear.
    static void Play(life::Voice& voice, const Frame& frame, Vec3 from, float gain) {
        const float distance = Distance(from, frame.cameraPos);
        voice.Once(frame, from, gain * std::min(16 / std::max(distance, 8.0f), 1.0f) * (0.2f + 0.8f * frame.openness), 5);
    }

    void Clear() {
        crows_.clear();
        painter_.Hide();
        calls_ = 0;
    }

    life::Painter painter_;
    life::Canvas canvas_;
    life::Dice dice_;
    std::vector<Crow> crows_;
    std::vector<Left> empty_;  // where they rose from
    std::vector<life::Treetop> trees_;
    life::Voice call_{"event:/ambient/fauna/crows/crow"}, flap_{"event:/ambient/fauna/birds/bird_large_flap"};
    double next_ = -1e9;
    float nextCall_ = 0;
    int calls_ = 0;
};
SC_FEATURE(StartledCrows);

}  // namespace
}  // namespace sc
