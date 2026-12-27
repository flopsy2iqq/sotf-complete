#pragma once
// What the tests of the speed features share.
#include <cstring>

#include "fake_game.h"
#include "runner.h"
#include "settings.h"

namespace sc_test {

inline void SetOption(sc::Feature& feature, const char* key, const char* value) {
    for (sc::OptionBase* option : feature.Options())
        if (std::strcmp(option->Key(), key) == 0) {
            option->Set(value);
            return;
        }
    throw std::runtime_error(std::string("no option ") + key);
}

// As the settings page does it: off, or back to its default.
inline void Switch(FakeGame& game, sc::Feature& feature, bool on) {
    sc::settings::SetMode(feature, on ? sc::Mode::kAuto : sc::Mode::kOff);
    sc::runner::SettingsChanged();
    if (!on) game.Ticks(1);
}

inline sc::runner::State StateOf(const sc::Feature& feature) { return sc::runner::StatusOf(feature).state; }

}  // namespace sc_test
