// You hear how far the food on the fire is.
//
// A pot tells the player when it is done. Meat and fish on a stick do not: the
// game loops one sizzle from the moment they hang there until they are charred
// away. Here that sizzle starts softly and swells; a spit of fat says done, a
// flare that it will burn soon, a long hiss that it has, and after that it only
// smoulders.
//
// Searching the world for fires would cost a hitch, so the way goes from the
// sound to its source: FMOD lists the sizzles that play, the colliders around
// one lead to the fire, and the fire knows its spots.
//
// The host cooks: in somebody else's game the spots of the fire hold no times,
// and the sizzle stays the game's.
#include <algorithm>
#include <vector>

#include "feature.h"
#include "fmod.h"
#include "sound_instances.h"
#include "sound_space.h"

namespace sc {
namespace {

SC_BINDINGS("cooking_cues");
SC_CLASS(Surface, "Sons.Gameplay.Cooking", "CookingSurface");
SC_FIELD(SpotsOf, Surface,
         "System.Collections.Generic.List<Sons.Gameplay.Cooking.CookingSurfaceHookPoint> _cookingSurfaceHookPoints",
         Obj*);
SC_CLASS(Spot, "Sons.Gameplay.Cooking", "CookingSurfaceHookPoint");
SC_FIELD(Food, Spot, "Sons.Gameplay.PickUp _attachedPickup", Obj*);
SC_FIELD(CookLeft, Spot, "System.Single _cookTimeRemaining", float);
SC_FIELD(BurnLeft, Spot, "System.Single _burntTimeRemaining", float);
SC_FIELD(Sizzle, Spot, "FMOD.Studio.EventInstance _duringCookingAudio", sound::GameInstance);

constexpr const char* kSizzle = "event:/fire/burn_flesh";
constexpr const char* kDone = "event:/SotF Events/player sounds/Cooking/cooking_intoWater";
constexpr const char* kSoon = "event:/fire/fire_built_start";
constexpr const char* kBurnt = "event:/SotF Events/player sounds/Weapons/ArrowsUpgraded/ArrowFire_putOut";
constexpr float kSoonShare = 0.3f;  // of the time between done and burnt
constexpr float kHearing = 30;
constexpr size_t kMostSizzles = 16;

class CookingCues final : public Feature {
public:
    CookingCues()
        : Feature({.id = "cooking_cues",
                   .section = "sound",
                   .title = {"Listen to the cooking", "Готовка на слух"},
                   .help = {"Food on a fire sizzles louder as it cooks. A spit of fat means it is done, a flare that "
                            "it is about to burn, a long hiss that it has.",
                            "Еда на костре шипит всё громче. Брызги жира значат, что готово, вспышка, что вот-вот "
                            "подгорит, долгое шипение, что уже сгорело."},
                   .interval = 0.2f,
                   .bindings = &sc_bindings,
                   .needs = {fmod::Ready}}) {}

    Option<float> volume{this, "volume", 1, 0.1f, 2, {"Loudness of the signs", "Громкость сигналов"}, 0.05f};
    Option<bool> swell{this, "swell", true, {"The sizzle swells", "Шипение нарастает"}};

    void Tick(const Frame& frame) override {
        if (!sizzle_) sizzle_ = fmod::Find(kSizzle);
        sizzles_.Step(
            {&sizzle_, 1}, kMostSizzles,
            [&](const fmod::Instance& sizzle, Search& search) {
                if (frame.now < search.next) return;
                const Vec3 at = sizzle.Position();
                const bool audible = Distance(at, frame.cameraPos) < kHearing;
                // Once is enough for a host; a guest's fire, or something else
                // that burns, is looked at again now and then.
                search.next = frame.now + (audible ? 5 : 1);
                if (audible && !Known(sizzle)) TakeFireAt(at);
            },
            [](const fmod::Instance&, Search&) {});
        for (size_t i = 0; i < pieces_.size();) {
            if (Follow(&pieces_[i], frame)) {
                ++i;
                continue;
            }
            if (i + 1 < pieces_.size()) pieces_[i] = std::move(pieces_.back());
            pieces_.pop_back();
        }
    }

    void Reset() override {
        for (Piece& piece : pieces_) PutBack(&piece);
        pieces_.clear();
        sizzles_.Clear([](const fmod::Instance&, Search&) {});
        sizzle_ = {};
        around_ = unity::Overlap{48};
        mask_ = 0;
    }

private:
    struct Search {  // for the fire a sizzle belongs to
        double next = 0;
    };
    enum class Stage { kRaw, kDone, kSoon, kBurnt };
    struct Piece {  // of food on a spot of a fire
        ManagedRef spot;
        int32_t spotId, food;
        float cook, burn;  // when it was first seen
        Stage stage;
        fmod::Instance sizzle;
        Borrowed<float> loudness;
    };

    static Stage StageOf(float cook, float burn, float burnWhole) {
        if (cook > 0) return Stage::kRaw;
        if (burn <= 0) return Stage::kBurnt;
        return burn < burnWhole * kSoonShare ? Stage::kSoon : Stage::kDone;
    }

    bool Known(const fmod::Instance& sizzle) const {
        for (const Piece& piece : pieces_) {
            Obj* spot = piece.spot.Get();
            if (unity::Alive(spot) && Sizzle.Get(spot).handle == sizzle.handle) return true;
        }
        return false;
    }

    void TakeFireAt(Vec3 at) {
        if (mask_ == 0) mask_ = unity::LayerMaskOf({"PickUp", "Inventory"});  // the triggers one uses a fire with
        for (Obj* collider : around_.Sphere(at, 1.2f, mask_, true)) {
            if (!unity::Alive(collider)) continue;
            Obj* fire = unity::GetComponentInParent(collider, Surface);
            if (!fire) fire = unity::GetComponentInChildren(collider, Surface);
            if (!fire) continue;
            for (Obj* spot : unity::ListItems(SpotsOf.Get(fire)))
                if (unity::Alive(spot)) Take(spot);
            return;
        }
    }

    void Take(Obj* spot) {
        Obj* food = Food.Get(spot);
        if (!unity::Alive(food)) return;
        const int32_t id = unity::InstanceId(spot);
        for (const Piece& piece : pieces_)
            if (piece.spotId == id) return;
        const float cook = CookLeft.Get(spot), burn = BurnLeft.Get(spot);
        if (cook <= 0 && burn <= 0) return;  // burnt long ago, or a guest's fire without times
        Piece piece{{}, id, unity::InstanceId(food), std::max(cook, 1.0f), std::max(burn, 1.0f),
                    StageOf(cook, burn, burn), {}, {}};
        piece.spot.Set(spot);
        pieces_.push_back(std::move(piece));
    }

    // False when it was taken off the fire.
    bool Follow(Piece* piece, const Frame& frame) {
        Obj* spot = piece->spot.Get();
        Obj* food = unity::Alive(spot) ? Food.Get(spot) : nullptr;
        if (!unity::Alive(food) || unity::InstanceId(food) != piece->food) {
            PutBack(piece);
            return false;
        }
        const float cook = CookLeft.Get(spot), burn = BurnLeft.Get(spot);
        const Stage stage = StageOf(cook, burn, piece->burn);
        if (stage != piece->stage) {
            const bool further = stage > piece->stage;
            piece->stage = stage;
            const Vec3 at = unity::Position(unity::TransformOf(spot));
            if (further && Distance(at, frame.cameraPos) < kHearing) Sign(stage, at);
        }
        if (swell) Swell(piece, spot, cook, burn);
        else PutBack(piece);
        return true;
    }

    void Sign(Stage stage, Vec3 at) {
        const char* path = stage == Stage::kDone ? kDone : stage == Stage::kSoon ? kSoon : kBurnt;
        const float gain = stage == Stage::kDone ? 0.7f : stage == Stage::kSoon ? 0.6f : 2.0f;
        const bool played = static_cast<bool>(fmod::PlayOnce(fmod::Find(path), at, gain * volume));
        if (played && !told_) {
            told_ = true;
            LOGI("cooking_cues: the first sign from a fire");
        } else if (!played && !missing_) {
            missing_ = true;
            LOGW("cooking_cues: cannot play %s: %s", path, fmod::LastError().c_str());
        }
    }

    void Swell(Piece* piece, Obj* spot, float cook, float burn) {
        const fmod::Instance sizzle{Sizzle.Get(spot).handle};
        if (sizzle != piece->sizzle) {  // the fire went out and was lit again
            piece->loudness.Forget();
            piece->sizzle = sizzle;
        }
        if (!sizzle.Valid()) return;
        float gain = 0.4f;                                                       // smouldering
        if (cook > 0) gain = Lerp(1, 0.5f, cook / piece->cook);                  // raw to done
        else if (burn > 0) gain = Lerp(1.6f, 1, burn / piece->burn);             // done to burnt
        piece->loudness.Update(sizzle.Volume(), [&](float base) { return base * gain; },
                               [&](float v) { sizzle.SetVolume(v); });
    }
    static void PutBack(Piece* piece) {
        if (piece->sizzle.Valid())
            piece->loudness.Restore(piece->sizzle.Volume(), [&](float v) { piece->sizzle.SetVolume(v); });
        piece->loudness.Forget();
        piece->sizzle = {};
    }

    fmod::Event sizzle_;
    sound::Followers<Search> sizzles_;
    unity::Overlap around_{48};
    int32_t mask_ = 0;
    std::vector<Piece> pieces_;
    bool told_ = false, missing_ = false;
};

SC_FEATURE(CookingCues);

}  // namespace
}  // namespace sc
