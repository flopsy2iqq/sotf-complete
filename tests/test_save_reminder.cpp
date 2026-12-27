// save_reminder: a word after a long time without a save, in a quiet moment.
#include "handy_hands.h"

using namespace sc_test;

namespace {

SC_BINDINGS("test: save_reminder");
SC_CLASS(Saves, "Sons.Save", "SaveGameManager");
SC_METHOD(WriteSave, Saves,
          "static System.Void WriteJsonZip(System.String, Sons.Save.SaveGameManager, System.String, System.Boolean)",
          void(Obj*, Obj*, Obj*, bool));

struct Evening : HandyPlayer {
    bool fight = false;
    int saves = 0;
    explicit Evening(std::vector<std::string> omit = {}) : HandyPlayer(std::move(omit)) {
        sc_bindings.Resolve(nullptr);
        game.On("Sons.Ai.Vail.VailActorManager::IsPlayerInCombat", [this](Call& c) { c.Return(fight); });
        game.On("Sons.Save.SaveGameManager::WriteJsonZip", [this](Call&) { ++saves; });
        feature = &game.Only("save_reminder");
        game.Ticks(5, 0.5f);
    }
    void Minutes(float n) { game.Ticks(static_cast<int>(n * 120), 0.5f); }
};

}  // namespace

TEST(SaveReminder_AfterALongTimeAndNotAgainAtOnce) {
    Evening e;
    e.Minutes(29);
    CHECK(e.told.empty());
    e.Minutes(2);
    REQUIRE(e.told.size() == 1u);
    CHECK_EQ(e.told[0], "You have not saved for 30 minutes");
    e.Minutes(28);
    CHECK_EQ(e.told.size(), 1u);
    e.Minutes(2);
    REQUIRE(e.told.size() == 2u);
    CHECK_EQ(e.told[1], "You have not saved for 60 minutes");
}

TEST(SaveReminder_ASaveStartsItAnew) {
    Evening e;
    e.Minutes(20);
    WriteSave(nullptr, nullptr, nullptr, false);
    CHECK_EQ(e.saves, 1);  // the game's own function still runs
    e.Minutes(29);
    CHECK(e.told.empty());
    e.Minutes(2);
    CHECK_EQ(e.told.size(), 1u);
}

TEST(SaveReminder_WaitsForAQuietMoment) {
    Evening e;
    e.fight = true;
    e.Minutes(40);
    CHECK(e.told.empty());
    e.fight = false;
    e.game.Ticks(10, 0.5f);
    CHECK(e.told.empty());
    e.game.Ticks(10, 0.5f);
    CHECK_EQ(e.told.size(), 1u);
}

TEST(SaveReminder_ThePauseMenuIsNoPlay) {
    Evening e;
    e.game.frame.paused = true;
    e.Minutes(100);
    e.game.frame.paused = false;
    e.Minutes(5);
    CHECK(e.told.empty());
}

TEST(SaveReminder_OffIsQuiet) {
    Evening e;
    e.Minutes(29);
    e.Switch(false);
    e.Minutes(10);
    WriteSave(nullptr, nullptr, nullptr, false);
    CHECK_EQ(e.saves, 1);
    e.Switch(true);
    e.Minutes(20);
    CHECK(e.told.empty());
}

TEST(SaveReminder_AGameWithoutTheName) {
    Evening e({"Sons.Save.SaveGameManager::WriteJsonZip"});
    CHECK(e.State() == sc::runner::State::kUnavailable);
}
