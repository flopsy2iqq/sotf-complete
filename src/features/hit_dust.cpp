// A log, plank, stone or pillar that is set into a building raises a little dust
// where it lands. Hits with a tool are not touched: the game already throws
// chips and dust there (Sons.Weapon.ImpactEffectManager).
//
// The game drops a placed piece into its place with an animation, on every
// player's computer, and keeps the renderers that are on their way in a list
// (ElementPlaceAnimationClip.AnimatingRenderersTr). The animation is a short
// drop with a bounce: a piece touches its place 0.05 s after it came into the
// list and lies still after 0.32 s.
#include "life_fx.h"

#include <vector>

namespace sc {
namespace {

SC_BINDINGS("hit_dust");
SC_CLASS(PlaceAnimation, "Construction", "ElementPlaceAnimationClip");
SC_FIELD(Animating, PlaceAnimation,
         "static System.Collections.Generic.List<UnityEngine.Transform> AnimatingRenderersTr", Obj*);
SC_CLASS(Element, "Construction", "StructureElement");
SC_FIELD(ElementProfile, Element, "Construction.ElementProfile _profile", Obj*);
SC_CLASS(Profile, "Construction", "ElementProfile");
SC_FIELD(IsRock, Profile, "System.Boolean _isRockStructure", bool);

constexpr float kFar = 25;             // metres: nobody sees a puff beyond
constexpr size_t kMostAtOnce = 24;     // a loaded or pasted building is not a landing
constexpr double kTouches = 0.05;      // seconds after the start of the animation

class HitDust final : public Feature {
public:
    HitDust()
        : Feature({.id = "hit_dust",
                   .section = "particles",
                   .title = {"Dust when building", "Пыль при строительстве"},
                   .help = {"A log, plank or stone that lands in its place raises a little dust; in winter, snow",
                            "Бревно, доска или камень, встав на место, поднимает немного пыли, а зимой снега"},
                   .bindings = &sc_bindings,
                   .needs = {life::Ready}}) {}

    Option<float> amount{this, "amount", 1, 0.25f, 2.5f, {"How much dust", "Сколько пыли"}, 0.25f};

    void Tick(const Frame& frame) override {
        dust_.WarmUp(frame);
        const auto list = unity::ListItems(Animating.Get());
        if (list.empty() && falling_.empty()) return;
        if (list.size() > kMostAtOnce) quietUntil_ = frame.now + 1;
        if (frame.now < quietUntil_) {
            falling_.clear();
            return;
        }
        for (Piece& piece : falling_) piece.listed = false;
        for (Obj* transform : list) {
            if (!unity::Alive(transform)) continue;
            const int32_t id = unity::InstanceId(transform);
            Piece* known = nullptr;
            for (Piece& piece : falling_)
                if (piece.id == id) known = &piece;
            if (known) known->listed = true;
            else Take(transform, id, frame);
        }
        for (size_t i = 0; i < falling_.size();) {
            Piece& piece = falling_[i];
            if (!piece.landed && (frame.now - piece.since >= kTouches || !piece.listed)) {
                piece.landed = true;
                // Taken away on its way, it is no landing.
                if (unity::Alive(piece.transform.Get())) Land(piece, frame);
            }
            if (piece.listed) {
                ++i;
                continue;
            }
            falling_[i] = std::move(falling_.back());
            falling_.pop_back();
        }
    }

    void Reset() override {
        falling_.clear();
        quietUntil_ = -1e9;
        dust_.Destroy();
    }

private:
    struct Piece {
        ManagedRef transform;
        int32_t id = 0;
        double since = 0;
        life::Box box;
        bool stone = false;
        bool listed = true, landed = false;
    };

    void Take(Obj* transform, int32_t id, const Frame& frame) {
        // The renderer is in its final place already; only its stand-in moves.
        life::Box box;
        if (SqrDistance(unity::Position(transform), frame.cameraPos) > kFar * kFar || !life::BoxOf(transform, &box))
            return;
        Piece piece;
        piece.transform.Set(transform);
        piece.id = id;
        piece.since = frame.now;
        piece.box = box;
        piece.stone = IsRock.Get(ElementProfile.Get(unity::GetComponentInParent(transform, Element)));
        falling_.push_back(std::move(piece));
    }

    void Land(const Piece& piece, const Frame& frame) {
        // A stick is no log: the smaller the piece, the less it raises.
        float volume = 8;
        for (const Vec3& half : piece.box.half) volume *= Length(half);
        const float weight = std::clamp(std::cbrt(volume / 0.7f), 0.0f, 1.2f);  // 0.7 m3: the box of a full log
        if (weight < 0.12f) return;
        dust_.Burst(piece.box, 0.7f * weight * amount, !piece.stone, piece.stone, frame);
        if (!told_) LOGI("hit_dust: first landing seen, a piece %.1f m long",
                         2 * Length(piece.box.half[piece.box.Longest()]));
        told_ = true;
    }

    std::vector<Piece> falling_;
    life::Dust dust_;
    double quietUntil_ = -1e9;
    bool told_ = false;
};

SC_FEATURE(HitDust);

}  // namespace
}  // namespace sc
