// Fewer refusals when something is put down.
//
// What the game refuses and why is in build_checks.h. Three of its answers are
// stricter than a person would be:
//  - a stone the size of a fist, a bush, a dropped stick or a log lying about
//    count as much as a rock. They no longer do;
//  - the box around the thing is as large as the thing, so a touch is a clash.
//    It is taken 8 % smaller;
//  - a hand's breadth to the side it would fit. The preview moves there, at
//    most 25 cm, on the same floor and with the same ground under its feet.
//
// What stays as it is: slopes, the ground under the corners, supports, zones
// where nothing may be built, trees, rocks, water, other buildings (but for
// the 8 %), and everything the host decides. The player and animals were never
// in the way: the game does not ask about their layers. Materials are not
// fetched from a store nearby, because the game has no request for that which
// a host without the mod would carry out.
#include "build_checks.h"
#include "feature.h"

namespace sc {
namespace {

SC_BINDINGS("build_help");

class BuildHelp final : public Feature {
public:
    BuildHelp()
        : Feature({.id = "build_help",
                   .section = "building",
                   .kind = Kind::kSelf,
                   .title = {"Easier placing", "Строить без капризов"},
                   .help = {"Grass, small stones and dropped things no longer block a building, and what barely does "
                            "not fit moves a little to the side",
                            "Трава, мелкие камни и брошенные вещи больше не мешают стройке, а то, что чуть-чуть не "
                            "помещается, само сдвигается в сторону"},
                   .bindings = &sc_bindings,
                   .needs = {build::ChecksReady}}) {}
    Option<bool> loose{this,
                       "ignore_small_things",
                       true,
                       {"Small and loose things do not block", "Мелочь и брошенные вещи не мешают"}};
    Option<bool> shift{this, "shift", true, {"Move aside to fit", "Сдвигать, чтобы поместилось"}};

    bool Resolve(std::string* error) override { return build::PlaceChecks(error); }

    void Tick(const Frame& frame) override {
        build::NewTick(frame.number);
        const build::Help help{.looseThings = loose, .shift = shift};
        build::SetHelp(&help);
        if (!said_) LOGI("build_help: boxes %.0f %% smaller, up to 25 cm aside", help.slimmer * 100);
        said_ = true;
    }

    void Reset() override {
        build::SetHelp(nullptr);
        build::ForgetChecks();
    }

private:
    bool said_ = false;
};
SC_FEATURE(BuildHelp);

}  // namespace
}  // namespace sc
