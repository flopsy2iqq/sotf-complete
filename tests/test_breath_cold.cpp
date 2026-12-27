#include "life_world.h"

using namespace sc_test;

namespace {

struct Winter : LifeWorld {
    Obj* stats = nullptr;
    Obj* vitals = nullptr;
    float stamina = 1;
    explicit Winter(const std::vector<std::string>& omit = {}) : LifeWorld("breath_cold", omit) {
        const std::string player = "TheForest.Utils.LocalPlayer";
        stats = game.New("PlayerStats");
        vitals = game.New("Vitals");
        game.SetStatic(player, "IsInWorld", true);
        game.SetStatic(player, "Stats", stats);
        game.SetStatic(player, "Vitals", vitals);
        game.On("Vitals::GetStaminaFactor", [this](Call& c) { c.Return(stamina); });
        if (omit.empty()) Air(-5);
    }
    void Air(float degrees) { game.Field<float>(stats, "_airTemperatureFromHeatSource") = degrees; }
    size_t Puffs(float seconds) {
        emitted.clear();
        game.Ticks(static_cast<int>(seconds * 60), 1.0f / 60);
        return emitted.size();
    }
};

}  // namespace

TEST(BreathCold_InFrontOfTheMouthInBreaths) {
    Winter w;
    CHECK(w.Puffs(20) > 25);
    CHECK(w.emitted.size() < 80);
    for (const Emitted& e : w.emitted) {
        CHECK(sc::Distance(e.position, w.game.frame.cameraPos) < 0.2f);
        CHECK(e.position.y < w.game.frame.cameraPos.y);
        CHECK(e.velocity.z > 0.4f);  // where the camera looks
        CHECK(e.alpha > 55 && e.alpha < 110);  // 33 could not be seen in the game
    }
}

TEST(BreathCold_ThinnerWhenItIsLessColdAndNoneWhenWarm) {
    Winter w;
    w.Puffs(10);
    const int cold = w.emitted.empty() ? 0 : w.emitted[0].alpha;
    w.Air(5);
    CHECK(w.Puffs(10) > 0);
    CHECK(w.emitted.empty() || w.emitted[0].alpha < cold);
    w.Air(12);
    CHECK_EQ(w.Puffs(10), size_t{0});
}

TEST(BreathCold_NotInAWarmRoomUnderWaterOrInACutscene) {
    Winter w;
    w.game.frame.room = sc::Room::kSealed;
    CHECK_EQ(w.Puffs(10), size_t{0});
    w.game.frame.room = sc::Room::kNone;
    w.game.frame.underwater = true;
    CHECK_EQ(w.Puffs(10), size_t{0});
    w.game.frame.underwater = false;
    w.game.SetStatic("TheForest.Utils.LocalPlayer", "IsInWorld", false);
    CHECK_EQ(w.Puffs(10), size_t{0});
}

// The free camera has no mouth: its pictures had a cloud in the middle.
TEST(BreathCold_NotInFrontOfTheFreeCamera) {
    Winter w;
    CHECK(w.Puffs(10) > 0);
    w.game.frame.cameraPos = w.game.frame.playerPos + sc::Vec3{4, 1.6f, 0};
    CHECK_EQ(w.Puffs(10), size_t{0});
}

TEST(BreathCold_FasterWhenTired) {
    Winter w;
    const size_t rested = w.Puffs(30);
    w.stamina = 0;
    CHECK(w.Puffs(30) > rested + rested / 4);
}

TEST(BreathCold_WithoutAPlayersStats) {
    Winter w;
    w.game.Kill(w.stats);
    CHECK_EQ(w.Puffs(5), size_t{0});
    CHECK(w.Status().state == sc::runner::State::kRunning);
}

TEST(BreathCold_LeavesNothingBehind) {
    Winter w;
    w.CheckLeavesNothing([&] { w.game.Ticks(120, 1.0f / 60); });
}

TEST(BreathCold_StaysOffWithoutTheTemperature) {
    Winter w({"PlayerStats::_airTemperatureFromHeatSource"});
    w.game.Ticks(3);
    CHECK(w.Status().state == sc::runner::State::kUnavailable);
}
