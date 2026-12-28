#pragma once
// A game with the autopilot in it, for the tests of its commands.
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "../src/features/autopilot.h"
#include "fake_game.h"
#include "log.h"
#include "runner.h"
#include "temp_dir.h"
#include "test_framework.h"

namespace sc_test {

inline const std::string kPlayer = "TheForest.Utils.LocalPlayer";

struct Pilot {
    TempDir dir{L"autopilot"};
    FakeGame game;
    sc::Feature* feature = nullptr;
    int saves = 0;
    std::vector<int> buttonsPressed;

    Pilot() {
        sc::LogOpen(dir.Str() + L"\\log.txt", sc::LogLevel::Info);
        sc::autopilot::ForgetForTest();
        sc::autopilot::SetFolderForTest(dir.Str());
        game.On("Sons.Save.SaveGameManager::Save", [this](Call&) { ++saves; });
        feature = &game.Only("autopilot");
        game.mayAlwaysSearch = true;
    }
    ~Pilot() {
        sc::settings::SetMode(*feature, sc::Mode::kOff);  // the next test starts anew
        sc::runner::SettingsChanged();
        game.Ticks(1);
        sc::autopilot::ForgetForTest();
        sc::LogClose();
    }
    void EnterWorld() {
        game.EnterWorld({10, 5, 20});
        game.SetStatic(kPlayer, "GameObject", sc::unity::GameObjectOf(game.frame.player));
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
            if (sc::settings::Poll(game.frame.now)) sc::runner::SettingsChanged();  // as the host does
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
    // Another script after that one, with a log of its own.
    bool PlayNext(const std::string& text) {
        static int number = 0;
        Script(text, ("next" + std::to_string(++number) + ".txt").c_str());
        sc::LogOpen(dir.Str() + L"\\log.txt", sc::LogLevel::Info);
        return Finish();
    }
    Obj* camera() { return game.frame.cameraTransform; }
};

}  // namespace sc_test
