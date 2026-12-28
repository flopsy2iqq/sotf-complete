// Crows that rise from the trees when there is a loud noise.
//
// A shot, a blast or a tree that comes down: out of the crowns near by a flock of
// crows bursts all at once, cawing, scatters to both sides, circles low over the
// trees and over the player for a while and then leaves. After that the trees
// around are empty for some minutes, so the second magazine does not bring up a
// second flock.
//
// They come out of real trees of the game (life_places.h), and are pictures only
// (life_creatures.h): nobody can hit them, no enemy notices them.
#include "life_flight.h"
#include "life_places.h"
#include "life_stage.h"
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
constexpr float kNearest = 12, kFarthest = 45;  // metres to the trees they rise from
constexpr size_t kMost = 26;
constexpr int kFine = 8;                  // crows drawn with all their triangles, 29 instead of 8
constexpr life::Habit kHabit{2.5f, 6, 0.4f, 1.8f};
constexpr life::Paint kPaint{.name = "sotf-complete crows", .most = static_cast<int>(kMost) * 8 + kFine * 21,
                             .fog = false, .shine = 0};

class StartledCrows final : public Feature {
public:
    StartledCrows()
        : Feature({.id = "startled_crows",
                   .section = "particles",
                   .title = {"Startled crows", "Вспугнутые вороны"},
                   .help = {"A shot, an explosion or a falling tree sends up the crows that sat in the trees near by",
                            "Выстрел, взрыв или упавшее дерево поднимают в воздух ворон, сидевших на деревьях рядом"},
                   .everyFrame = true,  // Loud::New() is there for one frame only: a slowed feature misses shots
                   .bindings = &sc_bindings,
                   .needs = {life::WingsReady, life::PlacesReady, fmod::Ready}}) {}

    void Tick(const Frame& frame) override {
        painter_.WarmUp(kPaint, frame);
        for (life::Voice* voice : {&call_, &flap_}) voice->WarmUp(frame);
        sound::Loud& loud = sound::Loud::Get();
        loud.Update(frame);
        if (!frame.inOutsideWorld || frame.inCave) return Clear();
        for (const sound::Loud::Sound& noise : loud.New())
            if (!noise.suppressed && noise.what->noise != sound::Noise::kChop && Hears(frame, noise.distance))
                Rise(frame, noise.position, noise.distance < 6,
                     noise.what->noise == sound::Noise::kTree ? "a falling tree" : "a shot", false);
        if (stage_.Asked() >= 0 && !staged_ && !frame.unseen) {
            Clear();
            Rise(frame, frame.cameraPos, true, "the autopilot", true);
        }
        if (crows_.empty()) return;
        if (frame.gameDt > 0) {
            for (Crow& crow : crows_) Fly(crow, frame);
            if (staged_ && crows_.front().age > 0.9f) {  // when there is something to photograph
                staged_ = false;
                stage_.Shown(static_cast<int>(crows_.size()), "crows", Distance(crows_.front().fly.at, frame.cameraPos),
                             2 * crows_.front().size);
            }
            std::erase_if(crows_, [&](const Crow& c) {
                return c.age > 4 && Distance(c.fly.at, frame.cameraPos) > kTo;
            });
            Call(frame);
        }
        if (crows_.empty()) return Clear();
        canvas_.Begin(frame.cameraPos);
        int fine = frame.tier == Tier::kLow ? 0 : kFine;
        for (const Crow& c : crows_) {
            if (c.age < 0) continue;  // still sits
            const float distance = Distance(c.fly.at, frame.cameraPos);
            // Out of the leaves, not out of the air.
            const float alpha = life::Haze(distance, kFrom, kTo) * Clamp01(c.age * 8);
            const bool simple = life::Coarse(c.size, distance) || --fine < 0;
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
        float size = 0.8f, radius = 0, turn = 1, high = 0, stays = 0, swerve = 0;
        bool heard = false;  // its wings
    };
    struct Left {
        Vec3 at;
        double until;
    };

    bool Hears(const Frame& frame, float distance) const {
        return !frame.unseen && frame.now >= next_ && frame.rain < Rain::kHeavy && distance <= kHearing;
    }

    // own: the player's shot startles what sits before their eyes, not only overhead.
    void Rise(const Frame& frame, Vec3 noise, bool own, const char* what, bool staged) {
        const Vec3 ahead = Normalized({frame.cameraForward.x, 0, frame.cameraForward.z});
        // Somebody else's, however far, those on that side of the player.
        const Vec3 there{noise.x - frame.playerPos.x, 0, noise.z - frame.playerPos.z};
        const Vec3 around = frame.playerPos + (own ? ahead * 26.0f : Normalized(there) * std::min(Length(there), 28.0f));
        life::Treetops(around, 40, 200, &trees_);
        if (staged) empty_.clear();
        std::erase_if(empty_, [&](const Left& l) { return l.until < frame.now; });
        std::erase_if(trees_, [&](const life::Treetop& t) {
            const Vec3 level{t.at.x - frame.cameraPos.x, 0, t.at.z - frame.cameraPos.z};
            const float distance = Length(level);
            return t.height < 9 || distance < kNearest || distance > kFarthest ||
                   std::any_of(empty_.begin(), empty_.end(), [&](const Left& l) { return Distance(l.at, t.at) < kEmpty; });
        });
        // For a picture they rise from the open sky where there are no trees.
        if (staged && trees_.empty()) trees_.push_back({life::InView(frame.cameraPos, frame.cameraForward, 24, 0.35f), 15});
        if (trees_.empty() || !painter_.Make(kPaint, frame.now)) return;
        staged_ = staged;
        next_ = frame.now + kPause;
        const int trees = std::min(ByTier(frame.tier, 2, 3, 3, 4), static_cast<int>(trees_.size()));
        const size_t most = ByTier<size_t>(frame.tier, 9, 15, 20, kMost);
        for (int i = 0; i < trees; ++i) {
            // Of a few trees the one that stands most in the picture, and near.
            size_t best = 0;
            float good = -10;
            for (int t = 0; t < 12; ++t) {
                const auto n = static_cast<size_t>(dice_.Next() * static_cast<float>(trees_.size()));
                const Vec3 to = trees_[n].at - frame.cameraPos;
                const float seen = Dot(Normalized(to), frame.cameraForward) - Length(to) / 120;
                if (seen > good) {
                    good = seen;
                    best = n;
                }
            }
            const life::Treetop tree = trees_[best];
            const int count = std::max(static_cast<int>(dice_.In(5, 9.5f)), static_cast<int>(most) / trees);
            Vec3 away = tree.at - noise;
            away.y = 0;
            away = Length(away) > 1 ? Normalized(away) : ahead;
            const Vec3 across{away.z, 0, -away.x};
            for (int c = 0; c < count && crows_.size() < most; ++c) {
                Crow crow;
                // Away from the noise, but across the view: straight away they would
                // shrink to dots before anybody has looked up.
                const float side = c % 2 ? 1.0f : -1.0f;
                crow.home = tree.at;
                crow.away = Normalized(across * (side * dice_.In(0.3f, 1)) + away * dice_.In(0, 0.6f));
                crow.fly.at = tree.at + Vec3{dice_.Around(2.2f), -dice_.In(0.3f, 3.5f), dice_.Around(2.2f)};
                crow.fly.velocity = crow.away * 3.5f + Vec3{0, 3.5f, 0};
                crow.fly.beat = dice_.In(0, 6.28f);
                crow.fly.change = 3;
                crow.age = -dice_.In(0.1f, 0.35f) - static_cast<float>(c) * 0.03f;
                crow.size = life::kCrow.half * life::kLargerBirds * dice_.In(0.92f, 1.08f);
                // Low over the crowns: higher up they leave the picture of a player who looks ahead.
                crow.radius = dice_.In(8, 17);
                crow.turn = side;
                crow.high = dice_.In(1, 6);
                crow.stays = dice_.In(16, 38);
                crow.swerve = dice_.In(0, 6.28f);
                crows_.push_back(crow);
            }
            empty_.push_back({tree.at, frame.now + kReturn});
        }
        calls_ = static_cast<int>(dice_.In(15, 22));
        flaps_ = 12;
        nextCall_ = 0.2f;
        const float distance = Distance(crows_.front().home, frame.cameraPos);
        LOGI("startled_crows: %s %.0f m away, %zu crows rise from trees %.0f m away: %.0f pixels", what,
             Distance(noise, frame.cameraPos), crows_.size(), distance, life::PixelsWide(2 * crows_.front().size, distance));
    }

    void Fly(Crow& c, const Frame& frame) {
        const float dt = frame.gameDt;
        c.age += dt;
        if (c.age < 0) return;
        c.swerve += dt * 1.7f;
        const Vec3 restless{std::sin(c.swerve * 1.3f), 0.5f * std::sin(c.swerve * 2.3f), std::cos(c.swerve)};
        Vec3 wanted;
        if (c.age < 1.8f) {  // up and to the sides
            wanted = c.away * 7.0f + Vec3{0, 3.0f, 0};
        } else if (c.age < c.stays) {
            wanted = life::Orbit(c.fly.at, c.home, c.radius, c.turn, 9) + life::Wind(frame) * 0.4f;
            wanted.y = std::clamp((c.home.y + c.high - c.fly.at.y) * 0.4f, -1.5f, 2.5f);
        } else {
            wanted = c.away * 10.5f + Vec3{0, 0.5f, 0};
        }
        c.fly.Steer(wanted + restless * 1.4f, c.age < 1 ? 4.0f : 2.0f, dt);
        c.fly.Beat(kHabit, life::kCrow.hertz * (c.age < 1.8f ? 1.5f : 1.0f), dice_, dt);
        if (!c.heard) {
            c.heard = true;
            if (flaps_-- > 0) Play(flap_, frame, c.fly.at, 4);
        }
    }

    void Call(const Frame& frame) {
        if (calls_ <= 0 || crows_.empty() || (nextCall_ -= frame.gameDt) > 0) return;
        --calls_;
        nextCall_ = calls_ > 6 ? dice_.In(0.12f, 0.5f) : dice_.In(1.5f, 4.5f);
        const Crow& c = crows_[static_cast<size_t>(dice_.Next() * static_cast<float>(crows_.size()))];
        if (c.age > 0) Play(call_, frame, c.fly.at, 3);
    }

    // The game's event is all but silent at 30 m, so it is played near the ear.
    static void Play(life::Voice& voice, const Frame& frame, Vec3 from, float gain) {
        const float distance = Distance(from, frame.cameraPos);
        voice.Once(frame, from, gain * std::min(24 / std::max(distance, 8.0f), 1.0f) * (0.2f + 0.8f * frame.openness), 5);
    }

    void Clear() {
        crows_.clear();
        painter_.Hide();
        calls_ = 0;
        staged_ = false;
    }

    life::Stage stage_{"startled_crows", {"crows"}};
    life::Painter painter_;
    life::Canvas canvas_;
    life::Dice dice_;
    std::vector<Crow> crows_;
    std::vector<Left> empty_;  // where they rose from
    std::vector<life::Treetop> trees_;
    life::Voice call_{"event:/ambient/fauna/crows/crow"}, flap_{"event:/ambient/fauna/birds/bird_large_flap"};
    double next_ = -1e9;
    float nextCall_ = 0;
    int calls_ = 0, flaps_ = 0;
    bool staged_ = false;  // the autopilot waits for them
};
SC_FEATURE(StartledCrows);

}  // namespace
}  // namespace sc
