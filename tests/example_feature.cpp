// A whole feature, as one would lie in src/features. This one is not shipped:
// it is compiled into the tests (test_example.cpp), and check_bindings.py
// checks its names too, so it cannot go out of date.
//
// It dims the game's lamps by day. That needs everything a usual feature needs:
// finding objects without a hitch, borrowing a value the game also writes,
// an option, and leaving nothing behind.
#include "feature.h"
#include "hdrp.h"

#include <vector>

namespace sc {
namespace {

// 1. The names of the game this file uses. Copy them out of
//    `python tools/dump_query.py <Class>`; a wrong C++ type does not compile,
//    a wrong name or type fails check_bindings.py.
SC_BINDINGS("example_lamps");
SC_CLASS(Light, "UnityEngine", "Light");
SC_CLASS(Flicker, "Sons.Lighting", "LightFlickerBase");  // fires: not lamps

// 2. The feature: a description, options, Tick and Reset.
class ExampleLamps final : public Feature {
public:
    ExampleLamps()
        : Feature({.id = "example_lamps",
                   .section = "light",
                   .kind = Kind::kLocal,
                   .mode = Mode::kOff,
                   .title = {"Dim lamps by day", "Приглушать лампы днём"},
                   .help = {"Lamps are weaker while the sun is up", "Днём лампы светят слабее"},
                   .interval = 0.1f,
                   .bindings = &sc_bindings,
                   .needs = {hdrp::Ready}}) {}

    // In the ini: [light] example_lamps.by_day=0.5
    Option<float> byDay{this, "by_day", 0.5f, 0, 1, {"Strength of a lamp by day", "Сила лампы днём"}};

    void Tick(const Frame& frame) override {
        // Looking for lamps: one search every 20 s, 16 lamps of its result per tick.
        scan_.Step(frame.now, 16, [&](Obj* light) { Take(light); });
        // A change over two seconds and not at once.
        gain_ = MoveTowards(gain_, frame.night ? 1.0f : static_cast<float>(byDay), frame.dt / 2);
        for (size_t i = 0; i < lamps_.size();) {
            Obj* light = lamps_[i].object.Get();
            if (!unity::Alive(light)) {  // destroyed since: forget it
                lamps_[i] = std::move(lamps_.back());
                lamps_.pop_back();
                continue;
            }
            lamps_[i].intensity.Update(
                hdrp::Intensity(light), [&](float base) { return base * gain_; },
                [&](float value) { hdrp::SetIntensity(light, value); });
            ++i;
        }
    }

    // 3. Everything back, from any state.
    void Reset() override {
        for (Lamp& lamp : lamps_) {
            Obj* light = lamp.object.Get();
            if (!unity::Alive(light)) continue;
            lamp.intensity.Restore(hdrp::Intensity(light), [&](float value) { hdrp::SetIntensity(light, value); });
        }
        lamps_.clear();
        scan_.Restart();
        gain_ = 1;
    }

private:
    struct Lamp {
        ManagedRef object;  // keeps the C# object, not the lamp: check Alive
        int32_t id;
        Borrowed<float> intensity;
    };

    void Take(Obj* light) {
        const int32_t id = unity::InstanceId(light);
        for (const Lamp& known : lamps_)
            if (known.id == id) return;
        if (unity::GetComponentInParent(light, Flicker)) return;
        Lamp lamp{{}, id, {}};
        lamp.object.Set(light);
        lamps_.push_back(std::move(lamp));
    }

    unity::Scan scan_{Light, 20};
    std::vector<Lamp> lamps_;
    float gain_ = 1;
};

// 4. One object of it. That is the registration; no other file changes.
SC_FEATURE(ExampleLamps);

}  // namespace
}  // namespace sc
