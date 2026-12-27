// Embers that rise from a burning fire and drift off with the wind, and now and
// then a crackle that throws a handful at once. The game's own fires have a few
// short-lived sparks at the logs; these go higher and further.
//
// Every burning fire of the game is in one list (Rendering.FireParticle), on
// every player's computer: campfires, bonfires, torches on a stand, burning
// ground.
#include "life_fx.h"

#include <vector>

namespace sc {
namespace {

SC_BINDINGS("fire_embers");
SC_CLASS(FireParticle, "Rendering", "FireParticle");
SC_FIELD(Fires, FireParticle, "static System.Collections.Generic.List<Rendering.FireParticle> FireParticles", Obj*);

constexpr float kFar = 18;         // metres
constexpr float kLookEvery = 0.5f;  // seconds
constexpr float kOpen = 8;         // metres above a fire in which a roof matters

class FireEmbers final : public Feature {
public:
    FireEmbers()
        : Feature({.id = "fire_embers",
                   .section = "particles",
                   .title = {"Embers over a fire", "Искры над костром"},
                   .help = {"Embers rise from a fire and drift with the wind; now and then the wood crackles",
                            "Над огнём поднимаются искры, их уносит ветер, а дрова иногда потрескивают"},
                   .bindings = &sc_bindings,
                   .needs = {life::Ready}}) {}

    Option<float> amount{this, "amount", 1, 0.25f, 3, {"How many embers", "Сколько искр"}, 0.25f};

    void Tick(const Frame& frame) override {
        if (frame.now >= lookAt_) {
            lookAt_ = frame.now + kLookEvery;
            Look(frame);
        }
        if (fires_.empty() || frame.gameDt <= 0) return;
        static const life::Recipe kEmbers{.look = {.name = "sotf-complete embers",
                                                   .maxParticles = 240,
                                                   .rate = 0,
                                                   .gravity = -0.02f,
                                                   .turbulence = 0.7f,
                                                   .turbulenceScale = 0.7f,
                                                   .fade = 0.03f,
                                                   .fadeOut = 0.6f},
                                          .glows = true,
                                          // The colour of the game's own sparks, less than half as bright.
                                          .tint = {85, 32, 2, 1},
                                          .nearFrom = 0.2f,
                                          .nearTo = 0.5f,
                                          .growFrom = 1,
                                          .growTo = 0.5f};
        if (!embers_.Make(kEmbers, frame.now)) return;
        const float wet = frame.rain == Rain::kNone || frame.snowing ? 1.0f : 0.6f;
        const float rate = 3.5f * (1 + 1.5f * frame.wind) * wet * amount;
        for (Fire& fire : fires_) {
            fire.owed = std::min(fire.owed + rate * frame.gameDt, 3.0f);
            for (; fire.owed >= 1; fire.owed -= 1) Throw(fire, 1);
            if (frame.now < fire.crackle) continue;
            const bool first = fire.crackle == 0;
            fire.crackle = frame.now + dice_.In(3, 11) / wet;
            if (first) continue;
            for (int i = static_cast<int>(dice_.In(4, 11) * amount); i > 0; --i) Throw(fire, 1.7f);
        }
    }

    void Reset() override {
        embers_.Destroy();
        fires_.clear();
        lookAt_ = -1e9;
    }

private:
    struct Fire {
        int32_t id = 0;
        Vec3 at{};
        float distance = 0;  // squared
        float room = kOpen;  // metres to what is above it
        float owed = 0;      // embers, as a fraction
        double crackle = 0;
        bool here = false;
    };

    // The nearest fires, and whether there is a roof over them.
    void Look(const Frame& frame) {
        const size_t most = frame.tier == Tier::kLow ? 1 : frame.tier == Tier::kMedium ? 3 : 6;
        for (Fire& fire : fires_) fire.here = false;
        if (!frame.inInventory && !frame.underwater) {
            for (Obj* burning : unity::ListItems(Fires.Get())) {
                if (!unity::Alive(burning)) continue;
                const Vec3 at = unity::Position(unity::TransformOf(burning));
                const float distance = SqrDistance(at, frame.cameraPos);
                if (distance > kFar * kFar) continue;
                const int32_t id = unity::InstanceId(burning);
                Fire* fire = nullptr;
                for (Fire& known : fires_)
                    if (known.id == id) fire = &known;
                if (!fire) {
                    fires_.push_back({.id = id});
                    fire = &fires_.back();
                }
                fire->at = at;
                fire->distance = distance;
                fire->here = true;
            }
        }
        std::erase_if(fires_, [](const Fire& fire) { return !fire.here; });
        std::sort(fires_.begin(), fires_.end(), [](const Fire& a, const Fire& b) { return a.distance < b.distance; });
        if (fires_.size() > most) fires_.resize(most);
        if (fires_.empty()) return;
        if (!mask_) mask_ = unity::LayerMaskOf({"Default", "BasicCollider", "Prop", "Terrain"});
        for (Fire& fire : fires_) {
            RaycastHit hit{};
            fire.room = unity::Raycast(fire.at + Vec3{0, 0.6f, 0}, {0, 1, 0}, kOpen, mask_, &hit) ? hit.distance + 0.6f
                                                                                                  : kOpen;
        }
        wind_ = life::Wind(frame);
        if (!told_) LOGI("fire_embers: %zu fires near the player", fires_.size());
        told_ = true;
    }

    void Throw(const Fire& fire, float force) {
        const float up = dice_.In(0.6f, 1.5f) * force;
        const float start = dice_.In(0.2f, 0.45f);
        // Under a roof an ember goes out before it gets there; noise carries it a little higher than its speed.
        const float room = std::max(fire.room - start - 0.3f, 0.3f);
        const float lifetime = std::min(dice_.In(1.2f, 3.4f), room / (up + 0.4f));
        const bool roofed = fire.room < kOpen;
        embers_.Put({.position = fire.at + dice_.Sideways() * dice_.In(0, 0.22f) + Vec3{0, start, 0},
                     .velocity = dice_.Sideways() * (dice_.In(0.05f, 0.35f) * force) + Vec3{0, up, 0} +
                                 wind_ * (roofed ? 0.1f : 0.45f),
                     .size = dice_.In(0.005f, 0.011f),
                     .lifetime = lifetime,
                     .color = {1, dice_.In(0.75f, 1.0f), 1, dice_.In(0.5f, 1.0f)}});
    }

    life::Emitter embers_;
    life::Dice dice_;
    std::vector<Fire> fires_;
    Vec3 wind_{};
    double lookAt_ = -1e9;
    int32_t mask_ = 0;
    bool told_ = false;
};

SC_FEATURE(FireEmbers);

}  // namespace
}  // namespace sc
