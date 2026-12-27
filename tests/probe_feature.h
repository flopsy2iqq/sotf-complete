#pragma once
// Features that exist only in the test program, for the tests of the runner,
// the settings and the host. They are off by default, so that they do not
// disturb the tests of real features.
#include <functional>

#include "feature.h"

namespace sc_test {

class Probe : public sc::Feature {
public:
    explicit Probe(sc::FeatureInfo info) : Feature(std::move(info)) {}
    sc::Option<float> amount{this, "amount", 0.5f, 0, 1, {"How much of it there is", "Сколько этого"}};
    sc::Option<bool> loud{this, "loud", false, {"Loud", "Громко"}};
    sc::Option<int> count{this, "count", 4, 1, 16, {"How many", "Сколько штук"}};
    sc::Choice style{this, "style", 1, {"soft", "normal", "strong"}, {"Style", "Стиль"}};
    sc::TextOption file{this, "file", "", {"A file", "Файл"}};

    bool Resolve(std::string* error) override {
        ++resolves;
        *error = refuse;
        return refuse.empty();
    }
    void Tick(const sc::Frame& frame) override {
        ++ticks;
        if (onTick) onTick(frame);
    }
    void Reset() override {
        ++resets;
        if (onReset) onReset();
    }

    void Clear() {
        ticks = resets = resolves = 0;
        refuse.clear();
        onTick = nullptr;
        onReset = nullptr;
    }
    int ticks = 0, resets = 0, resolves = 0;
    std::string refuse;
    std::function<void(const sc::Frame&)> onTick;
    std::function<void()> onReset;
};

// Half of it goes by the quality preset.
class PresetProbe : public sc::Feature {
public:
    explicit PresetProbe(sc::FeatureInfo info) : Feature(std::move(info)) {}
    sc::Option<float> reach{this, "reach", {1, 1, 2, 3}, 0, 4, {"How far", "Как далеко"}, 0.5f};
    sc::Choice style{this, "style", {0, 1, 1, 2}, {"soft", "normal", "strong"}, {"Style", "Стиль"}};
    sc::Option<int> count{this, "count", 4, 1, 16, {"How many", "Сколько штук"}};
    void Tick(const sc::Frame&) override { ++ticks; }
    void Reset() override {}
    int ticks = 0;
};

extern Probe g_probe;      // "test_probe": every frame, local, yields to RealFog
extern Probe g_hostProbe;  // "test_host": kHost
extern Probe g_menuProbe;  // "test_menu": inMenu, always, hidden, every second
extern Probe g_keyProbe;   // "test_keys": hidden, everyFrame
extern PresetProbe g_presetProbe;  // "test_preset": in high and ultra

}  // namespace sc_test
