// The smoke of the player's fires, as a sign over the forest.
//
// The game's smoke ends 13 m over a fire and never notices the wind. This one
// goes on from there: a column that grows wider, stands 55 m high in calm air and
// leans over, lower and longer, the stronger the wind blows. So the way home can
// be found from a hill. With a roof over the fire it comes out above the roof.
// Next to the fire it is thin, only a little more than the game's own smoke; it is
// as thick as a landmark has to be for somebody 50 m away and further.
//
// Every fire that burns is in one list of the game (Rendering.FireParticle), on
// every player's computer. Only campfires and bonfires a player has built get a
// column: they are pieces of a building with a place to cook. Village fires have
// their own smoke (distant_camps).
#include "life_fx.h"
#include "sky_fx.h"

namespace sc {
namespace {

SC_BINDINGS("fire_smoke");
SC_CLASS(FireParticle, "Rendering", "FireParticle");
SC_FIELD(Fires, FireParticle, "static System.Collections.Generic.List<Rendering.FireParticle> FireParticles", Obj*);
SC_CLASS(StructureElement, "Construction", "StructureElement");
SC_CLASS(CookingFire, "Construction", "CookingFireNew");

constexpr float kFar = 1200;         // metres
constexpr float kLookEvery = 1;      // seconds
constexpr float kGone = 90;          // a fire that leaves the list further away than this has only been unloaded
constexpr double kRemember = 600;    // and smokes on for so many seconds
constexpr float kHighestRoof = 14;   // more above a fire is no roof but a cave

const life::Recipe kColumn{.look = {.name = "sotf-complete fire smoke",
                                    .maxParticles = 470,
                                    .rate = 0,
                                    .turbulence = 0.28f,
                                    .turbulenceScale = 0.07f,
                                    .fade = 0.08f,
                                    .fadeOut = 0.62f},
                           .shape = life::Shape::kPuff,
                           .soft = 1.2f,
                           .nearFrom = 2,
                           .nearTo = 9,
                           .growFrom = 0.7f,
                           .growTo = 4.6f,
                           .largest = 0.6f,
                           .landmark = true};

// How much of the light it throws back. In the morning sun the wood under it does
// 0.12 of that, and the haze over the sea is as bright as something that throws
// back all: between the two it can be told from either.
constexpr float kDarkest = 0.42f, kLightest = 0.58f;

class FireSmoke final : public Feature {
public:
    FireSmoke()
        : Feature({.id = "fire_smoke",
                   .section = "particles",
                   .title = {"Smoke over your fires", "Дым над вашими кострами"},
                   .help = {"A tall column of smoke stands over the campfires you have built and leans with the wind; it can "
                            "be seen from far away",
                            "Над построенными кострами стоит высокий столб дыма, клонится по ветру и виден издалека"},
                   .bindings = &sc_bindings,
                   .needs = {life::Ready, sky::Ready}}) {}

    Option<float> amount{this, "amount", 1, 0.25f, 3, {"How thick the smoke is", "Густота дыма"}, 0.25f};

    void Tick(const Frame& frame) override {
        smoke_.WarmUp(kColumn, frame);
        if (frame.now >= lookAt_) {
            lookAt_ = frame.now + kLookEvery;
            Look(frame);
        }
        if (columns_.empty() || frame.gameDt <= 0 || !frame.inOutsideWorld || frame.inCave || !smoke_.Make(kColumn, frame.now))
            return;
        const Vec3 wind = life::Wind(frame);
        const float calm = 1 - Clamp01(frame.wind * 1.6f);
        const float rate = ByTier(frame.tier, 1.0f, 1.5f, 2.1f, 2.5f) * (frame.rain == Rain::kHeavy ? 0.7f : 1.0f);
        const size_t most = ByTier<size_t>(frame.tier, 1, 2, 4, 6);
        for (size_t i = 0; i < std::min(columns_.size(), most); ++i) {
            Column& c = columns_[i];
            const float thick = Lerp(0.17f, 1, SmoothStep(InverseLerp(12, 50, c.distance))) * amount;
            c.owed = std::min(c.owed + rate * frame.gameDt, 2.0f);
            for (; c.owed >= 1; c.owed -= 1) {
                const float shade = ToGamma(dice_.In(kDarkest, kLightest)), big = c.big ? 1.5f : 1.0f;
                smoke_.Put({.position = c.top + dice_.Sideways() * dice_.In(0, 0.3f),
                            .velocity = wind * dice_.In(0.75f, 1.0f) + dice_.Sideways() * 0.12f +
                                        Vec3{0, dice_.In(1.45f, 1.95f), 0},
                            .size = dice_.In(2.2f, 3.2f) * big,
                            .lifetime = Lerp(16, 30, calm) * dice_.In(0.85f, 1.05f),
                            .rotation = dice_.In(0, 6.28f),
                            .color = {shade, shade, shade * 1.015f, std::min(dice_.In(0.45f, 0.8f) * thick, 1.0f)}});
            }
        }
        if (!told_) LOGI("fire_smoke: over %zu fires, the next is %.0f m away", columns_.size(), columns_[0].distance);
        told_ = true;
    }

    void Reset() override {
        smoke_.Destroy();
        columns_.clear();
        others_.clear();
        lookAt_ = 0;
        told_ = false;
    }

private:
    struct Column {
        int32_t id = 0;
        Vec3 fire{}, top{};  // where the smoke begins
        float distance = 0, owed = 1;
        double seen = 0;     // when it was in the list for the last time
        bool big = false, here = false, open = true;
    };

    void Look(const Frame& frame) {
        for (Column& c : columns_) c.here = false;
        for (Obj* burning : unity::ListItems(Fires.Get())) {
            if (!unity::Alive(burning)) continue;
            const int32_t id = unity::InstanceId(burning);
            if (std::find(others_.begin(), others_.end(), id) != others_.end()) continue;
            Column* column = nullptr;
            for (Column& known : columns_)
                if (known.id == id) column = &known;
            if (!column) {
                Obj* piece = unity::GetComponentInParent(burning, StructureElement);
                const std::string name = piece ? unity::Name(unity::GameObjectOf(piece)) : "";
                // A standing torch cooks too, but nobody sees its smoke from afar.
                if (!piece || !unity::GetComponentInChildren(piece, CookingFire, true) || name.starts_with("Standing")) {
                    if (others_.size() > 200) others_.clear();
                    others_.push_back(id);
                    continue;
                }
                columns_.push_back({.id = id, .big = name.starts_with("BonFire")});
                column = &columns_.back();
            }
            column->fire = unity::Position(unity::TransformOf(burning));
            column->here = true;
            column->seen = frame.now;
        }
        std::erase_if(columns_, [&](Column& c) {
            c.distance = Distance(c.fire, frame.cameraPos);
            return c.distance > kFar || (!c.here && (c.distance < kGone || frame.now - c.seen > kRemember));
        });
        // One roof a second is enough; the first look at a fire counts.
        for (Column& c : columns_) FindTop(c);
        std::erase_if(columns_, [](const Column& c) { return !c.open; });
        std::sort(columns_.begin(), columns_.end(), [](const Column& a, const Column& b) { return a.distance < b.distance; });
    }

    // Over the fire, or over the roof above it.
    static void FindTop(Column& c) {
        c.top = c.fire + Vec3{0, 5, 0};
        if (!c.here) return;
        RaycastHit hit{};
        if (!sky::Below(c.fire, 70, 69, &hit)) return;
        const float roof = hit.point.y - c.fire.y;
        c.open = roof < kHighestRoof;
        c.top = {c.fire.x, c.fire.y + std::max(5.0f, roof + 0.6f), c.fire.z};
    }

    life::Emitter smoke_;
    life::Dice dice_;
    std::vector<Column> columns_;
    std::vector<int32_t> others_;  // fires that are something else
    double lookAt_ = 0;
    bool told_ = false;
};
SC_FEATURE(FireSmoke);

}  // namespace
}  // namespace sc
