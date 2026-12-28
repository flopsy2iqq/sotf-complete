// How much work a damaged piece still is, in a few words under the crosshair
// while the tool that mends is in the hand.
//
// A blow of the tool gives a piece a fifth of its health back
// (StructureDestructionManager.TryRepair). When something that carries the piece
// is damaged too, the game mends that first and says nothing about it: one
// strikes a wall and the wall stays crooked. So the blows for what holds it are
// counted with it, and the words say why.
//
// Away from any damaged piece, the words say how many there are nearby and how
// bad the worst one is, for some seconds after the tool was taken and after each
// piece that is done. A guest's game does not know the health of anything, only
// what is visibly bent; it is counted for them.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#include "build_aim.h"
#include "build_damage.h"
#include "build_text.h"
#include "feature.h"
#include "settings.h"

namespace sc {
namespace {

SC_BINDINGS("repair_info");
SC_CLASS(Structure, "Construction", "Structure");
SC_VIRTUAL(HeldBy, Structure, "Construction.Directions[] get_SupportedByWithRepairPriority()", Obj*(Obj*));
SC_VIRTUAL(StructureAt, Structure,
           "System.Boolean TryGetStructureAtDir(Construction.Directions, Construction.IStructure&)",
           bool(Obj*, int32_t, Obj**));

constexpr float kBlow = 0.2f;      // of its full health: what TryRepair adds
constexpr float kFade = 0.18f;     // s
constexpr double kAsk = 0.25;      // s between two looks
constexpr float kNews = 5;         // s the number of damaged pieces stays
constexpr size_t kMostSupports = 24;

int Blows(build::Health h) {
    return h.Damaged() ? static_cast<int>(std::ceil((h.whole - h.left) / (kBlow * h.whole) - 0.001f)) : 0;
}

class RepairInfo final : public Feature {
public:
    RepairInfo()
        : Feature({.id = "repair_info",
                   .section = "building",
                   .kind = Kind::kLocal,
                   .mode = Mode::kOn,
                   .title = {"How much is left to mend", "Сколько ещё чинить"},
                   .help = {"With the repair tool in hand, look at a damaged piece to see how strong it still is and how "
                            "many blows it needs. When the tool comes out you are told how many pieces nearby are "
                            "damaged. As a guest you only get their number",
                            "С ремонтным инструментом в руках посмотрите на повреждённую деталь и увидите, насколько она "
                            "цела и сколько ударов нужно. Когда инструмент достаёшь, сказано, сколько повреждено рядом. "
                            "В гостях видно только их число"},
                   .bindings = &sc_bindings,
                   .needs = {build::AimReady, build::DamageReady, build::TextReady}}) {}

    Option<int> range{this, "range_m", 25, 5, 60, {"What counts as nearby, metres", "Что считать рядом, метров"}, 5};

    void Tick(const Frame& frame) override {
        const bool may = !frame.inInventory && !frame.paused && !frame.unseen && tool_.Held();
        if (!may) {
            has_ = false;
            all_ = -1;
        } else if (frame.now >= ask_) {
            ask_ = frame.now + kAsk;
            const std::string now = Words(frame);
            has_ = !now.empty();
            if (has_) text_ = now;
        }
        alpha_ = Clamp01(alpha_ + (may && has_ ? frame.dt : -frame.dt) / kFade);
        label_.Show(text_, alpha_ * 0.92f, frame.now);
    }

    void Reset() override {
        label_.Destroy();
        tool_.Forget();
        text_.clear();
        alpha_ = 0;
        ask_ = until_ = 0;
        all_ = -1;
        has_ = said_ = false;
        build::ForgetAim();
    }

private:
    std::string Words(const Frame& frame) {
        char out[200];
        if (frame.IsHost()) {
            build::NewFrame(frame);
            Obj* piece = build::Look().structure;
            const build::Health health = piece ? build::HealthOf(piece) : build::Health{};
            if (health.Damaged()) {
                std::vector<Obj*> seen{piece};
                const int below = BlowsBelow(piece, &seen), blows = Blows(health) + below;
                static constexpr Text kPlain{"Strength %d%%, %d more blows", "Прочность %d%%, ещё ударов: %d"};
                static constexpr Text kOne{"Strength %d%%, one more blow", "Прочность %d%%, ещё один удар"};
                static constexpr Text kFirst{"Strength %d%%, %d more blows: what holds it is mended first",
                                             "Прочность %d%%, ещё ударов: %d, сначала чинится опора"};
                const int share = std::min(99, static_cast<int>(health.Share() * 100));
                std::snprintf(out, sizeof(out), settings::Say(below ? kFirst : blows == 1 ? kOne : kPlain), share, blows);
                if (!said_) {
                    said_ = true;
                    LOGI("repair_info: the first damaged piece has %.0f of %.0f, %d blows, %d of them below it",
                         health.left, health.whole, blows, below);
                }
                return out;
            }
        }
        return Around(frame);
    }

    // As the game goes from a piece to what carries it: only through damaged ones.
    static int BlowsBelow(Obj* piece, std::vector<Obj*>* seen) {
        int blows = 0;
        const auto directions = unity::ArrayItems<int32_t>(HeldBy(piece));
        for (const int32_t direction : std::vector<int32_t>(directions.begin(), directions.end())) {
            Obj* support = nullptr;
            if (seen->size() >= kMostSupports || !StructureAt(piece, direction, &support)) continue;
            if (!unity::Alive(support) || !Structure.Is(support)) continue;
            if (std::find(seen->begin(), seen->end(), support) != seen->end()) continue;
            const build::Health health = build::HealthOf(support);
            if (!health.Damaged()) continue;
            seen->push_back(support);
            blows += Blows(health) + BlowsBelow(support, seen);
        }
        return blows;
    }

    std::string Around(const Frame& frame) {
        int count = 0, all = 0;  // within reach, and in the whole world
        float worst = 1;
        const auto inReach = [&](Obj* structure) {
            return unity::Alive(structure) &&
                   Distance(unity::Position(unity::TransformOf(structure)), frame.playerPos) <= static_cast<float>(range);
        };
        if (frame.IsHost()) {
            build::EachDamaged([&](Obj* structure, build::Health health) {
                ++all;
                if (!inReach(structure)) return;
                ++count;
                worst = std::min(worst, health.Share());
            });
        } else {
            build::EachBent([&](Obj* structure) {
                ++all;
                count += inReach(structure);
            });
        }
        // One less than before: a piece is done. How many are near changes with
        // every step and is no news.
        if (all_ < 0 || all < all_) until_ = frame.now + kNews;
        all_ = all;
        if (frame.now >= until_) return {};
        if (count == 0) return settings::Say(Text{"Nothing nearby is damaged", "Рядом всё цело"});
        char out[160];
        if (frame.IsHost()) {
            static constexpr Text kMany{"Damaged nearby: %d, the worst at %d%%", "Повреждено рядом: %d, хуже всего: %d%%"};
            std::snprintf(out, sizeof(out), settings::Say(kMany), count, static_cast<int>(worst * 100));
        } else {
            static constexpr Text kBent{"Bent nearby: %d", "Погнуто рядом: %d"};
            std::snprintf(out, sizeof(out), settings::Say(kBent), count);
        }
        return out;
    }

    build::CrosshairText label_;
    build::RepairTool tool_;
    std::string text_;
    float alpha_ = 0;
    double ask_ = 0, until_ = 0;
    int all_ = -1;
    bool has_ = false, said_ = false;
};
SC_FEATURE(RepairInfo);

}  // namespace
}  // namespace sc
