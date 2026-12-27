// Water runs off the edge of a roof, in the rain and for a while after it.
//
// The game does not know where a roof ends, so the edges are felt out with a ray
// or two per tick: from a covered place outwards until the sky is open, then
// halving the step. The slope of the roof there says whether water runs to that
// side at all. A found edge drips until the player has gone or it is time to
// look again; anything that covers counts, also a rock.
#include "life_fx.h"

#include <vector>

namespace sc {
namespace {

constexpr float kAround = 10;       // metres around the player in which edges are looked for
constexpr float kForget = 15;
constexpr double kKeep = 40;        // seconds until an edge has to be found again
constexpr float kCeiling = 9;       // how far up a roof is looked for
constexpr float kStep = 0.5f;       // of the way outwards
constexpr int kSteps = 9;
constexpr int kHalvings = 5;        // half a metre becomes 1.6 cm
constexpr float kGaps[] = {0.4f, 0.9f};  // covered again this far on: a hole in the roof, not its edge
constexpr float kApart = 0.22f;     // metres between two dripping points
constexpr float kLeastFall = 0.7f;
constexpr float kGravity = 9.81f;

class RoofDrips final : public Feature {
public:
    RoofDrips()
        : Feature({.id = "roof_drips",
                   .section = "particles",
                   .title = {"Dripping roofs", "Капель с крыш"},
                   .help = {"Water drips from the edges of roofs in the rain and for a while after it",
                            "Во время дождя и некоторое время после него с краёв крыш капает вода"},
                   .needs = {life::Ready}}) {}

    Option<float> amount{this, "amount", 1, 0.25f, 3, {"How much it drips", "Насколько сильно капает"}, 0.25f};

    void Tick(const Frame& frame) override {
        drops_.WarmUp(Drops(), frame);
        splashes_.WarmUp(Splashes(), frame);
        const float flow = Flow(frame) * amount;
        if (frame.gameDt <= 0) return;
        Land(frame);
        if (flow <= 0) {
            edges_.clear();
            search_ = {};
            return;
        }
        if (!drops_.Make(Drops(), frame.now) || !splashes_.Make(Splashes(), frame.now)) return;
        if (!mask_) mask_ = unity::LayerMaskOf({"Default", "BasicCollider", "Prop", "Terrain"});

        for (size_t i = 0; i < edges_.size();) {
            Edge& edge = edges_[i];
            const Vec3 away = edge.point - frame.playerPos;
            if (frame.now > edge.until || away.x * away.x + away.z * away.z > kForget * kForget) {
                edges_[i] = edges_.back();
                edges_.pop_back();
                continue;
            }
            if (frame.now >= edge.next) Drip(edge, flow, frame);
            ++i;
        }
        if (frame.now >= searchAt_ && edges_.size() < Most(frame)) {
            searchAt_ = frame.now + 1.0 / 40;
            Search(frame);
        }
    }

    void Reset() override {
        drops_.Destroy();
        splashes_.Destroy();
        edges_.clear();
        falling_.clear();
        search_ = {};
        searchAt_ = -1e9;
    }

    size_t EdgesForTest() const { return edges_.size(); }

private:
    struct Edge {
        Vec3 point{};
        float fall = 1;      // metres to the ground
        bool water = false;  // it ends in a lake
        float pace = 1;      // some places drip faster than others
        double next = 0, until = 0;
        Vec3 outwards{};
    };
    struct Falling {
        Vec3 at{};
        double when = 0;
    };
    enum class Stage { kStart, kOutwards, kHalve, kCheck, kBeyond };
    struct SearchState {
        Stage stage = Stage::kStart;
        Vec3 inside{}, outside{}, outwards{};
        Vec3 runs{};     // where the water goes
        float roof = 0;  // height of its underside over `inside`
        int count = 0;
    };

    static const life::Recipe& Drops() {
        static const life::Recipe r{.look = {.name = "sotf-complete roof drips",
                                             .maxParticles = 220,
                                             .rate = 0,
                                             .gravity = 1,
                                             .fade = 0,
                                             .stretch = 1.6f},
                                    .tint = {1, 1, 1, 0.8f},
                                    .nearFrom = 0.25f,
                                    .nearTo = 0.6f,
                                    .speedStretch = 0.014f};
        return r;
    }
    static const life::Recipe& Splashes() {
        static const life::Recipe r{.look = {.name = "sotf-complete drip splashes",
                                             .maxParticles = 60,
                                             .rate = 0,
                                             .fade = 0.1f,
                                             .fadeOut = 0.6f},
                                    .shape = life::Shape::kCrown,
                                    .tint = {1, 1, 1, 0.55f},
                                    .nearFrom = 0.3f,
                                    .nearTo = 0.8f,
                                    .growFrom = 0.4f,
                                    .growTo = 1.2f};
        return r;
    }

    // Drips per second at a usual edge.
    static float Flow(const Frame& frame) {
        if (frame.inCave || !frame.inOutsideWorld || frame.underwater || frame.inInventory) return 0;
        if (!frame.snowing) {
            if (frame.rain == Rain::kLight) return 0.9f;
            if (frame.rain == Rain::kMedium) return 1.8f;
            if (frame.rain == Rain::kHeavy) return 3.2f;
        }
        // Afterwards the roofs dry with everything else; in winter they freeze.
        if (frame.season == Season::kWinter || frame.snowing) return 0;
        return frame.wetness > 0.15f ? 0.5f * frame.wetness : 0;
    }
    static size_t Most(const Frame& frame) {
        return frame.tier == Tier::kLow ? 5 : frame.tier == Tier::kMedium ? 18 : 36;
    }

    void Drip(Edge& edge, float flow, const Frame& frame) {
        const bool first = edge.next == 0;
        edge.next = frame.now + dice_.In(0.5f, 1.5f) / (flow * edge.pace);
        if (first) return;  // or all would start with the search
        const float time = std::sqrt(2 * edge.fall / kGravity);
        const Vec3 at = edge.point + Vec3{dice_.Around(0.03f), 0, dice_.Around(0.03f)};
        const float shade = dice_.In(0.85f, 1.0f);
        drops_.Put({.position = at,
                    .velocity = {0, 0, 0},
                    .size = dice_.In(0.010f, 0.016f),
                    .lifetime = time,
                    .color = {0.84f * shade, 0.9f * shade, 0.95f * shade, 1}});
        if (!edge.water && falling_.size() < 128)
            falling_.push_back({at - Vec3{0, edge.fall, 0}, frame.now + time});
    }

    // The drops that arrive now.
    void Land(const Frame& frame) {
        for (size_t i = 0; i < falling_.size();) {
            if (frame.now < falling_[i].when) {
                ++i;
                continue;
            }
            const float size = dice_.In(0.035f, 0.065f);
            splashes_.Put({.position = falling_[i].at + Vec3{0, size * 0.36f, 0},
                           .velocity = {0, 0, 0},
                           .size = size,
                           .lifetime = dice_.In(0.12f, 0.2f),
                           .color = {0.84f, 0.9f, 0.95f, dice_.In(0.7f, 1.0f)}});
            falling_[i] = falling_.back();
            falling_.pop_back();
        }
    }

    bool Covered(Vec3 from, float* roof) const {
        RaycastHit hit{};
        if (!unity::Raycast(from, {0, 1, 0}, kCeiling, mask_, &hit)) return false;
        *roof = hit.point.y;
        return true;
    }

    // One step of looking for an edge: one ray, at the end two or three.
    void Search(const Frame& frame) {
        SearchState& s = search_;
        float roof = 0;
        switch (s.stage) {
            case Stage::kStart: {
                s = {};
                if (!edges_.empty() && dice_.Next() < 0.6f) {  // along an edge that is known
                    const Edge& known = edges_[static_cast<size_t>(dice_.Next() * static_cast<float>(edges_.size()))];
                    const Vec3 along{-known.outwards.z, 0, known.outwards.x};
                    s.inside = known.point - known.outwards * 0.3f + along * dice_.Around(3.5f);
                    s.outwards = known.outwards;
                } else {
                    s.inside = frame.playerPos + dice_.Sideways() * dice_.In(0, kAround);
                    s.outwards = dice_.Sideways();
                }
                s.inside.y = frame.playerPos.y + 1;
                if (!Covered(s.inside, &s.roof)) return;
                s.stage = Stage::kOutwards;
                return;
            }
            case Stage::kOutwards: {
                const Vec3 next = s.inside + s.outwards * kStep;
                if (!Covered(next, &roof)) {
                    s.outside = next;
                    s.stage = Stage::kHalve;
                    s.count = 0;
                } else {
                    s.inside = next;
                    s.roof = roof;
                    if (++s.count >= kSteps) s.stage = Stage::kStart;
                }
                return;
            }
            case Stage::kHalve: {
                const Vec3 middle = Lerp(s.inside, s.outside, 0.5f);
                if (Covered(middle, &roof)) {
                    s.inside = middle;
                    s.roof = roof;
                } else {
                    s.outside = middle;
                }
                if (++s.count >= kHalvings) s.stage = Stage::kCheck;
                return;
            }
            case Stage::kCheck:
                s.stage = RunsOff(s) ? Stage::kBeyond : Stage::kStart;
                return;
            case Stage::kBeyond:
                s.stage = Stage::kStart;
                Add(s, frame);
                return;
        }
    }

    static Vec3 PointOf(const SearchState& s) { return {s.inside.x, s.roof - 0.01f, s.inside.z}; }

    // Is the edge new, and does the water on the roof run over it?
    bool RunsOff(SearchState& s) const {
        const Vec3 point = PointOf(s);
        for (const Edge& known : edges_)
            if (SqrDistance(known.point, point) < kApart * kApart) return false;
        RaycastHit hit{};
        if (!unity::Raycast(point - s.outwards * 0.05f + Vec3{0, 2.5f, 0}, {0, -1, 0}, 2.6f, mask_, &hit)) return false;
        const Vec3 downhill{hit.normal.x, 0, hit.normal.z};
        const float slope = Length(downhill);
        s.runs = slope > 0.12f ? downhill * (1 / slope) : s.outwards;
        // Looked at from above, because a low roof goes on below the height that
        // was looked along.
        const Vec3 next = point + s.runs * 0.07f + Vec3{0, 0.4f, 0};
        return !unity::Raycast(next, {0, -1, 0}, 0.4f + kLeastFall, mask_, &hit);
    }

    void Add(const SearchState& s, const Frame& frame) {
        // Through a hole it would drip into the room.
        float roof = 0;
        for (float on : kGaps)
            if (Covered(s.inside + s.runs * on, &roof)) return;
        Edge edge;
        edge.point = PointOf(s);
        edge.outwards = s.outwards;
        // And what it falls on.
        RaycastHit hit{};
        if (!unity::Raycast(edge.point - Vec3{0, 0.03f, 0}, {0, -1, 0}, 20, mask_, &hit)) return;
        edge.fall = edge.point.y - hit.point.y;
        if (edge.fall < kLeastFall) return;
        edge.water = life::InWater(hit.point);
        edge.pace = dice_.In(0.45f, 1.7f);
        edge.until = frame.now + kKeep * dice_.In(0.7f, 1.3f);
        edges_.push_back(edge);
        if (!told_) LOGI("roof_drips: first edge found, %.1f m above the ground", edge.fall);
        told_ = true;
    }

    life::Emitter drops_, splashes_;
    life::Dice dice_;
    std::vector<Edge> edges_;
    std::vector<Falling> falling_;
    SearchState search_;
    double searchAt_ = -1e9;
    int32_t mask_ = 0;
    bool told_ = false;
};

SC_FEATURE(RoofDrips);

}  // namespace
}  // namespace sc
