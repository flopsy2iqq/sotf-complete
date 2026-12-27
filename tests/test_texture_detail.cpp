#include "light_world.h"

using namespace sc_test;

namespace {

// The engine's getter is an internal call, which in the fake game always says
// 0: the game's default, "off".
struct TextureWorld : LightWorld {
    int32_t filtering = 0, lowest = -1, highest = -1;
    explicit TextureWorld(std::vector<std::string> omit = {}) : LightWorld("texture_detail", std::move(omit)) {
        game.On("UnityEngine.QualitySettings::set_anisotropicFiltering",
                [this](Call& c) { filtering = c.Arg<int32_t>(0); });
        game.On("UnityEngine.Texture::SetGlobalAnisotropicFilteringLimits", [this](Call& c) {
            lowest = c.Arg<int32_t>(0);
            highest = c.Arg<int32_t>(1);
        });
    }
    int Limits() { return game.Calls("UnityEngine.Texture::SetGlobalAnisotropicFilteringLimits"); }
};

}  // namespace

TEST(TextureDetail_FourEightAndSixteenWithThePresetsAndTheGamesSettingOnLow) {
    TextureWorld w;
    w.game.Ticks(3, 1);
    CHECK_EQ(w.filtering, 2);
    CHECK_EQ(w.lowest, 4);
    CHECK_EQ(w.highest, 16);
    CHECK_EQ(w.Limits(), 1);  // the engine walks through all textures: only when it changes
    const auto lowest = [&](sc::Tier preset) {
        sc::settings::UsePreset(preset);
        sc::runner::SettingsChanged();
        w.game.Ticks(3, 1);
        return w.lowest;
    };
    CHECK_EQ(lowest(sc::Tier::kHigh), 8);
    CHECK_EQ(lowest(sc::Tier::kUltra), 16);
    CHECK_EQ(lowest(sc::Tier::kLow), -1);
    CHECK(!w.Runs());
}

TEST(TextureDetail_TheOptionDecides) {
    TextureWorld w;
    w.Option("level", "16");
    w.game.Ticks(3, 1);
    CHECK_EQ(w.lowest, 16);
    sc::settings::UsePreset(sc::Tier::kHigh);
    w.game.Ticks(3, 1);
    CHECK_EQ(w.lowest, 16);
}

TEST(TextureDetail_GivesTheLimitsBack) {
    TextureWorld w;
    w.game.Ticks(3, 1);
    w.Switch(false);
    w.game.Ticks(1);
    CHECK_EQ(w.lowest, -1);
    CHECK_EQ(w.highest, -1);
}

TEST(TextureDetail_LeavesNothingBehind) {
    TextureWorld w;
    w.LeavesNothing();
}

TEST(TextureDetail_StaysOffWithoutTheLimits) {
    TextureWorld w({"UnityEngine.Texture::SetGlobalAnisotropicFilteringLimits"});
    w.game.Ticks(5, 0.1f);
    CHECK(w.State() == sc::runner::State::kUnavailable);
}
