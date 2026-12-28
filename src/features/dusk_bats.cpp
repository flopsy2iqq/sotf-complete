// Bats at dusk.
//
// When the sun touches the horizon a few bats hunt over the clearing in which the
// player stands: fast, in short turns, never straight, black against the sky. They
// come back for a while at sunrise. Whoever stands near the mouth of a cave at
// sunset sees more of them: once an evening a whole stream leaves it and spreads
// into the sky.
//
// The game's sky is black soon after sunset, and black on black nobody sees them:
// so they fly from a little before sunset until a little after, not in the night.
//
// Pictures only, as the birds (life_creatures.h). In winter they sleep.
#include "life_flight.h"
#include "life_places.h"
#include "life_stage.h"
#include "life_voice.h"
#include "life_wings.h"
#include "sky_fx.h"

namespace sc {
namespace {

SC_BINDINGS("dusk_bats");

constexpr float kHalf = 0.28f;     // metres, half the wings: a real one has 0.17, a dot over the trees
constexpr float kEarly = 5.5f, kLate = -3.5f;  // degrees of the sun's height between which they fly
constexpr float kFrom = 45, kTo = 75;  // metres in which one fades into the dusk
constexpr float kCave = 55;        // metres to the mouth of a cave
constexpr int kStream = 32;
constexpr float kStaged = 45;      // seconds they stay for the autopilot
constexpr float kRound = 5;        // seconds they go round over it before they part
constexpr life::Paint kPaint{.name = "sotf-complete bats", .most = (kStream + 18) * 20, .usual = 8 * 20, .fog = false, .shine = 0};

class DuskBats final : public Feature {
public:
    DuskBats()
        : Feature({.id = "dusk_bats",
                   .section = "particles",
                   .title = {"Bats at dusk", "Летучие мыши в сумерках"},
                   .help = {"At sunset and at sunrise bats hunt over clearings, and a stream of them leaves "
                            "the caves; none in rain and in winter",
                            "На закате и на восходе над полянами охотятся летучие мыши, а из пещер вылетает "
                            "целая вереница; в дождь и зимой их нет"},
                   .bindings = &sc_bindings,
                   .needs = {life::WingsReady, life::PlacesReady, life::SoundIfAny}}) {}

    Option<float> amount{this, "amount", 1, 0.5f, 3, {"How many bats", "Сколько мышей"}, 0.5f};

    void Tick(const Frame& frame) override {
        painter_.WarmUp(kPaint, frame);
        voice_.WarmUp(frame);
        const sky::State sky = sky::Look();
        if (!sky.known || !frame.inOutsideWorld || frame.inCave) return Clear();
        if (frame.gameDt <= 0) return;
        const bool dusk = sky.sunHeight < kEarly && sky.sunHeight > kLate;
        const bool flies = dusk && frame.season != Season::kWinter && frame.rain == Rain::kNone && sky.storm < 0.2f &&
                           frame.wind < 0.65f && !frame.unseen;
        if (!dusk) emptied_ = false;
        look_ -= frame.gameDt;
        if (flies && look_ <= 0) Look(frame);
        staged_ = std::max(staged_ - frame.gameDt, 0.0f);
        const int asked = frame.unseen ? -1 : stage_.Asked();
        if (asked >= 0 && painter_.Make(kPaint, frame.now)) Appear(frame, asked == 1);
        const size_t wanted = staged_ > 0 || (flies && land_ && frame.openness > 0.5f) ? Hunters(frame) : 0;
        Come(frame, wanted);
        if (bats_.empty()) {
            painter_.Hide();
            squeak_.Stop();
            return;
        }
        for (Bat& bat : bats_) Fly(bat, frame);
        std::erase_if(bats_, [](const Bat& b) { return b.leaves && b.seen <= 0; });
        Squeak(frame);
        canvas_.Begin(frame.cameraPos);
        for (const Bat& b : bats_) {
            const float alpha = b.seen * life::Haze(Distance(b.fly.at, frame.cameraPos), kFrom, kTo);
            if (alpha > 0.01f && b.waits <= 0) life::DrawBat(canvas_, b.fly.Pose(b.size), b.fly.beat, alpha);
        }
        painter_.Show(canvas_);
    }

    void Reset() override {
        Clear();
        painter_.Destroy();
        look_ = staged_ = 0;
        comes_ = 0;
        land_ = emptied_ = told_ = false;
        voice_.Forget();
    }

private:
    struct Bat {
        life::Flyer fly;
        Vec3 target{};
        float size = kHalf, change = 0, seen = 0, waits = 0, age = 0;
        bool leaves = false;
        bool stream = false;  // one of those that leave a cave
        Vec3 way{};           // into which it leaves
        Vec3 mouth{};         // of its cave
    };

    // For the autopilot: all that hunt, or a stream out of the nearest cave; without
    // one, out of the ground in front of the camera.
    void Appear(const Frame& frame, bool stream) {
        bats_.clear();
        if (stream) {
            Vec3 mouth, out;
            if (!life::CaveMouth(frame.cameraPos, kCave, &mouth, &out)) {
                mouth = life::InView(frame.cameraPos, frame.cameraForward, 16, 0);
                RaycastHit hit;
                mouth.y = sky::Below(mouth, 3, 20, &hit) ? hit.point.y : frame.playerPos.y;
                out = Normalized({frame.cameraPos.x - mouth.x, 0, frame.cameraPos.z - mouth.z});
            }
            Leave(frame, mouth, out);
        } else {
            staged_ = kStaged;
            for (size_t i = 0, count = Hunters(frame); i < count; ++i) {
                Bat b = Hunter();
                b.fly.at = life::InView(frame.cameraPos, frame.cameraForward, dice_.In(6, 9), 0.3f) +
                           Vec3{dice_.Around(2.5f), dice_.Around(1.5f), dice_.Around(2.5f)};
                b.fly.velocity = dice_.Sideways() * 6.0f;
                b.seen = 1;
                bats_.push_back(b);
            }
        }
        if (bats_.empty()) return stage_.Refuse("the option \"amount\" allows none");
        const Bat& first = bats_.front();
        stage_.Shown(static_cast<int>(bats_.size()), stream ? "bats leave a cave" : "bats",
                     Distance(first.fly.at, frame.cameraPos), 2 * first.size);
    }

    Bat Hunter() {
        Bat b;
        b.size = kHalf * dice_.In(0.85f, 1.1f);
        b.fly.beat = dice_.In(0, 6.28f);
        return b;
    }

    size_t Hunters(const Frame& frame) const {
        const float share = frame.season == Season::kAutumn ? 0.6f : 1.0f;
        return static_cast<size_t>(ByTier(frame.tier, 3, 5, 6, 8) * share * amount + 0.5f);
    }

    // Now and then: is this the island, and is there a cave whose bats have not left yet?
    void Look(const Frame& frame) {
        look_ = 5;
        land_ = life::LandNear(frame.cameraPos);
        Vec3 mouth, out;
        if (emptied_ || sky::Look().sunHeight > 4 || frame.hour < 12) return;  // they leave in the evening
        if (!life::CaveMouth(frame.cameraPos, kCave, &mouth, &out) || !painter_.Make(kPaint, frame.now)) return;
        // Only when the player looks more or less that way: it happens once an evening.
        if (Dot(Normalized(mouth - frame.cameraPos), frame.cameraForward) < 0.45f) {
            look_ = 0.5f;
            return;
        }
        emptied_ = true;
        Leave(frame, mouth, out);
    }

    void Leave(const Frame& frame, Vec3 mouth, Vec3 out) {
        const int count = static_cast<int>(kStream * ByTier(frame.tier, 0.35f, 0.7f, 1.0f, 1.0f));
        for (int i = 0; i < count; ++i) {
            Bat b;
            b.stream = true;
            b.size = kHalf * dice_.In(0.85f, 1.1f);
            b.waits = static_cast<float>(i) * dice_.In(0.08f, 0.2f);
            b.fly.at = mouth + Vec3{dice_.Around(0.7f), dice_.In(0.6f, 1.8f), dice_.Around(0.7f)};
            b.mouth = mouth + out * 5.0f;
            b.way = Normalized(out + dice_.Sideways() * 0.8f);
            b.fly.velocity = b.way * 6.0f + Vec3{0, 1.5f, 0};
            b.fly.beat = dice_.In(0, 6.28f);
            bats_.push_back(b);
        }
        const float distance = Distance(mouth, frame.cameraPos);
        LOGI("dusk_bats: %d leave a cave %.0f m away: %.0f pixels", count, distance, life::PixelsWide(2 * kHalf, distance));
    }

    void Come(const Frame& frame, size_t wanted) {
        const auto stay = std::count_if(bats_.begin(), bats_.end(), [](const Bat& b) { return !b.leaves && !b.stream; });
        const auto here = static_cast<size_t>(stay);
        if (here > wanted) {
            for (Bat& b : bats_)
                if (!b.stream && !b.leaves) {
                    b.leaves = true;
                    break;
                }
            return;
        }
        if (here == wanted || frame.now < comes_ || !painter_.Make(kPaint, frame.now)) return;
        comes_ = frame.now + dice_.In(0.5f, 2.5f);  // the light does not last
        Bat b = Hunter();
        const float yaw = std::atan2(frame.cameraForward.x, frame.cameraForward.z) + dice_.Around(1.2f);
        b.fly.at = frame.cameraPos + Vec3{std::sin(yaw), 0, std::cos(yaw)} * dice_.In(26, 38) + Vec3{0, dice_.In(9, 15), 0};
        b.fly.velocity = Normalized(frame.cameraPos - b.fly.at) * 7.0f;
        b.target = b.fly.at;
        bats_.push_back(b);
        if (!told_) LOGI("dusk_bats: they hunt over you, at most %zu", wanted);
        told_ = true;
    }

    void Fly(Bat& b, const Frame& frame) {
        const float dt = frame.gameDt;
        if (b.waits > 0) {
            b.waits -= dt;
            return;
        }
        b.age += dt;
        // The stream spreads into the sky, and is gone.
        if (b.stream && b.age > 13) b.leaves = true;
        b.seen = MoveTowards(b.seen, b.leaves ? 0.0f : 1.0f, dt / (b.leaves ? 3.0f : 0.6f));
        b.change -= dt;
        if (b.change <= 0) {
            // After one insect, then the next.
            b.change = dice_.In(0.25f, 0.9f);
            if (b.stream) {
                b.target = b.fly.at + b.way * (b.age < kRound ? 0.0f : 9.0f) +
                           Vec3{dice_.Around(4.5f), dice_.In(0.8f, 3.6f), dice_.Around(4.5f)};
            } else {
                // Most of the time where the player looks, and low enough to be in the picture.
                const float range = b.leaves ? 60.0f : dice_.In(5, 13);
                const float yaw = std::atan2(frame.cameraForward.x, frame.cameraForward.z) +
                                  dice_.Around(b.leaves || dice_.Next() < 0.25f ? 3.14f : 0.9f);
                b.target = frame.cameraPos + Vec3{std::sin(yaw) * range, range * dice_.In(0.22f, 0.7f) + 1, std::cos(yaw) * range};
            }
        }
        Vec3 wanted = Normalized(b.target - b.fly.at) * (b.stream ? 8.0f : 6.2f);
        // Out of the cave they first go round, higher and higher, as smoke does.
        if (b.stream && b.age < kRound) {
            const Vec3 jerk = (b.target - b.fly.at) * 0.5f;
            wanted = life::Orbit(b.fly.at, b.mouth, 3.5f + b.age, 1, 7.5f) + Vec3{jerk.x, 1.9f, jerk.z};
        }
        // Never into the face of the player.
        const Vec3 off = b.fly.at - frame.cameraPos;
        if (const float gap = Length(off); gap < 3) wanted = wanted + Normalized(off + Vec3{0, 0.5f, 0}) * ((3 - gap) * 6);
        b.fly.Steer(wanted, 3.4f, dt);
        b.fly.beat = std::fmod(b.fly.beat + dt * 6.2831853f * 10.5f, 6.2831853f);
    }

    void Squeak(const Frame& frame) {
        const Bat* nearest = nullptr;
        for (const Bat& b : bats_)
            if (b.waits <= 0 && (!nearest || Distance(b.fly.at, frame.cameraPos) < Distance(nearest->fly.at, frame.cameraPos)))
                nearest = &b;
        if (!nearest) return;
        if (!squeak_.IsPlaying() && !squeak_.Start(voice_.Event(frame), nearest->fly.at, 0)) return;
        squeak_.Get().SetPosition(nearest->fly.at);
        squeak_.Get().SetVolume(nearest->seen * 0.8f * frame.openness);
    }

    void Clear() {
        bats_.clear();
        squeak_.Stop();
        painter_.Hide();
    }

    life::Stage stage_{"dusk_bats", {"bats", "cave"}};
    life::Painter painter_;
    life::Canvas canvas_;
    life::Dice dice_;
    std::vector<Bat> bats_;
    fmod::OwnEvent squeak_;
    life::Voice voice_{"event:/ambient/fauna/bat_squeak"};
    double comes_ = 0;
    float look_ = 0;
    float staged_ = 0;  // seconds they still stay for the autopilot
    bool land_ = false, emptied_ = false, told_ = false;
};
SC_FEATURE(DuskBats);

}  // namespace
}  // namespace sc
