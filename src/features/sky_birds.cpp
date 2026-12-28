// Birds that cross the sky.
//
// Every few minutes, more often when the sun is low, something comes over: a
// loose flock of small birds, crows on their way, in autumn geese in a V that call
// to each other, in spring some that come back; around noon a bird of prey hangs
// over the highest ground near by and draws its circles. They come from far away
// and go far away, past where the player looks, and are real shapes with wings
// that beat (life_creatures.h), lit by the game.
//
// They are pictures only: nothing hears them, nothing can shoot them.
#include "life_flight.h"
#include "life_places.h"
#include "life_voice.h"
#include "life_wings.h"
#include "sky_fx.h"

namespace sc {
namespace {

SC_BINDINGS("sky_birds");

enum class Kind { kSmall, kCrows, kGeese, kHawk };

struct Manner {
    const char* what;
    const life::BirdLook* look;
    int fewest, most;
    float speed;           // m/s
    float low, high;       // metres above the ground
    float passFrom, passTo;       // metres from the player where it passes
    float spread;          // metres around the middle of the flock
    float restless;        // how much each one swerves, m/s
    float wander;          // how much the flock changes its way, radians a second
    life::Habit habit;
};
constexpr Manner kManners[] = {
    {"small birds", &life::kSmallBird, 14, 34, 11.5f, 18, 28, 10, 36, 6.5f, 2.6f, 0.16f, {0.35f, 0.9f, 0.18f, 0.45f}},
    {"crows", &life::kCrow, 5, 13, 9.5f, 20, 38, 15, 60, 11, 1.2f, 0.05f, {2.0f, 6.0f, 0.4f, 1.6f}},
    {"geese", &life::kGoose, 9, 21, 14, 42, 65, 25, 80, 0, 0.35f, 0.01f, {}},
    {"a bird of prey", &life::kHawk, 1, 1, 9, 32, 48, 40, 95, 0, 0.2f, 0, {0.8f, 1.8f, 9, 22}},
};

constexpr float kStart = 260;           // metres before the point where it is nearest
constexpr float kFrom = 190, kTo = 290;  // metres in which a bird fades into the distance
constexpr float kEar = 6;                // metres: their voices are played this near, where they can be heard
constexpr int kFine = 8;                // birds drawn with all their triangles, 29 instead of 8
constexpr life::Paint kPaint{.name = "sotf-complete birds", .most = 40 * 8 + kFine * 21};

class SkyBirds final : public Feature {
public:
    SkyBirds()
        : Feature({.id = "sky_birds",
                   .section = "particles",
                   .title = {"Birds in the sky", "Птицы в небе"},
                   .help = {"Flocks cross the sky, most of them in the morning and in the evening, geese in autumn; "
                            "around noon a bird of prey circles over a hill",
                            "По небу тянутся стаи, чаще утром и вечером, осенью летят гуси; около полудня над "
                            "холмом кружит хищная птица"},
                   .bindings = &sc_bindings,
                   .needs = {life::WingsReady, life::PlacesReady, life::SoundIfAny}}) {}

    Option<float> amount{this, "amount", 1, 0.25f, 4, {"How often", "Как часто"}, 0.25f};

    void Tick(const Frame& frame) override {
        painter_.WarmUp(kPaint, frame);
        const sky::State sky = sky::Look();
        if (!sky.known || !frame.inOutsideWorld || frame.inCave) return Clear();
        // Under water nothing is to be seen, but they go on.
        const bool flies = sky.sunHeight > -5 && frame.rain <= Rain::kLight && sky.storm < 0.2f;
        if (frame.gameDt > 0) {
            if (flies && !flock_.on) Wait(frame, sky);
            if (flock_.on) Move(frame, flies);
        }
        Draw(frame);
    }

    void Reset() override {
        Clear();
        painter_.Destroy();
        wait_ = -1;
        ground_ = 0;
        looked_ = false;
        for (life::Voice* voice : {&geeseCall_, &crowCall_, &eagleCry_}) voice->Forget();
    }

private:
    struct Bird {
        life::Flyer fly;
        Vec3 slot{};      // x to the right, y up, z ahead of the middle
        float turn = 0;   // of its swerving
        float size = 1;
    };
    struct Flock {
        bool on = false, leaves = false, called = false;
        Kind kind = Kind::kSmall;
        Vec3 at{}, center{};      // of the flock; of the circles of a bird of prey
        float yaw = 0, height = 0, radius = 0, side = 1, seen = 0, age = 0, stays = 0, call = 0;
        Vec3 Way() const { return {std::sin(yaw), 0, std::cos(yaw)}; }
    };

    static const Manner& Of(Kind kind) { return kManners[static_cast<size_t>(kind)]; }

    void Wait(const Frame& frame, const sky::State& sky) {
        const bool low = sky.sunHeight < 22;
        if (wait_ < 0) wait_ = dice_.In(15, 60);  // a new world begins with one soon
        // Under a roof nobody sees them: they come when the player steps out.
        if (wait_ > 4 || frame.openness > 0.35f) wait_ -= frame.gameDt * amount;
        if (wait_ > 0) return;
        wait_ = dice_.In(0.7f, 1.4f) * (low ? 95.0f : 170.0f) * (frame.season == Season::kWinter ? 1.8f : 1.0f);
        if (!painter_.Make(kPaint, frame.now) || !life::LandNear(frame.cameraPos)) return;
        Begin(frame, Choose(frame, low, sky.sunHeight));
    }

    Kind Choose(const Frame& frame, bool low, float sun) {
        const bool autumn = frame.season == Season::kAutumn, winter = frame.season == Season::kWinter;
        const float share[] = {
            winter ? 0.6f : autumn ? 3.5f : 2.5f,
            low ? 3.0f : 1.2f,
            autumn ? 5.0f : frame.season == Season::kSpring ? 1.6f : 0,
            sun > 25 && !winter ? 2.6f : 0,
        };
        float pick = dice_.Next() * (share[0] + share[1] + share[2] + share[3]);
        for (size_t i = 0; i < std::size(share); ++i)
            if ((pick -= share[i]) < 0) return static_cast<Kind>(i);
        return Kind::kCrows;
    }

    void Begin(const Frame& frame, Kind kind) {
        const Manner& m = Of(kind);
        Flock f;
        f.on = true;
        f.kind = kind;
        f.height = dice_.In(m.low, m.high);
        f.side = dice_.Next() < 0.5f ? 1.0f : -1.0f;
        // Where it is nearest lies in front of the player, and it crosses the view.
        const float view = std::atan2(frame.cameraForward.x, frame.cameraForward.z) + dice_.Around(0.6f);
        const Vec3 ahead{std::sin(view), 0, std::cos(view)};
        Vec3 nearest = frame.cameraPos + ahead * dice_.In(m.passFrom, m.passTo);
        f.yaw = view + f.side * dice_.In(1.15f, 2.0f);
        if (kind == Kind::kGeese) {
            // South in autumn, back north in spring; +z is north on the game's map.
            f.yaw = (frame.season == Season::kSpring ? 0.0f : 3.1416f) + dice_.Around(0.45f);
        }
        ground_ = life::GroundAt(nearest, frame.playerPos.y);
        if (kind == Kind::kHawk) {
            // Over the highest ground around: there the wind goes up.
            for (int i = 0; i < 6; ++i) {
                const float yaw = view + dice_.Around(1.3f), distance = dice_.In(m.passFrom, m.passTo);
                const Vec3 spot = frame.cameraPos + Vec3{std::sin(yaw), 0, std::cos(yaw)} * distance;
                const float ground = life::GroundAt(spot, -1e9f);
                if (ground > ground_) {
                    ground_ = ground;
                    nearest = spot;
                }
            }
            f.radius = dice_.In(17, 27);
            f.stays = dice_.In(70, 150);
            f.call = dice_.In(12, 30);
        } else {
            f.call = dice_.In(2, 6);
        }
        ground_ = std::max(ground_, sky::kSea);
        f.center = {nearest.x, ground_ + f.height, nearest.z};
        f.at = f.center - f.Way() * kStart;
        flock_ = f;
        looked_ = false;

        const float share = ByTier(frame.tier, 0.45f, 0.75f, 1.0f, 1.2f);
        const int count = m.most == 1 ? 1 : std::max(3, static_cast<int>(dice_.In(static_cast<float>(m.fewest),
                                                                               static_cast<float>(m.most)) * share));
        birds_.clear();
        for (int i = 0; i < count; ++i) {
            Bird b;
            if (kind == Kind::kGeese) {
                // Two lines behind the first, one often longer than the other.
                const int back = (i + 1) / 2;
                const float side = (i % 2 ? 1.0f : -1.0f) * f.side;
                b.slot = Vec3{side * 1.55f, 0, -1.9f} * static_cast<float>(i > count * 3 / 4 ? i - count * 3 / 8 : back);
                if (i > count * 3 / 4) b.slot.x = std::fabs(b.slot.x) * f.side;
                b.slot = b.slot + Vec3{dice_.Around(0.25f), dice_.Around(0.3f), dice_.Around(0.3f)};
            } else {
                b.slot = {dice_.Around(m.spread), dice_.Around(m.spread * 0.45f), dice_.Around(m.spread * 1.3f)};
            }
            b.turn = dice_.In(0, 6.28f);
            b.size = m.look->half * dice_.In(0.93f, 1.07f);
            b.fly.at = Place(b.slot);
            b.fly.velocity = f.Way() * m.speed;
            b.fly.beat = kind == Kind::kGeese ? static_cast<float>(i) * 0.9f : dice_.In(0, 6.28f);
            b.fly.change = dice_.In(0, m.habit.beatTo);
            birds_.push_back(b);
        }
        LOGI("sky_birds: %s, %d, %.0f m up, %.0f m from you at the nearest", m.what, count, f.height,
             std::hypot(nearest.x - frame.cameraPos.x, nearest.z - frame.cameraPos.z));
    }

    Vec3 Place(Vec3 slot) const {
        const Vec3 way = flock_.Way();
        return flock_.at + Vec3{way.z, 0, -way.x} * slot.x + Vec3{0, slot.y, 0} + way * slot.z;
    }

    void Move(const Frame& frame, bool flies) {
        const float dt = frame.gameDt;
        const Manner& m = Of(flock_.kind);
        flock_.age += dt;
        flock_.seen = MoveTowards(flock_.seen, flies ? 1.0f : 0.0f, dt / 2.5f);
        looks_ -= dt;
        if (!looked_ || looks_ <= 0) {  // the ground ahead, so that nothing flies into a hill
            looked_ = true;
            looks_ = 1;
            const Vec3 ahead = flock_.at + flock_.Way() * (m.speed * 2.5f);
            ground_ = std::max(life::GroundAt(ahead, ground_), sky::kSea);
        }
        const bool hawk = flock_.kind == Kind::kHawk;
        if (hawk) {
            Bird& b = birds_.front();
            flock_.leaves |= flock_.age > flock_.stays;
            flock_.center = flock_.center + life::Wind(frame) * (0.15f * dt);  // the warm air drifts
            const Vec3 away = b.fly.at - frame.cameraPos;
            Vec3 wanted = flock_.leaves ? Normalized({away.x, 0, away.z}) * (m.speed * 1.25f)
                                        : life::Orbit(b.fly.at, flock_.center, flock_.radius, flock_.side, m.speed);
            const float height = ground_ + flock_.height + 4 * std::sin(flock_.age * 0.13f);
            wanted.y = std::clamp((height - b.fly.at.y) * 0.25f, -1.1f, 1.1f);
            b.fly.Steer(wanted, 1.6f, dt);
            b.fly.Beat(m.habit, m.look->hertz, dice_, dt);
            flock_.at = b.fly.at;
        } else {
            flock_.yaw += m.wander * std::sin(flock_.age * 0.5f + flock_.side) * dt;
            const float height = ground_ + flock_.height;
            flock_.at = flock_.at + flock_.Way() * (m.speed * dt);
            flock_.at.y += std::clamp((height - flock_.at.y) * 0.4f, -3.0f, 3.5f) * dt;
            for (Bird& b : birds_) {
                b.turn += dt * 1.1f;
                const Vec3 swerve{std::sin(b.turn * 1.3f + b.size * 40), 0.5f * std::sin(b.turn * 2.1f), std::cos(b.turn)};
                Vec3 pull = (Place(b.slot) - b.fly.at) * 0.55f;
                if (const float strong = Length(pull); strong > 4) pull = pull * (4 / strong);
                Vec3 wanted = flock_.Way() * m.speed + pull + swerve * m.restless;
                // Small birds bound: up with every burst of beats, down in between.
                if (flock_.kind == Kind::kSmall) wanted.y += b.fly.beats ? 1.3f : -2.2f;
                b.fly.Steer(wanted, 2.5f, dt);
                b.fly.Beat(m.habit, m.look->hertz, dice_, dt);
            }
        }
        Sound(frame);
        const Vec3 off = flock_.at - frame.cameraPos;
        const bool gone = Length(off) > kTo + 20 && flock_.age > 5 && Dot(off, birds_.front().fly.velocity) > 0;
        if (gone || (!flies && flock_.seen <= 0)) Clear();
    }

    Vec3 FromThere(const Frame& frame) const {
        return frame.cameraPos + Normalized(flock_.at - frame.cameraPos) * kEar;
    }
    void Sound(const Frame& frame) {
        const float distance = Distance(flock_.at, frame.cameraPos);
        const float heard = flock_.seen * (0.25f + 0.75f * frame.openness) * (frame.underwater ? 0.1f : 1.0f);
        flock_.call -= frame.gameDt;
        if (flock_.kind == Kind::kGeese) {
            const float gain = heard * DbToGain(-6) * std::min(60 / std::max(distance, 30.0f), 1.3f) *
                               life::Haze(distance, 120, kTo);
            if (!geese_.IsPlaying() && gain > 0.02f && !flock_.called) {
                flock_.called = true;
                geese_.Start(geeseCall_.Event(frame.now), FromThere(frame), gain);
            }
            geese_.Get().SetPosition(FromThere(frame));
            geese_.Get().SetVolume(gain);
            return;
        }
        if (flock_.call > 0) return;
        flock_.call = dice_.In(4, 12) * (flock_.kind == Kind::kHawk ? 4.0f : 1.0f);
        const float gain = heard * life::Haze(distance, 60, 200);
        if (flock_.kind == Kind::kCrows) crowCall_.Once(frame, flock_.at, gain, kEar);
        if (flock_.kind == Kind::kHawk) eagleCry_.Once(frame, flock_.at, gain * 0.5f, kEar);
    }

    void Draw(const Frame& frame) {
        if (!flock_.on) return;
        const life::BirdLook& look = *Of(flock_.kind).look;
        canvas_.Begin(frame.cameraPos);
        int fine = frame.tier == Tier::kLow ? 0 : kFine;
        for (const Bird& b : birds_) {
            const float distance = Distance(b.fly.at, frame.cameraPos);
            const float alpha = flock_.seen * life::Haze(distance, kFrom, kTo);
            if (alpha < 0.01f) continue;
            // Below 12 pixels for half a wing nobody can tell the difference.
            const bool simple = distance > b.size * 75 || --fine < 0;
            life::DrawBird(canvas_, b.fly.Pose(b.size), look, b.fly.beat, b.fly.power, alpha, simple);
        }
        painter_.Show(canvas_);
    }

    void Clear() {
        if (!flock_.on && birds_.empty()) return;
        geese_.Stop();
        flock_ = {};
        birds_.clear();
        painter_.Hide();
    }

    life::Painter painter_;
    life::Canvas canvas_;
    life::Dice dice_;
    Flock flock_;
    std::vector<Bird> birds_;
    fmod::OwnEvent geese_;
    life::Voice geeseCall_{"event:/ambient/fauna/geese"}, crowCall_{"event:/ambient/fauna/crows/crow"},
        eagleCry_{"event:/SotF Events/Ambient/Birds/Eagles/eagle_bald_cry"};
    float wait_ = -1, looks_ = 0, ground_ = 0;
    bool looked_ = false;
};
SC_FEATURE(SkyBirds);

}  // namespace
}  // namespace sc
