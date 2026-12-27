#include <fstream>

#include "compat.h"
#include "fake_game.h"
#include "feature.h"
#include "il2cpp_api.h"
#include "runner.h"
#include "temp_dir.h"
#include "test_framework.h"

namespace sc {
std::wstring& HintsFolderForTest();
}

using namespace sc;
using namespace sc_test;

namespace {

struct Quiet {
    TempDir folder{L"hints"};
    FakeGame game;
    Feature* feature = nullptr;
    Obj *hud = nullptr, *messages = nullptr, *vitals = nullptr;
    std::vector<std::string> shown;
    bool cutscene = false, fight = false, damage = false;
    float vitality = 1, energy = 1;

    Quiet() {
        HintsFolderForTest() = folder.Str();
        settings::SetGameLanguage("en");
        game.On("HudGui::DisplayGeneralMessage",
                [this](Call& c) { shown.push_back(Il2CppApi::Get().StringText(c.Arg<Obj*>(0))); });
        game.On("Sons.Cutscenes.CutsceneManager::IsCutscenePlaying", [this](Call& c) { c.Return(cutscene); });
        game.On("Sons.Ai.Vail.VailActorManager::IsPlayerInCombat", [this](Call& c) { c.Return(fight); });
        game.On("Vitals::GetVitalityFactor", [this](Call& c) { c.Return(vitality); });
        game.On("Vitals::GetStaminaToMaxVitalityFactor", [this](Call& c) { c.Return(energy); });
        game.On("Construction.StructureDestructionManager::TryGetStructureToRepair", [this](Call& c) {
            if (damage) *c.Arg<Obj**>(2) = game.New("Construction.Structure");
            c.Return(damage);
        });
        game.EnterWorld();
        hud = game.New("HudGui");
        messages = game.NewGameObject("MessageList");
        game.Field<Obj*>(hud, "_taskMessagesContainer") = game.Component(messages, "UnityEngine.Transform");
        game.StaticField<Obj*>("HudGui", "_instance") = hud;
        vitals = game.New("Vitals");
        game.StaticField<Obj*>("TheForest.Utils.LocalPlayer", "<Vitals>k__BackingField") = vitals;
        feature = &game.Only("hints");
    }
    ~Quiet() { HintsFolderForTest().clear(); }
    void Minutes(int n) { game.Ticks(n * 60, 1); }
};

}  // namespace

TEST(Hints_ComeRarelyAndOnlyOnce) {
    Quiet q;
    q.Minutes(1);
    CHECK(q.shown.empty());
    q.Minutes(2);
    CHECK_EQ(q.shown.size(), 1u);  // the settings
    q.vitality = 0.4f, q.energy = 0.39f;
    q.damage = true;
    q.Minutes(5);
    CHECK_EQ(q.shown.size(), 1u);  // not so soon
    q.Minutes(60);
    CHECK_EQ(q.shown.size(), 3u);
    ++q.game.Field<int32_t>(q.vitals, "_currentStrengthLevel");
    q.Minutes(30);
    REQUIRE(q.shown.size() == 4);
    CHECK(q.shown[3].find("stronger") != std::string::npos);
    q.Minutes(60);
    CHECK_EQ(q.shown.size(), 4u);
    // Another session, or switched off and on: it knows.
    q.feature->Reset();
    q.Minutes(60);
    CHECK_EQ(q.shown.size(), 4u);
}

TEST(Hints_StayAwayFromFightsCutscenesAndMenus) {
    Quiet q;
    q.fight = true;
    q.Minutes(10);
    q.fight = false, q.cutscene = true;
    q.Minutes(10);
    q.cutscene = false, q.game.frame.paused = true;
    q.Minutes(10);
    q.game.frame.paused = false;
    q.game.Set(q.messages, "activeInHierarchy", false);  // messages are off in the game's options
    q.Minutes(10);
    CHECK(q.shown.empty());
    q.game.Set(q.messages, "activeInHierarchy", true);
    q.Minutes(1);
    CHECK_EQ(q.shown.size(), 1u);
}

TEST(Hints_SurviveAMissingDisplayAndABrokenFile) {
    Quiet q;
    std::ofstream(q.folder.Path() / L"hints_seen.txt") << "settings\nsomething else\n\n";
    q.game.StaticField<Obj*>("HudGui", "_instance") = nullptr;
    q.game.StaticField<Obj*>("TheForest.Utils.LocalPlayer", "<Vitals>k__BackingField") = nullptr;
    q.Minutes(5);
    q.game.StaticField<Obj*>("HudGui", "_instance") = q.hud;
    q.Minutes(20);
    CHECK(q.shown.empty());  // the only one that fits was seen
    CHECK(runner::StatusOf(*q.feature).state == runner::State::kRunning);
}
