#pragma once
// A player with a keyboard, a mouse with side buttons and the corner in which
// the game tells them things: for the features with keys of their own.
#include <string>
#include <vector>

#include "fake_game.h"
#include "il2cpp_api.h"
#include "runner.h"
#include "settings.h"
#include "test_framework.h"

namespace sc_test {

struct HandyPlayer {
    FakeGame game;
    sc::Feature* feature = nullptr;
    std::vector<Obj*> keys;            // by the number of the key
    Obj *back = nullptr, *forward = nullptr;
    std::vector<int32_t> states;       // who else has the keys now (TheForest.Utils.InputState)
    std::vector<std::string> told;

    static constexpr int32_t kF = 20, kH = 22, kN = 28;

    explicit HandyPlayer(std::vector<std::string> omit = {}) : game(std::move(omit)) {
        const std::string kInput = "UnityEngine.InputSystem.", kButton = kInput + "Controls.ButtonControl";
        const auto& api = sc::Il2CppApi::Get();
        for (int i = 0; i <= 111; ++i) keys.push_back(game.New(kButton));
        std::string why;
        Obj* array = api.NewArray(api.FindClass("UnityEngine.InputSystem.Controls", "ButtonControl", &why), keys.size() - 1);
        for (size_t i = 1; i < keys.size(); ++i) static_cast<Obj**>(static_cast<void*>(api.ArrayData(array)))[i - 1] = keys[i];
        Obj* keyboard = game.New(kInput + "Keyboard");
        game.Field<Obj*>(keyboard, "m_Keys") = array;
        game.SetStatic(kInput + "Keyboard", "current", keyboard);
        Obj* mouse = game.New(kInput + "Mouse");
        back = game.New(kButton);
        forward = game.New(kButton);
        game.Set(mouse, "backButton", back);
        game.Set(mouse, "forwardButton", forward);
        game.SetStatic(kInput + "Mouse", "current", mouse);
        game.On("Sons.Input.InputSystem::GetState", [this](Call& c) {
            bool on = false;
            for (const int32_t s : states) on |= s == c.Arg<int32_t>(0);
            c.Return(on);
        });
        game.On("HudGui::DisplayGeneralMessage",
                [this](Call& c) { told.push_back(sc::Il2CppApi::Get().StringText(c.Arg<Obj*>(0))); });
        sc::settings::Get().language.Set("en");
        game.EnterWorld();
        Obj* hud = game.New("HudGui");
        game.Field<Obj*>(hud, "_taskMessagesContainer") = game.Component(game.NewGameObject("Messages"), "UnityEngine.Transform");
        game.StaticField<Obj*>("HudGui", "_instance") = hud;
    }

    void Hold(int32_t key, bool down = true) { game.Set(keys[static_cast<size_t>(key)], "isPressed", down); }
    void Press(int32_t key) {
        Hold(key);
        game.Ticks(2);
        Hold(key, false);
        game.Ticks(1);
    }
    void Switch(bool on) {
        sc::settings::SetMode(*feature, on ? sc::Mode::kOn : sc::Mode::kOff);
        sc::runner::SettingsChanged();
        game.Ticks(1);
    }
    sc::runner::State State() const { return sc::runner::StatusOf(*feature).state; }
};

}  // namespace sc_test
