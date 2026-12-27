// The ring of the vitals fades while quiet; the subtitles have a ground.
#include "compat.h"
#include "feature.h"
#include "runner.h"
#include "test_framework.h"
#include "ui_fake.h"

using namespace sc;
using namespace sc_test;
using Node = UiFake::Node;

namespace {

struct Ring {
    FakeGame game;
    UiFake ui{game};
    Node *playerUi = nullptr, *picture = nullptr;
    Obj *gui = nullptr, *image = nullptr, *slot = nullptr;
    Feature* feature = nullptr;

    explicit Ring(bool withPicture = true) {
        game.EnterWorld();
        feature = &game.Only("hud_fade");
        playerUi = ui.Make("PlayerUI", nullptr, {"HudGui"});
        game.StaticField<Obj*>("HudGui", "_instance") = ui.Get(playerUi, "HudGui");
        Node* manager = ui.Make("VitalsGuiManager", ui.Make("PlayerVitalsUiWorldSpace", playerUi), {"Sons.VitalsGui"});
        gui = ui.Get(manager, "Sons.VitalsGui");
        if (withPicture) {
            Node* at = playerUi;
            for (const char* name : {"ScreenSpaceCanvas", "ToggleableHUD", "PlayerVitalUiRenderTextureGroup", "MaskVitals"})
                at = ui.Make(name, at);
            picture = ui.Make("VitalsRenderTexture", at, {"UnityEngine.UI.RawImage"});
            image = ui.Get(picture, "UnityEngine.UI.RawImage");
            game.Set(image, "color", Color{1, 1, 1, 1});
        }
        for (const char* f : {"_currentHealthFactor", "_currentEnergyFactor", "_currentVitalityFactor", "_currentFullnessFactor",
                              "_currentRestedFactor", "_currentHydrationFactor"})
            Of(f) = 0.9f;
        Of("_minFreezingDisplay") = 0.018f;
        Of("_minSicknessDisplay") = 1;
        Obj* armour = game.New("Sons.Wearable.Armour.PlayerArmourSystem");
        slot = game.New("Sons.Wearable.Armour.PlayerArmourSystem.ArmourSlotData");
        game.Field<float>(slot, "RemainingArmourpoints") = 40;
        game.Field<Obj*>(armour, "_armourSlotData") = game.List({slot});
        game.Field<Obj*>(gui, "_armourSystem") = armour;
    }
    float& Of(const char* field) { return game.Field<float>(gui, field); }
    float Alpha() { return game.Get<Color>(image, "color").a; }
    void Seconds(float s) { game.Ticks(static_cast<int>(s * 10), 0.1f); }
    void Fade() {
        Seconds(12);
        CHECK(Alpha() < 0.2f);
    }
};

struct Speech {
    FakeGame game;
    UiFake ui{game};
    Node *hud = nullptr, *canvas = nullptr, *text = nullptr;
    Obj *tmp = nullptr, *gui = nullptr;
    Feature* feature = nullptr;
    Speech() {
        game.On("TMPro.TMP_Text::get_preferredWidth", [](Call& c) { c.Return(400.0f); });
        game.On("TMPro.TMP_Text::get_preferredHeight", [](Call& c) { c.Return(50.0f); });
        game.On("UnityEngine.Texture2D::get_whiteTexture",
                [this](Call& c) { c.Return(game.New("UnityEngine.Texture2D")); });
        game.EnterWorld();
        feature = &game.Only("subtitles");
        hud = ui.Make("PlayerUI", nullptr, {"HudGui"});
        game.StaticField<Obj*>("HudGui", "_instance") = ui.Get(hud, "HudGui");
        canvas = ui.Make("GlobalSubtitlesPlayer", ui.Make("ScreenSpaceCanvas", hud), {"SubtitlesPlayerGui"});
        text = ui.Make("Text (TMP)", canvas, {"TMPro.TextMeshProUGUI"});
        tmp = ui.Get(text, "TMPro.TMP_Text");
        gui = ui.Get(canvas, "SubtitlesPlayerGui");
        game.Field<Obj*>(gui, "_text") = tmp;
        game.Set(tmp, "fontSize", 36.0f);
        game.Set(text->transform, "sizeDelta", Vec2{1000, 50});
        game.Set(text->transform, "anchoredPosition", Vec2{0, 75});
    }
    void Say(const char* words) { game.Field<Obj*>(tmp, "m_text") = game.String(words); }
    Node* Ground() { return UiFake::Child(canvas, "SotfCompleteSubtitleGround"); }
};

}  // namespace

TEST(HudFade_FadesWhenQuietAndIsBackAtOnce) {
    Ring r;
    r.Seconds(4);
    CHECK_EQ(r.Alpha(), 1.0f);
    r.Fade();
    r.Of("_currentHealthFactor") = 0.8f;  // a blow
    r.game.Ticks(1);
    CHECK_EQ(r.Alpha(), 1.0f);
    r.Fade();
    r.game.Field<float>(r.slot, "RemainingArmourpoints") = 10;  // one the armour took
    r.game.Ticks(1);
    CHECK_EQ(r.Alpha(), 1.0f);
    r.Fade();
    r.Of("_currentFullnessFactor") = 0.89f;  // hunger creeps: no news
    r.Seconds(1);
    CHECK(r.Alpha() < 0.2f);
    r.Of("_currentFullnessFactor") = 0.84f;
    r.game.Ticks(1);
    CHECK_EQ(r.Alpha(), 1.0f);
}

TEST(HudFade_StaysWhileSomethingIsWrong) {
    for (const auto& [field, value] : std::vector<std::pair<const char*, float>>{{"_currentHealthFactor", 0.5f},
                                                                               {"_currentEnergyFactor", 0.5f},
                                                                               {"_currentHydrationFactor", 0.1f},
                                                                               {"_currentColdFactor", 0.2f},
                                                                               {"_currentSicknessFactor", 5.0f}}) {
        Ring r;
        r.Of(field) = value;
        r.Seconds(30);
        CHECK_EQ(r.Alpha(), 1.0f);
    }
    Ring r;
    r.game.Field<bool>(r.gui, "_stealthGroupVisibilityGoal") = true;
    r.Seconds(30);
    CHECK_EQ(r.Alpha(), 1.0f);
}

TEST(HudFade_LeavesNothingBehind) {
    Ring r;
    r.game.Set(r.image, "color", Color{1, 1, 1, 0.8f});
    for (int i = 0; i < 10; ++i) {
        r.Fade();
        r.feature->Reset();
        CHECK(std::fabs(r.Alpha() - 0.8f) < 1e-4f);
    }
    r.Fade();
    r.ui.Remove(r.playerUi);
    r.Seconds(3);
    r.feature->Reset();
}

TEST(HudFade_IsOffWithHideHudAndCalmWithoutThePicture) {
    {
        Ring r(false);
        r.Seconds(20);
        CHECK(runner::StatusOf(*r.feature).state == runner::State::kRunning);
    }
    CHECK(Feature::Find("hud_fade")->Info().mode == Mode::kAuto);
    CHECK(std::string(Feature::Find("hud_fade")->Info().yields.at(0)) == compat::kHideHud);
}

TEST(Subtitles_AreLargerAndHaveAGroundWhileSomebodySpeaks) {
    Speech s;
    s.Say("");
    s.game.Ticks(5);
    CHECK_EQ(s.game.Get<float>(s.tmp, "fontSize"), 45.0f);
    CHECK_EQ(s.game.Get<Vec2>(s.text->transform, "sizeDelta").x, 1250.0f);
    CHECK(s.Ground() == nullptr);
    s.Say("Kelvin is deaf.");
    s.game.Ticks(1);
    REQUIRE(s.Ground() != nullptr);
    CHECK(s.ui.Shown(s.Ground()));
    CHECK(s.canvas->kids[0] == s.Ground());  // behind the words
    const Vec2 size = s.game.Get<Vec2>(s.Ground()->transform, "sizeDelta");
    CHECK(size.x > 400 && size.x < 460 && size.y > 50 && size.y < 80);
    CHECK(s.game.Get<Vec2>(s.Ground()->transform, "anchoredPosition").y < 75);
    s.Say("");
    s.game.Ticks(1);
    CHECK(!s.ui.Shown(s.Ground()));
}

TEST(Subtitles_LeaveNothingBehind) {
    Speech s;
    s.Say("Hello");
    const size_t objects = s.ui.Count();
    for (int i = 0; i < 10; ++i) {
        s.game.Ticks(3);
        CHECK(s.Ground() != nullptr);
        s.feature->Reset();
        CHECK_EQ(s.ui.Count(), objects);
        CHECK_EQ(s.game.Get<float>(s.tmp, "fontSize"), 36.0f);
        CHECK_EQ(s.game.Get<Vec2>(s.text->transform, "sizeDelta").x, 1000.0f);
    }
    s.game.Ticks(3);
    s.ui.Remove(s.canvas);
    s.game.Ticks(300, 0.1f);
    CHECK_EQ(s.game.Calls("UnityEngine.Object::FindObjectsByType"), 0);  // costs 40 ms in a world
    s.feature->Reset();
}
