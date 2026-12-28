// Bats at dusk.
//
// When the sun has gone and there is still light in the sky, a few bats hunt over
// the clearing in which the player stands: fast, in short turns, never straight.
// They come back for a while before sunrise. Whoever stands near the mouth of a
// cave at nightfall sees more of them: once an evening a whole stream leaves it
// and spreads into the sky.
//
// Pictures only, as the birds (life_creatures.h). In winter they sleep.
#include "life_flight.h"
#include "life_places.h"
#include "life_voice.h"
#include "life_wings.h"
#include "sky_fx.h"

namespace sc {
namespace {

SC_BINDINGS("dusk_bats");

constexpr float kHalf = 0.17f;     // metres, half the wings
constexpr float kFrom = 45, kTo = 75;  // metres in which one fades into the dusk
constexpr float kCave = 55;        // metres to the mouth of a cave
constexpr int kStream = 26;
constexpr float kRound = 5;        // seconds they go round over it before they part
constexpr life::Paint kPaint{.name = "sotf-complete bats", .most = (kStream + 8) * 20, .thick = 0.5f};

class DuskBats final : public Feature {
public:
    DuskBats()
        : Feature({.id = "dusk_bats",
                   .section = "particles",
                   .title = {"Bats at dusk", "Летучие мыши в сумерках"},
                   .help = {"At nightfall and before sunrise bats hunt over clearings, and a stream of them leaves "
                            "the caves; none in rain and in winter",
                            "В сумерках и перед рассветом над полянами охотятся летучие мыши, а из пещер вылетает "
                            "целая вереница; в дождь и зимой их нет"},
                   .bindings = &sc_bindings,
                   .needs = {life::WingsReady, life::PlacesReady, life::SoundIfAny}}) {}

    Option<float> amount{this, "amount", 1, 0.5f, 3, {"How many bats", "Сколько мышей"}, 0.5f};

    void Tick(const Frame& frame) override {
        painter_.WarmUp(kPaint, frame);
        const sky::State sky = sky::Look();
        if (!sky.known || !frame.inOutsideWorld || frame.inCave) return Clear();
        if (frame.gameDt <= 0) return;
        const bool dusk = sky.sunHeight < 1.5f && sky.sunHeight > -13;
        const bool flies = dusk && frame.season != Season::kWinter && frame.rain == Rain::kNone && sky.storm < 0.2f &&
                           frame.wind < 0.65f && !frame.unseen;
        if (!dusk) emptied_ = false;
        look_ -= frame.gameDt;
        if (flies && look_ <= 0) Look(frame);
        const size_t wanted = flies && land_ && frame.openness > 0.5f ? Hunters(frame) : 0;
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
        look_ = 0;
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

    size_t Hunters(const Frame& frame) const {
        const float share = frame.season == Season::kAutumn ? 0.6f : 1.0f;
        return static_cast<size_t>(ByTier(frame.tier, 2, 4, 5, 6) * share * amount + 0.5f);
    }

    // Now and then: is this the island, and is there a cave whose bats have not left yet?
    void Look(const Frame& frame) {
        look_ = 5;
        land_ = life::LandNear(frame.cameraPos);
        Vec3 mouth, out;
        if (emptied_ || sky::Look().sunHeight > -1 || frame.hour < 12) return;  // they leave in the evening
        if (!life::CaveMouth(frame.cameraPos, kCave, &mouth, &out) || !painter_.Make(kPaint, frame.now)) return;
        // Only when the player looks more or less that way: it happens once an evening.
        if (Dot(Normalized(mouth - frame.cameraPos), frame.cameraForward) < 0.45f) {
            look_ = 0.5f;
            return;
        }
        emptied_ = true;
        const int count = static_cast<int>(kStream * ByTier(frame.tier, 0.35f, 0.7f, 1.0f, 1.0f));
        for (int i = 0; i < count; ++i) {
            Bat b;
            b.stream = true;
            b.size = kHalf * dice_.In(0.85f, 1.1f);
            b.waits = static_cast<float>(i) * dice_.In(0.12f, 0.3f);
            b.fly.at = mouth + Vec3{dice_.Around(0.7f), dice_.In(0.6f, 1.8f), dice_.Around(0.7f)};
            b.mouth = mouth + out * 5.0f;
            b.way = Normalized(out + dice_.Sideways() * 0.8f);
            b.fly.velocity = b.way * 6.0f + Vec3{0, 1.5f, 0};
            b.fly.beat = dice_.In(0, 6.28f);
            bats_.push_back(b);
        }
        LOGI("dusk_bats: %d leave a cave %.0f m away", count, Distance(mouth, frame.cameraPos));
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
        comes_ = frame.now + dice_.In(1.5f, 7);
        Bat b;
        b.size = kHalf * dice_.In(0.85f, 1.1f);
        const float yaw = std::atan2(frame.cameraForward.x, frame.cameraForward.z) + dice_.Around(1.2f);
        b.fly.at = frame.cameraPos + Vec3{std::sin(yaw), 0, std::cos(yaw)} * dice_.In(26, 38) + Vec3{0, dice_.In(9, 15), 0};
        b.fly.velocity = Normalized(frame.cameraPos - b.fly.at) * 7.0f;
        b.target = b.fly.at;
        b.fly.beat = dice_.In(0, 6.28f);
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
                const float range = b.leaves ? 60.0f : dice_.In(4, 17);
                b.target = frame.cameraPos + dice_.Sideways() * range + Vec3{0, dice_.In(3.2f, 10), 0};
            }
        }
        Vec3 wanted = Normalized(b.target - b.fly.at) * (b.stream ? 8.5f : 7.0f);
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
        if (!squeak_.IsPlaying() && !squeak_.Start(voice_.Event(frame.now), nearest->fly.at, 0)) return;
        squeak_.Get().SetPosition(nearest->fly.at);
        squeak_.Get().SetVolume(nearest->seen * 0.8f * frame.openness);
    }

    void Clear() {
        bats_.clear();
        squeak_.Stop();
        painter_.Hide();
    }

    life::Painter painter_;
    life::Canvas canvas_;
    life::Dice dice_;
    std::vector<Bat> bats_;
    fmod::OwnEvent squeak_;
    life::Voice voice_{"event:/ambient/fauna/bat_squeak"};
    double comes_ = 0;
    float look_ = 0;
    bool land_ = false, emptied_ = false, told_ = false;
};
SC_FEATURE(DuskBats);

}  // namespace
}  // namespace sc
