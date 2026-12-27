// autopilot.cpp: scripts, and the limits no script can lift.
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>

#include "../src/features/autopilot.h"
#include "../src/features/autopilot_script.h"
#include "fake_game.h"
#include "probe_feature.h"
#include "runner.h"
#include "temp_dir.h"
#include "test_framework.h"

using namespace sc;
using namespace sc_test;

namespace {

const std::string kPlayer = "TheForest.Utils.LocalPlayer";
const std::string kWeather = "TheForest.World.WeatherSystem";

SC_BINDINGS("test: autopilot");
SC_CLASS(SaveGame, "Sons.Save", "SaveGameManager");
SC_METHOD(Save, SaveGame, "static System.Void Save(System.String, System.String, System.Boolean)",
          void(Obj*, Obj*, bool));

struct Pilot {
    TempDir dir{L"autopilot"};
    FakeGame game;
    Feature* feature = nullptr;
    int saves = 0;
    std::vector<int> buttonsPressed;

    Pilot() {
        LogOpen(dir.Str() + L"\\log.txt", LogLevel::Info);
        autopilot::ForgetForTest();
        autopilot::SetFolderForTest(dir.Str());
        game.On("Sons.Save.SaveGameManager::Save", [this](Call&) { ++saves; });
        feature = &game.Only("autopilot");
        game.mayAlwaysSearch = true;
    }
    ~Pilot() {
        settings::SetMode(*feature, Mode::kOff);  // the next test starts anew
        runner::SettingsChanged();
        game.Ticks(1);
        autopilot::ForgetForTest();
        LogClose();
    }
    void EnterWorld() {
        game.EnterWorld({10, 5, 20});
        game.SetStatic(kPlayer, "GameObject", unity::GameObjectOf(game.frame.player));
        const std::string character = "FirstPersonCharacter", rotator = "SimpleMouseRotator";
        game.SetStatic(kPlayer, "FpCharacter", game.Component(game.NewGameObject("body", {character}), character));
        Obj* rot = game.Component(game.NewGameObject("rotator", {rotator}), rotator);
        game.Set(rot, "enabled", true);
        game.SetStatic(kPlayer, "CamRotator", rot);
        Obj* head = game.Component(game.NewGameObject("head"), "UnityEngine.Transform");
        game.Set(game.frame.cameraTransform, "parent", head);
    }
    void Script(const std::string& text, const char* name = "t.txt") {
        dir.Write(ToWideName(name), text);
        CHECK(feature->SetFromText(name));
    }
    static std::wstring ToWideName(const std::string& s) { return {s.begin(), s.end()}; }
    std::string Read(const wchar_t* name) {
        std::ifstream f(dir.Path() / name, std::ios::binary);
        std::ostringstream all;
        all << f.rdbuf();
        return all.str();
    }
    bool Logged(const char* text) { return Read(L"log.txt").find(text) != std::string::npos; }
    // Runs until the script has ended, at most so many seconds.
    bool Finish(double seconds = 60, float dt = 0.05f) {
        for (double t = 0; t < seconds; t += dt) {
            game.Ticks(1, dt);
            if (Logged(" finished: ") || Logged(" STOPPED ")) return Logged(" finished: ");
        }
        return false;
    }
    // Runs a whole script in the world and says whether it went through.
    bool Play(const std::string& text) {
        if (!game.frame.InWorld()) EnterWorld();
        Script(text);
        return Finish();
    }
    Obj* camera() { return game.frame.cameraTransform; }
};

std::vector<std::string> Parse(const std::map<std::string, std::string>& files, std::string* error) {
    const auto read = [&](const std::string& name) -> std::optional<std::string> {
        const auto at = files.find(name);
        return at == files.end() ? std::nullopt : std::optional(at->second);
    };
    std::vector<autopilot::Command> list;
    std::vector<std::string> out;
    if (!autopilot::ParseScript("a", read, &list, error)) return {"error"};
    for (const auto& c : list) out.push_back(c.Text());
    return out;
}

}  // namespace

TEST(AutopilotScript_LoopsIncludesAndQuotes) {
    std::string why;
    const auto list = Parse({{"a", "\xEF\xBB\xBFWait 1 # a comment\r\n\nloop 2\n  give \"Small Rock\" 3\n  include b\nend\nquit"},
                             {"b", "mark b"}},
                            &why);
    CHECK_EQ(why, std::string());
    REQUIRE(list.size() == 6);
    CHECK_EQ(list[0], std::string("wait 1"));
    CHECK_EQ(list[1], std::string("give \"Small Rock\" 3"));
    CHECK_EQ(list[2], std::string("mark b"));
    CHECK_EQ(list[4], std::string("mark b"));
    CHECK_EQ(list[5], std::string("quit"));
}

TEST(AutopilotScript_MistakesAreFoundBeforeAnythingRuns) {
    const auto error = [](const std::string& text) {
        std::string why;
        Parse({{"a", text}, {"self", "include self"}}, &why);
        return why;
    };
    CHECK_EQ(error("wait 1\nloop 3\nwait 1"), std::string("a:2: the loop has no \"end\""));
    CHECK_EQ(error("end"), std::string("a:1: \"end\" without a loop"));
    CHECK(error("include nobody").find("a:1: there is no nobody") == 0);
    CHECK(error("include self").find("too many scripts") != std::string::npos);
    CHECK(error("include ..\\x").find("not a file name") != std::string::npos);
    CHECK(error("give \"Rock").find("a quote is not closed") != std::string::npos);
    CHECK(error("within 5").find("no command after within") != std::string::npos);
}

TEST(AutopilotScript_HoursAndFrameStatistics) {
    CHECK_EQ(autopilot::ParseHour("14:30").value_or(-1), 14.5);
    CHECK_EQ(autopilot::ParseHour("6").value_or(-1), 6.0);
    CHECK(!autopilot::ParseHour("25"));
    CHECK(!autopilot::ParseHour("12:75"));
    CHECK(!autopilot::ParseHour("noon"));
    std::vector<float> ms(198, 10.0f);
    ms.push_back(40);
    ms.push_back(60);
    const auto s = autopilot::Summarize(ms);
    CHECK_EQ(s.frames, size_t{200});
    CHECK(std::abs(s.meanMs - 10.4) < 0.001);
    CHECK_EQ(s.lowFps, 20.0);  // the two slowest: 50 ms
    CHECK_EQ(s.worstMs, 60.0);
}

TEST(Autopilot_StartsANewGameThroughTheMenuAndSkipsTheIntro) {
    Pilot p;
    std::vector<std::string> pressed;
    std::map<Obj*, std::string> names;
    const auto button = [&](const char* name) {
        Obj* go = p.game.NewGameObject(name, {"UnityEngine.UI.Button"});
        Obj* b = p.game.Component(go, "UnityEngine.UI.Button");
        p.game.Set(b, "enabled", true);
        names[b] = name;
        return go;
    };
    Obj* single = button("SinglePlayerButton");
    Obj* fresh = button("NewGameButton");
    Obj* hard = button("HardButton");
    bool ready = false;
    p.game.On("UnityEngine.GameObject::Find", [&](Call& c) {
        const std::string name = Il2CppApi::Get().StringText(c.Arg<Obj*>(0));
        c.Return<Obj*>(name == "SinglePlayerButton" ? single : name == "NewGameButton" ? fresh : name == "HardButton" ? hard : nullptr);
    });
    p.game.On("UnityEngine.UI.Selectable::IsInteractable", [&](Call& c) { c.Return(ready); });
    p.game.On("UnityEngine.UI.Button::Press", [&](Call& c) { pressed.push_back(names[c.self]); });
    bool cutscene = true;
    p.game.On("Sons.Cutscenes.CutsceneManager::IsCutscenePlaying", [&](Call& c) { c.Return(cutscene); });
    p.game.On("Sons.Cutscenes.CutsceneManager::SkipActiveCutscene", [&](Call&) { cutscene = false; });
    p.Script("newgame hard\nwait_world\nwhere");
    p.game.Ticks(40, 0.1f);
    CHECK(pressed.empty());  // the menu is still fading in
    ready = true;
    p.game.Ticks(80, 0.1f);
    REQUIRE(pressed.size() == 3);
    CHECK_EQ(pressed[0], std::string("SinglePlayerButton"));
    CHECK_EQ(pressed[1], std::string("NewGameButton"));
    CHECK_EQ(pressed[2], std::string("HardButton"));
    CHECK(!p.Logged("t.txt:1 ok"));
    p.game.frame.place = Place::kLoading;
    p.game.Ticks(5, 0.1f);
    CHECK(p.Logged("t.txt:1 ok"));
    CHECK(!cutscene);
    p.EnterWorld();
    p.game.Ticks(20, 0.1f);
    CHECK(!p.Logged("t.txt:2 ok"));  // settles for three seconds
    CHECK(p.Finish());
}

TEST(Autopilot_AClickTheMenuSwallowedIsRepeated) {
    Pilot p;
    std::map<std::string, Obj*> objects;
    std::map<Obj*, std::string> names;
    for (const char* name : {"SinglePlayerButton", "NewGameButton", "NormalButton"}) {
        objects[name] = p.game.NewGameObject(name, {"UnityEngine.UI.Button"});
        Obj* b = p.game.Component(objects[name], "UnityEngine.UI.Button");
        p.game.Set(b, "enabled", true);
        names[b] = name;
    }
    std::vector<std::string> pressed;
    p.game.On("UnityEngine.GameObject::Find", [&](Call& c) {
        const std::string name = Il2CppApi::Get().StringText(c.Arg<Obj*>(0));
        // The first click does nothing: the second page only comes after another one.
        const bool there = name == "SinglePlayerButton" || pressed.size() >= 2;
        c.Return<Obj*>(there && objects.count(name) ? objects[name] : nullptr);
    });
    p.game.On("UnityEngine.UI.Selectable::IsInteractable", [&](Call& c) { c.Return(true); });
    p.game.On("UnityEngine.UI.Button::Press", [&](Call& c) { pressed.push_back(names[c.self]); });
    p.Script("newgame");
    p.game.Ticks(150, 0.1f);
    REQUIRE(pressed.size() == 4);
    CHECK_EQ(pressed[0], std::string("SinglePlayerButton"));
    CHECK_EQ(pressed[1], std::string("SinglePlayerButton"));
    CHECK_EQ(pressed[2], std::string("NewGameButton"));
    CHECK_EQ(pressed[3], std::string("NormalButton"));
}

TEST(Autopilot_NothingIsSavedOnceAScriptRuns) {
    Pilot p;
    p.EnterWorld();
    REQUIRE(sc_bindings.Resolve(nullptr));
    p.game.Ticks(3);  // on, but there is no script
    Save(nullptr, nullptr, false);
    CHECK_EQ(p.saves, 1);
    CHECK(p.Play("wait 0"));
    CHECK(autopilot::SavingBlocked());
    Save(nullptr, nullptr, false);
    CHECK_EQ(p.saves, 1);
    settings::SetMode(*p.feature, Mode::kOff);  // also when it is switched off
    runner::SettingsChanged();
    p.game.Ticks(2);
    Save(nullptr, nullptr, false);
    CHECK_EQ(p.saves, 1);
}

TEST(Autopilot_StopsInANetworkGame) {
    Pilot p;
    p.EnterWorld();
    p.game.frame.role = Role::kServer;
    CHECK(!p.Play("wait 0\ntime 12"));
    CHECK(p.Logged("this is a network game"));
    CHECK_EQ(p.game.Calls("Sons.Environment.TimeOfDayHolder::SetDirectTime"), 0);
}

TEST(Autopilot_StopsAtTheFirstFaultOfTheModAndPutsAllBack) {
    Pilot p;
    auto* probe = dynamic_cast<Probe*>(Feature::Find("test_probe"));
    REQUIRE(probe != nullptr);
    probe->Clear();
    p.EnterWorld();
    probe->onTick = [&](const Frame&) {
        if (probe->ticks > 20) p.game.Throw("broken");
    };
    p.Script("feature test_probe on\nhud off\nfreeze_time on\nwait 30\nmark never");
    CHECK(!p.Finish());
    CHECK(p.Logged("a fault of test_probe"));
    CHECK(!p.Logged("never"));
    CHECK(settings::ModeOf(*probe) == Mode::kOff);
    CHECK_EQ(p.game.Calls("Sons.Gui.UiManager::SetShowAllOffUserOverride"), 2);
    CHECK_EQ(p.game.Calls("Sons.Environment.TimeOfDayHolder::SetBaseTimeSpeed"), 2);
    probe->Clear();
}

TEST(Autopilot_AFailedCommandEndsTheScriptUnlessItMayFail) {
    Pilot p;
    CHECK(!p.Play("try give nothing\ngive nothing\nmark never"));
    CHECK(p.Logged("t.txt:1 failed"));
    CHECK(p.Logged("t.txt:2 FAILED"));
    CHECK(!p.Logged("never"));
    CHECK(p.Logged("STOPPED"));
}

TEST(Autopilot_UnknownCommandsAndMissingWorldAreSaid) {
    {
        Pilot p;
        p.Script("wait 0\nfly high");
        p.game.Ticks(3);
        CHECK(p.Logged("t.txt:2: unknown command fly"));
        CHECK(!p.Logged("> wait"));
    }
    Pilot p;
    p.Script("time 12");
    CHECK(!p.Finish());
    CHECK(p.Logged("there is no world yet"));
}

TEST(Autopilot_ACommandThatDoesNotEndIsStopped) {
    {
        Pilot p;
        CHECK(!p.Play("within 2 newgame"));  // the wrong moment fails at once
        CHECK(p.Logged("a game is already running"));
    }
    Pilot q;
    q.Script("within 2 newgame");
    CHECK(!q.Finish(5));
    CHECK(q.Logged("not done after 2 s: waiting for the button SinglePlayerButton"));
}

TEST(Autopilot_TheFileWrittenAgainRunsAgain) {
    Pilot p;
    CHECK(p.Play("mark first"));
    p.dir.Write(L"t.txt", "mark second");
    const auto path = p.dir.Path() / L"t.txt";
    std::filesystem::last_write_time(path, std::filesystem::last_write_time(path) + std::chrono::seconds(5));
    p.game.Ticks(30, 0.1f);
    CHECK(p.Logged("second"));
}

TEST(Autopilot_TimeSeasonAndWeather) {
    Pilot p;
    p.EnterWorld();
    int64_t ticks = 0;
    p.game.On("Sons.Environment.TimeOfDayHolder::SetDirectTime", [&](Call& c) {
        std::memcpy(&ticks, static_cast<const uint8_t*>(c.args[0]) + 24, sizeof(ticks));
    });
    Obj* seasons = p.game.New("Sons.Atmosphere.SeasonsManager");
    p.game.SetStatic("Sons.Atmosphere.SeasonsManager", "Instance", seasons);
    int32_t season = -1;
    p.game.On("Sons.Atmosphere.SeasonsManager::LockSeason", [&](Call& c) { season = c.Arg<int32_t>(0); });
    Obj* weather = p.game.New(kWeather);
    p.game.StaticField<Obj*>(kWeather, "Instance") = weather;
    p.game.Field<float>(weather, "_baseTimeToWaitBeforeCheckingForRain") = 120;
    int32_t rain = -1;
    p.game.On(kWeather + "::ForceRain", [&](Call& c) { rain = c.Arg<int32_t>(0); });
    p.game.StaticField<Obj*>("Sons.Atmosphere.CloudManager", "_instance") = p.game.New("Sons.Atmosphere.CloudManager");
    float clouds = 0;
    p.game.On("Sons.Atmosphere.CloudManager::LockStormFactor", [&](Call& c) { clouds = c.Arg<float>(0); });
    CHECK(p.Play("time 14:30\nseason autumn\nweather snow\nlightning"));
    CHECK(clouds > 0.4f && clouds < 0.8f);
    CHECK_EQ(ticks, int64_t{522'000'000'000});
    CHECK_EQ(season, 3);
    CHECK_EQ(rain, 2);
    CHECK_EQ(p.game.Calls(kWeather + "::StartRaining"), 1);
    CHECK_EQ(p.game.Calls(kWeather + "::TriggerLightning"), 1);
    CHECK(p.game.Field<float>(weather, "_baseTimeToWaitBeforeCheckingForRain") > 1e8f);
    p.feature->Reset();
    CHECK_EQ(p.game.Field<float>(weather, "_baseTimeToWaitBeforeCheckingForRain"), 120.0f);
    CHECK_EQ(p.game.Calls("Sons.Atmosphere.SeasonsManager::UnlockSeason"), 1);
    CHECK_EQ(clouds, -1.0f);  // the game's own again
}

TEST(Autopilot_TeleportLandsOnTheGround) {
    Pilot p;
    p.EnterWorld();
    p.game.ray = [](Vec3 o, Vec3, float distance, RaycastHit* hit) {
        if (o.y < 12 || o.y - 12 > distance) return false;
        hit->point = {o.x, 12, o.z};
        return true;
    };
    std::vector<Vec3> to;
    p.game.On("TheForest.Utils.PlayerTeleportUtil::GotoPosition", [&](Call& c) {
        to.push_back(c.Arg<Vec3>(0));
        p.game.frame.playerPos = to.size() == 1 ? Vec3{100, -40, 300} : to.back();  // falls through once
    });
    // While it blocks the mouse the game takes over the rotation there is.
    float look = 0;
    p.game.On(kPlayer + "::SetLookRotation", [&](Call& c) {
        if (!c.Arg<bool>(1)) look = c.Arg<Vec2>(0).y;
    });
    CHECK(p.Play("teleport 100 15 300 90"));
    CHECK_EQ(look, 90.0f);
    REQUIRE(to.size() == 2);
    CHECK_EQ(to[0].y, 12.3f);
    CHECK_EQ(to[1].x, 100.0f);
    CHECK_EQ(p.game.Calls(kPlayer + "::SetLookRotation"), 2);
}

TEST(Autopilot_TheCameraLeavesTheHeadAndComesBack) {
    Pilot p;
    p.EnterWorld();
    Obj* head = p.game.Get<Obj*>(p.camera(), "parent");
    p.game.On("UnityEngine.Rendering.HighDefinition.HDCamera::GetOrCreate", [&](Call& c) {
        c.Return(p.game.New("UnityEngine.Rendering.HighDefinition.HDCamera"));
    });
    p.dir.Write(L"fly.txt", "seconds 4\n0 10 0 0 0\n0 10 40 0 0 0 30\n");
    CHECK(p.Play("cam 1 2 3 90 0 0 40"));
    CHECK(p.game.Get<Obj*>(p.camera(), "parent") == nullptr);
    CHECK_EQ(p.game.Get<Vec3>(p.camera(), "position").x, 1.0f);
    CHECK_EQ(p.game.Get<float>(p.game.frame.camera, "fieldOfView"), 40.0f);
    CHECK(!p.game.Get<bool>(p.game.GetStatic<Obj*>(kPlayer, "CamRotator"), "enabled"));
    CHECK_EQ(p.game.Calls("UnityEngine.Rendering.HighDefinition.HDCamera::Reset"), 1);  // one cut
    CHECK_EQ(p.game.Calls("FirstPersonCharacter::LockView"), 1);

    p.Script("path fly.txt async\nwait 2\nmark half\nwait_path\nmark end", "u.txt");
    LogOpen(p.dir.Str() + L"\\log.txt", LogLevel::Info);
    for (int i = 0; i < 100 && !p.Logged("half"); ++i) p.game.Ticks(1, 0.05f);
    const float half = p.game.Get<Vec3>(p.camera(), "position").z;
    CHECK(half > 15 && half < 25);
    CHECK(p.Finish());
    CHECK(std::abs(p.game.Get<Vec3>(p.camera(), "position").z - 40) < 0.01f);
    CHECK_EQ(p.game.Calls("UnityEngine.Rendering.HighDefinition.HDCamera::Reset"), 2);  // the start, not the flight

    p.feature->Reset();
    CHECK(p.game.Get<Obj*>(p.camera(), "parent") == head);
    CHECK_EQ(p.game.Get<float>(p.game.frame.camera, "fieldOfView"), 60.0f);
    CHECK(p.game.Get<bool>(p.game.GetStatic<Obj*>(kPlayer, "CamRotator"), "enabled"));
    CHECK_EQ(p.game.Calls("FirstPersonCharacter::UnLockView"), 1);
}

TEST(Autopilot_TheModsSettingsChangeForTheSessionOnly) {
    Pilot p;
    auto* probe = dynamic_cast<Probe*>(Feature::Find("test_probe"));
    REQUIRE(probe != nullptr);
    probe->Clear();
    const auto ini = p.dir.Path() / L"sotf-complete.ini";
    p.dir.Write(L"sotf-complete.ini", "[debug]\nautopilot=t.txt\n[test]\ntest_probe=off\n");
    settings::Open(ini.wstring());
    CHECK(settings::ModeOf(*p.feature) == Mode::kOn);  // a file name switches it on
    CHECK(p.Play("feature test_probe on\noption test_probe amount 0.25\nquality low\nmod off\nmod on\nmod off\nstate"));
    CHECK_EQ(float(probe->amount), 0.25f);
    CHECK(settings::ModeOf(*probe) == Mode::kOn);
    CHECK(runner::Suspended());
    CHECK(p.Logged("test_probe"));
    p.feature->Reset();
    CHECK_EQ(float(probe->amount), 0.5f);
    CHECK(settings::ModeOf(*probe) == Mode::kOff);
    CHECK(!runner::Suspended());
    CHECK_EQ(int(settings::Get().quality), 0);
    settings::Poll(1000);
    settings::Poll(2000);
    CHECK_EQ(p.Read(L"sotf-complete.ini"), std::string("[debug]\nautopilot=t.txt\n[test]\ntest_probe=off\n"));
    settings::ForgetForTest();
}

TEST(Autopilot_IsNotInTheShippedIni) {
    CHECK(settings::DefaultIni().find("autopilot") == std::string::npos);
}

TEST(Autopilot_ItemsAndBuildingsByNameOrNumber) {
    Pilot p;
    p.EnterWorld();
    const auto item = [&](const char* name, int id) {
        Obj* o = p.game.New("Sons.Items.Core.ItemData");
        p.game.Field<Obj*>(o, "_name") = p.game.String(name);
        p.game.Field<int32_t>(o, "_id") = id;
        return o;
    };
    p.game.SetStatic("Sons.Items.Core.ItemDatabaseManager", "Items",
                     p.game.List({item("Rock", 393), item("SmallRock", 476), item("Katana", 367)}));
    std::vector<std::pair<int, int>> given;
    p.game.On(kPlayer + "::AddItem", [&](Call& c) {
        given.emplace_back(c.Arg<int32_t>(0), c.Arg<int32_t>(1));
        c.Return(true);
    });
    std::string equipped;
    p.game.SetStatic("TheForest.DebugConsole", "x", 0);
    Obj* console = p.game.New("TheForest.DebugConsole");
    p.game.On("TheForest.DebugConsole::GetInstance", [&](Call& c) { c.Return(console); });
    p.game.On("TheForest.DebugConsole::_equipitem",
              [&](Call& c) { equipped = Il2CppApi::Get().StringText(c.Arg<Obj*>(0)); });

    const std::string structures = "Sons.Crafting.Structures.StructureCraftingSystem";
    Obj* system = p.game.Component(p.game.NewGameObject("structures", {structures}), structures);
    Obj* database = p.game.New("Sons.Crafting.Structures.StructureRecipeDatabase");
    Obj* cabin = p.game.New("Sons.Crafting.Structures.StructureRecipe");
    p.game.Field<Obj*>(cabin, "_displayName") = p.game.String("Small Log Cabin");
    p.game.Field<int32_t>(cabin, "_id") = 7;
    p.game.Field<Obj*>(database, "_recipes") = p.game.List({cabin});
    p.game.Field<Obj*>(system, "_recipeDatabase") = database;
    Obj* built = nullptr;
    bool finished = false;
    p.game.On(structures + "::PlaceStructureNode", [&](Call& c) {
        built = c.Arg<Obj*>(0);
        finished = c.Arg<bool>(5);
    });
    CHECK(p.Play("give rock 5\ngive 476\nequip kata\nbuild \"log cabin\" 12\nbuild list\ntry give ro"));
    REQUIRE(given.size() == 2);
    CHECK_EQ(given[0].first, 393);  // the whole name goes before a part of one
    CHECK_EQ(given[0].second, 5);
    CHECK_EQ(given[1].first, 476);
    CHECK_EQ(equipped, std::string("367"));
    CHECK(built == cabin);
    CHECK(finished);
    CHECK(p.Logged("more than one item \"ro\": Rock (393), SmallRock (476)"));
}

TEST(Autopilot_MeasuresAndTakesPictures) {
    Pilot p;
    p.EnterWorld();
    p.game.On("UnityEngine.ScreenCapture::CaptureScreenshot", [&](Call& c) {
        std::ofstream(std::filesystem::path(Il2CppApi::Get().StringText(c.Arg<Obj*>(0)))) << "png";
    });
    CHECK(p.Play("fps 2 empty beach\nscreenshot a\nrecord film 30\nwait 1\nrecord off"));
    const std::string csv = p.Read(L"fps.csv");
    CHECK(csv.find("t.txt,empty beach,") != std::string::npos);
    CHECK(csv.find(",20.00,") != std::string::npos);  // 50 ms a frame
    CHECK(std::filesystem::exists(p.dir.Path() / L"shots" / L"a.png"));
    CHECK(std::filesystem::exists(p.dir.Path() / L"shots" / L"film" / L"000001.png"));
    CHECK_EQ(p.game.GetStatic<float>("UnityEngine.Time", "captureDeltaTime"), 0.0f);
}

TEST(Autopilot_FindsObjectsOfAClassByName) {
    Pilot p;
    p.EnterWorld();
    Obj* lamp = p.game.NewGameObject("lamp", {"UnityEngine.Light"});
    p.game.Set(p.game.Component(lamp, "UnityEngine.Transform"), "position", Vec3{10, 5, 25});
    CHECK(p.Play("find Light\nfind UnityEngine.Light 1\ntry find Nonsense"));
    CHECK(p.Logged("5.0 m  10.00 5.00 25.00  lamp"));
    CHECK(p.Logged("there is no class Nonsense"));
}

TEST(Autopilot_OnAndOffTenTimesLeavesNothingBehind) {
    Pilot p;
    p.EnterWorld();
    CHECK(p.Play("wait 0"));
    p.Script("cam 0 50 0 0 0\nhud off\nhands off\nfreeze_time on\nmod off\nwait 100", "u.txt");
    const auto toggle = [&](Mode mode) {
        settings::SetMode(*p.feature, mode);
        runner::SettingsChanged();
        p.game.Ticks(20, 0.05f);
    };
    toggle(Mode::kOff);
    const int handles = Fake()->handles();
    for (int i = 0; i < 10; ++i) {
        toggle(Mode::kOn);
        CHECK(runner::Suspended());
        CHECK(p.game.Get<Obj*>(p.camera(), "parent") == nullptr);
        toggle(Mode::kOff);
        CHECK(!runner::Suspended());
        CHECK(p.game.Get<Obj*>(p.camera(), "parent") != nullptr);
    }
    CHECK_EQ(Fake()->handles(), handles);
}

TEST(Autopilot_IsNotThereWithoutAWayToHoldBackSaves) {
    TempDir dir(L"autopilot");
    FakeGame game({"Sons.Save.SaveGameManager::Save"});
    autopilot::SetFolderForTest(dir.Str());
    Feature& f = game.Only("autopilot");
    game.EnterWorld();
    game.Ticks(3);
    CHECK(runner::StatusOf(f).state == runner::State::kUnavailable);
    autopilot::ForgetForTest();
}
