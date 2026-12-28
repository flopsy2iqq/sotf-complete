// Footprints that stay.
//
// The game presses footprints into soft ground and takes them away again soon
// after. Here they last several times as long, so one can see where one came
// from, and where somebody else went. Only how long a print lives is changed;
// the game still decides where there is one.
#include <algorithm>
#include <vector>

#include "borrow.h"
#include "feature.h"

namespace sc {
namespace {

SC_BINDINGS("long_tracks");
SC_CLASS(Spawner, "Sons.Gameplay", "FootprintDecalSpawner");
SC_FIELD(Lifespan, Spawner, "System.Single _prefabLifespan", float);

constexpr float kLongest = 180;  // s: every print is a decal that is drawn

class LongTracks final : public Feature {
public:
    LongTracks()
        : Feature({.id = "long_tracks",
                   .section = "particles",
                   .title = {"Footprints stay longer", "Следы держатся дольше"},
                   .help = {"Footprints in snow and soft ground last several times as long",
                            "Следы на снегу и мягкой земле держатся в несколько раз дольше"},
                   .interval = 1,
                   .bindings = &sc_bindings}) {}

    Option<float> times{this, "times", 6, 2, 12, {"How many times as long", "Во сколько раз дольше"}, 1};

    void Tick(const Frame&) override {
        std::erase_if(held_, [](const Held& h) { return !unity::Alive(h.spawner.Get()); });  // of another world
        if (held_.empty())
            for (Obj* spawner : search_.List())
                if (unity::Alive(spawner)) held_.emplace_back().spawner.Set(spawner);
        for (Held& h : held_) {
            Obj* spawner = h.spawner.Get();
            h.life.Update(
                Lifespan.Get(spawner), [&](float stock) { return stock > 0 ? std::max(stock, std::min(stock * times, kLongest)) : stock; },
                [&](float wanted) { Lifespan.Set(spawner, wanted); });
        }
        if (!said_ && !held_.empty()) {
            said_ = true;
            LOGI("long_tracks: %zu makers of footprints, the first kept them for %.0f s", held_.size(), held_.front().life.Base());
        }
    }

    void Reset() override {
        for (Held& h : held_)
            if (Obj* spawner = unity::OrNull(h.spawner.Get()))
                h.life.Restore(Lifespan.Get(spawner), [&](float stock) { Lifespan.Set(spawner, stock); });
        held_.clear();
        said_ = false;
    }

private:
    struct Held {
        ManagedRef spawner;
        Borrowed<float> life;
    };
    unity::ScriptSearch search_{Spawner, true};
    std::vector<Held> held_;
    bool said_ = false;
};
SC_FEATURE(LongTracks);

}  // namespace
}  // namespace sc
