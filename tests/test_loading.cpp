// loading.h, fast_loading and quick_start on the fake game.
#include "loading.h"

#include "speed_test.h"
#include "temp_dir.h"
#include "test_framework.h"

using namespace sc_test;
using sc::loading::What;

namespace {

constexpr const char* kLoader = "Sons.Loading.LoadScene";
constexpr const char* kQuality = "UnityEngine.QualitySettings";

struct Start {
    FakeGame game;
    int32_t scene = 0;  // the handle of the loading screen, when it is there
    int32_t title = 0;  // that of the title
    Start() {
        sc::loading::ForgetForTest();
        game.On("UnityEngine.SceneManagement.SceneManager::GetSceneByName", [this](Call& c) {
            const std::string name = sc::Il2CppApi::Get().StringText(c.Arg<Obj*>(0));
            CHECK(name == "SonsMainLoading" || name == "SonsTitleScene");
            c.Return(name == "SonsMainLoading" ? scene : title);
        });
        Locked() = -1;
    }
    ~Start() { sc::loading::ForgetForTest(); }
    void Busy(bool on) { game.SetStatic(kLoader, "IsLoading", on); }
    int32_t& Locked() { return game.StaticField<int32_t>("Sons.FpsLimiter", "_lockedTargetFps"); }
    // As the host does it.
    void Run(double seconds, float dt = 0.1f) {
        for (double t = 0; t < seconds - dt / 2; t += dt) {
            sc::loading::Update(game.frame);
            game.Ticks(1, dt);
        }
    }
    void ToTheWorld() {  // from the click in the menu to the loading screen
        Busy(true);
        Run(0.2);
        Busy(false);  // the title's loader is done
        Run(0.2);
        Busy(true);
        scene = 5;
        Run(0.2);
    }
};

}  // namespace

TEST(Loading_FollowsTheGameFromTheMenuIntoAWorldAndBack) {
    Start s;
    TempDir dir(L"loading");
    sc::LogOpen(dir.Str() + L"\\log.txt", sc::LogLevel::Info);
    s.Run(1);
    CHECK(sc::loading::Now() == What::kNothing);
    s.Busy(true);  // the title
    s.Run(3);
    CHECK(sc::loading::Now() == What::kMenu);
    s.Busy(false);
    s.Run(2);
    CHECK(sc::loading::Now() == What::kNothing);
    s.ToTheWorld();
    CHECK(sc::loading::Now() == What::kWorld);
    sc::loading::Note("with a test");
    s.Run(40);
    s.Busy(false);
    s.Run(1);  // the save is read, and there is no player yet
    CHECK(sc::loading::Now() == What::kWorld);
    s.game.EnterWorld();
    s.Run(1);
    CHECK(sc::loading::Now() == What::kWorld);  // the screen is black
    s.Run(2);
    CHECK(sc::loading::Now() == What::kNothing);
    s.Busy(true);  // a cave
    s.Run(5);
    CHECK(sc::loading::Now() == What::kNothing);
    s.game.LeaveWorld();
    s.scene = 0;
    s.Run(1);
    CHECK(sc::loading::Now() == What::kMenu);
    sc::LogClose();
    const std::string log = ReadAll(dir.Path() / L"log.txt");
    CHECK(log.find("the menu took 3.") != log.npos);
    CHECK(log.find("the world took 40.") != log.npos);
    CHECK(log.find("with a test") != log.npos);
}

TEST(Loading_AWorldThatNeverComesIsGivenUp) {
    Start s;
    s.ToTheWorld();
    s.Busy(false);
    s.Run(200, 1);
    CHECK(sc::loading::Now() == What::kWorld);
    s.Run(200, 1);
    CHECK(sc::loading::Now() == What::kNothing);
}

// The host is full, the connection breaks: the game goes back to the title.
TEST(Loading_AFailedLoadEndsWhereTheTitleIsBack) {
    Start s;
    sc::Feature& feature = s.game.Only("fast_loading");
    s.title = 3;
    s.ToTheWorld();
    s.Run(0.3);  // the title goes away while the loading screen comes
    CHECK(sc::loading::Now() == What::kWorld);
    s.title = 0;
    s.Run(5);
    CHECK_EQ(s.Locked(), 60);
    s.Busy(false);
    s.Run(2);
    CHECK(sc::loading::Now() == What::kWorld);  // the save is read, say
    s.Busy(true);
    s.scene = 0;
    s.title = 4;
    s.Run(3);
    s.Busy(false);
    s.Run(0.5);
    CHECK(sc::loading::Now() == What::kNothing);
    CHECK_EQ(s.Locked(), -1);
    CHECK(StateOf(feature) == sc::runner::State::kRunning);
    s.title = 0;  // and the next one is a load like any other
    s.ToTheWorld();
    CHECK(sc::loading::Now() == What::kWorld);
}

TEST(Loading_AnotherLoaderIsLeftAlone) {
    FakeGame older({"Sons.Loading.LoadScene::get_IsLoading"});
    sc::loading::ForgetForTest();
    sc::loading::Update(older.frame);
    CHECK(sc::loading::Now() == What::kNothing);
    sc::loading::ForgetForTest();
}

// ---- fast_loading

TEST(FastLoading_OnlyWhileAWorldLoads) {
    Start s;
    sc::Feature& feature = s.game.Only("fast_loading");
    s.game.SetStatic<int32_t>(kQuality, "vSyncCount", 1);
    s.Busy(true);  // the title loads as ever
    s.Run(2);
    s.Busy(false);
    s.Run(2);
    CHECK_EQ(s.Locked(), -1);
    CHECK_EQ(s.game.Calls("UnityEngine.Application::set_backgroundLoadingPriority"), 0);
    s.ToTheWorld();
    CHECK_EQ(s.Locked(), 60);
    CHECK_EQ(s.game.GetStatic<int32_t>(kQuality, "vSyncCount"), 0);
    CHECK_EQ(s.game.GetStatic<int32_t>("UnityEngine.Application", "backgroundLoadingPriority"), 4);
    s.game.SetStatic<int32_t>(kQuality, "vSyncCount", 2);  // the game reads its settings meanwhile
    s.Run(1);
    CHECK_EQ(s.game.GetStatic<int32_t>(kQuality, "vSyncCount"), 0);
    s.Busy(false);
    s.game.EnterWorld();
    s.Run(1);
    CHECK_EQ(s.Locked(), 60);  // until it is seen
    s.Run(3);
    CHECK_EQ(s.Locked(), -1);
    CHECK_EQ(s.game.GetStatic<int32_t>(kQuality, "vSyncCount"), 2);
    CHECK(StateOf(feature) == sc::runner::State::kRunning);
}

// Both features borrow the game's one lock for the frames. The player looks at
// something else while the world loads: what the other one had written must not be
// taken for the game's own.
TEST(FastLoading_AndAWindowInTheBackground) {
    Start s;
    s.game.Only("fast_loading");
    sc::settings::SetMode(*sc::Feature::Find("background_fps"), sc::Mode::kOn);
    sc::runner::SettingsChanged();
    const auto focus = [&](bool on) { s.game.SetStatic<bool>("UnityEngine.Application", "isFocused", on); };
    focus(false);
    s.ToTheWorld();
    s.Run(5);
    CHECK_EQ(s.Locked(), 60);
    s.Busy(false);
    s.game.EnterWorld();
    s.Run(9, 0.5f);  // the first frames of a world are slow
    CHECK(sc::loading::Now() == What::kWorld);
    CHECK_EQ(s.Locked(), 60);
    s.Run(3, 0.5f);
    CHECK(sc::loading::Now() == What::kNothing);
    s.Run(5);
    CHECK_EQ(s.Locked(), 30);
    focus(true);
    s.Run(1);
    CHECK_EQ(s.Locked(), -1);
}

TEST(FastLoading_SwitchedOffInTheMiddlePutsAllBack) {
    Start s;
    sc::Feature& feature = s.game.Only("fast_loading");
    s.game.SetStatic<int32_t>(kQuality, "vSyncCount", 1);
    s.Locked() = 144;  // somebody wants more than we do
    s.ToTheWorld();
    CHECK_EQ(s.Locked(), 144);
    CHECK_EQ(s.game.GetStatic<int32_t>(kQuality, "vSyncCount"), 0);
    Switch(s.game, feature, false);
    CHECK_EQ(s.Locked(), 144);
    CHECK_EQ(s.game.GetStatic<int32_t>(kQuality, "vSyncCount"), 1);
}

// ---- quick_start

namespace {

struct Logo : Start {
    Obj* loader;
    explicit Logo(float delay = 5) {
        game.Only("quick_start");
        loader = game.Component(game.NewGameObject("SceneLoader", {kLoader}), kLoader);
        game.Field<float>(loader, "_delay") = delay;
        game.Field<bool>(loader, "_startLoadSequence") = true;
        Banks(true);
    }
    void Banks(bool loaded) { game.SetStatic("FMOD_StudioSystem", "HasBanksLoaded", loaded); }
    float Delay() { return game.Field<float>(loader, "_delay"); }
};

}  // namespace

TEST(QuickStart_EndsTheLogoAfterAMoment) {
    Logo s;
    s.Run(1);
    CHECK_EQ(s.Delay(), 5.0f);
    s.Run(1);
    CHECK_EQ(s.Delay(), 0.0f);
    CHECK_EQ(s.game.scriptSearches, 1);
}

TEST(QuickStart_WaitsForTheSound) {
    Logo s;
    s.Banks(false);
    s.Run(3);
    CHECK_EQ(s.Delay(), 5.0f);
    s.Banks(true);
    s.Run(0.3);
    CHECK_EQ(s.Delay(), 0.0f);
}

TEST(QuickStart_TouchesNoOtherLoader) {
    {
        Logo menu(0.1f);  // a button of the title
        menu.Run(12);
        CHECK_EQ(menu.Delay(), 0.1f);
    }
    {
        Logo s;
        s.game.Field<bool>(s.loader, "_isMainSceneLoad") = true;
        s.Run(12);
        CHECK_EQ(s.Delay(), 5.0f);
    }
    Logo gone;
    gone.Run(0.5);
    gone.game.Kill(gone.loader);
    gone.Run(3);
    CHECK(StateOf(*sc::Feature::Find("quick_start")) == sc::runner::State::kRunning);
}
