// "COMPLETE" in the main menu: on, off, in another scene, with another title.
// And on the loading screen, where it fills with the title.
#include <algorithm>
#include <array>

#include "feature.h"
#include "runner.h"
#include "settings.h"
#include "test_framework.h"
#include "ui_fake.h"

using namespace sc;
using namespace sc_test;
using Node = UiFake::Node;

namespace {

struct Title {
    FakeGame game;
    UiFake ui{game};
    Node *menu = nullptr, *logo = nullptr, *readout = nullptr;
    Node* screen = nullptr;
    std::array<Node*, 3> loading{};  // the shadow, the edge, the red one
    bool laidOut = true;
    Vec2 picture{925, 720};
    Title() {
        game.On("UnityEngine.RectTransform::get_rect", [this](Call& c) {
            const bool loads = std::any_of(loading.begin(), loading.end(), [&](Node* n) { return n && c.self == n->transform; });
            c.Return(loads && laidOut                    ? Rect{-231.25f, -180, 462.5f, 360}
                     : logo && c.self == logo->transform ? Rect{-150, -124.5f, 300, 249}
                                                         : Rect{});
        });
        game.frame.place = Place::kMenu;
        for (Feature* f : Feature::All()) settings::SetMode(*f, Mode::kOff);
        runner::SettingsChanged();
    }
    void Open() {
        menu = ui.Make("TitleMenu", nullptr, {"UnityEngine.Canvas", "Sons.Gui.MenuTooltipActivator"});
        logo = ui.Make("GameLogo", ui.Make("MenuBottomStripWithLogo", menu), {"UnityEngine.UI.Image"});
        Obj* image = ui.Get(logo, "UnityEngine.UI.Image");
        Obj* sprite = game.New("UnityEngine.Sprite");
        game.Set(sprite, "texture", game.New("UnityEngine.Texture2D"));
        game.Set(sprite, "rect", Rect{0, 0, picture.x, picture.y});
        game.Set(image, "sprite", sprite);
        game.Set(image, "color", Color{1, 1, 1, 1});
        Node* root = ui.Make("VersionReadout", nullptr, {"Sons.Gui.VersionGui"});
        readout = ui.Make("Text", ui.Make("VersionCanvas", root, {"UnityEngine.Canvas"}), {"TMPro.TextMeshProUGUI"});
        game.Set(ui.Get(readout, "TMPro.TMP_Text"), "text", game.String("53951"));
        game.Field<Obj*>(ui.Get(root, "Sons.Gui.VersionGui"), "_versionText") = ui.Get(readout, "TMPro.TMP_Text");
    }
    void Load() {
        screen = ui.Make("TitleGui", nullptr, {"UnityEngine.Canvas"});
        constexpr std::array kNames{"GameLogoBackground", "GameLogoLine", "GameLogo"};
        constexpr std::array kColors{Color{0.07f, 0.1f, 0.11f, 1}, Color{0.96f, 0.57f, 0, 1}, Color{1, 1, 1, 1}};
        for (size_t i = 0; i < kNames.size(); ++i) {
            loading[i] = ui.Make(kNames[i], screen, {"UnityEngine.UI.Image"});
            Obj* image = ui.Get(loading[i], "UnityEngine.UI.Image");
            Obj* sprite = game.New("UnityEngine.Sprite");
            game.Set(sprite, "texture", game.New("UnityEngine.Texture2D"));
            game.Set(sprite, "rect", Rect{0, 0, picture.x, picture.y});
            game.Set(image, "sprite", sprite);
            game.Set(image, "color", kColors[i]);
        }
        Fill(0, 0);
    }
    void Fill(float red, float edge) {
        game.Field<float>(ui.Get(loading[0], "UnityEngine.UI.Image"), "m_FillAmount") = 1;
        game.Field<float>(ui.Get(loading[1], "UnityEngine.UI.Image"), "m_FillAmount") = edge;
        game.Field<float>(ui.Get(loading[2], "UnityEngine.UI.Image"), "m_FillAmount") = red;
    }
    Node* Word() { return UiFake::Child(loading[2], "SotfCompleteMark"); }
    float Shown(size_t layer) { return game.Get<Vec2>(Word()->kids[layer]->transform, "sizeDelta").y; }
    Node* Mark() { return UiFake::Child(logo, "SotfCompleteMark"); }
    Node* Version() { return UiFake::Child(logo, "SotfCompleteText"); }
};

}  // namespace

TEST(MenuMark_SetsTheWordFromTheTitlesOwnLetters) {
    Title t;
    t.Open();
    t.game.Ticks(3);
    REQUIRE(t.Mark() != nullptr);
    CHECK_EQ(t.Mark()->kids.size(), 14u);
    Obj* sprite = t.game.Get<Obj*>(t.ui.Get(t.logo, "UnityEngine.UI.Image"), "sprite");
    float right = 0;
    for (Node* piece : t.Mark()->kids) {
        Obj* image = t.ui.Get(piece, "UnityEngine.UI.RawImage");
        CHECK(t.game.Get<Obj*>(image, "texture") == t.game.Get<Obj*>(sprite, "texture"));
        CHECK(!t.game.Get<bool>(image, "raycastTarget"));
        const Vec2 at = t.game.Get<Vec2>(piece->transform, "anchoredPosition");
        const Vec2 size = t.game.Get<Vec2>(piece->transform, "sizeDelta");
        const Rect uv = t.game.Get<Rect>(image, "uvRect");
        CHECK(at.x >= 0 && at.y <= 0 && size.x > 0 && size.y > 0);
        CHECK(uv.x >= 0 && uv.x <= 1 && uv.x + uv.width >= 0 && uv.x + uv.width <= 1 && uv.y >= 0 && uv.y + uv.height <= 1);
        right = std::max(right, at.x + size.x);
    }
    CHECK(std::fabs(right - 300) < 0.01f);  // as wide as the title
    // Above the title, not on it: the picture is 233.5 high in its box of 249.
    const Vec2 at = t.game.Get<Vec2>(t.Mark()->transform, "anchoredPosition");
    CHECK(at.y > 116.7f && at.y < 130);
    REQUIRE(t.Version() != nullptr);
    CHECK(t.ui.TextOf(t.ui.Get(t.Version(), "TMPro.TMP_Text")) == SC_VERSION);
    // The game's own title and number stay as they were.
    CHECK(t.ui.TextOf(t.ui.Get(t.readout, "TMPro.TMP_Text")) == "53951");
    CHECK_EQ(t.game.Get<Vec2>(t.logo->transform, "sizeDelta").x, 0.0f);
}

TEST(MenuMark_HasNoSwitchAndGoesWithTheWholeMod) {
    CHECK(settings::DefaultIni().find("menu_mark") == std::string::npos);
    Title t;
    t.Open();
    const size_t objects = t.ui.Count();
    const int handles = Fake()->handles();
    Feature& mark = *Feature::Find("menu_mark");
    settings::SetMode(mark, Mode::kOff);
    CHECK(settings::ModeOf(mark) == Mode::kOn);
    for (int i = 0; i < 10; ++i) {
        settings::Get().enabled.Set("on");
        runner::SettingsChanged();
        t.game.Ticks(3);
        CHECK(t.Mark() != nullptr);
        settings::Get().enabled.Set("off");
        runner::SettingsChanged();
        t.game.Ticks(1);
        CHECK(t.Mark() == nullptr);
        CHECK_EQ(t.ui.Count(), objects);
    }
    CHECK_EQ(Fake()->handles(), handles);
    settings::ForgetForTest();
}

TEST(MenuMark_ComesBackWithTheMenu) {
    Title t;
    t.game.Ticks(5, 0.1f);  // no title yet
    t.Open();
    t.game.Ticks(3, 0.1f);
    CHECK(t.Mark() != nullptr);
    t.ui.Remove(t.menu);
    t.ui.scene = 2;  // the options, then the title again
    t.game.Ticks(30, 0.1f);
    t.ui.scene = 3;
    t.Open();
    t.game.Ticks(2, 0.1f);
    CHECK(t.Mark() != nullptr);
    CHECK_EQ(t.Mark()->kids.size(), 14u);
    // In a world it does nothing at all.
    t.game.frame.place = Place::kWorld;
    t.game.Ticks(1);
    t.game.ForgetCalls();
    t.game.Ticks(5);
    CHECK_EQ(t.game.Calls("UnityEngine.SceneManagement.SceneManager::GetActiveScene"), 0);
}

TEST(MenuMark_AnotherTitleGetsTheMenusFont) {
    Title t;
    t.picture = {1024, 1024};
    t.Open();
    t.game.Ticks(3);
    REQUIRE(t.Mark() != nullptr);
    REQUIRE(t.Mark()->kids.size() == 1);
    CHECK(t.ui.TextOf(t.ui.Get(t.Mark()->kids[0], "TMPro.TMP_Text")) == "COMPLETE");
}

TEST(MenuMark_WithoutATitleItStaysAway) {
    Title t;
    t.menu = t.ui.Make("TitleMenu", nullptr, {"UnityEngine.Canvas", "Sons.Gui.MenuTooltipActivator"});
    const size_t objects = t.ui.Count();
    t.game.Ticks(50, 0.1f);
    CHECK_EQ(t.ui.Count(), objects);
    CHECK(runner::StatusOf(*Feature::Find("menu_mark")).state == runner::State::kRunning);
}

TEST(MenuMark_FillsOnTheLoadingScreenAsTheTitleDoes) {
    Title t;
    t.Load();
    t.game.Ticks(3, 0.1f);
    REQUIRE(t.Word() != nullptr);
    REQUIRE(t.Word()->kids.size() == 3);
    const float high = 0.198f * 462.5f;
    for (size_t layer = 0; layer < 3; ++layer) {
        Node* window = t.Word()->kids[layer];
        CHECK(t.ui.Get(window, "UnityEngine.UI.RectMask2D") != nullptr);
        CHECK_EQ(window->kids.size(), 14u);
        // Every layer from its own picture, in its own colour.
        Obj* image = t.ui.Get(t.loading[layer], "UnityEngine.UI.Image");
        Obj* piece = t.ui.Get(window->kids[0], "UnityEngine.UI.RawImage");
        CHECK(t.game.Get<Obj*>(piece, "texture") == t.game.Get<Obj*>(t.game.Get<Obj*>(image, "sprite"), "texture"));
        CHECK(std::fabs(t.game.Get<Color>(piece, "color").b - t.game.Get<Color>(image, "color").b) < 0.001f);
    }
    CHECK(std::fabs(t.Shown(0) - high) < 0.01f);  // the shadow is there from the start
    CHECK_EQ(t.Shown(1), 0.0f);
    CHECK_EQ(t.Shown(2), 0.0f);

    t.Fill(0.4f, 0.413f);
    t.game.Ticks(1, 0.01f);
    CHECK(std::fabs(t.Shown(2) - 0.4f * high) < 0.01f);
    CHECK(std::fabs(t.Shown(1) - t.Shown(2) - 0.013f * 360) < 0.01f);  // an edge as thick as the title's

    t.game.frame.place = Place::kLoading;  // the player is there, the screen still is too
    t.Fill(1, 1);
    t.game.Ticks(1, 0.01f);
    CHECK(std::fabs(t.Shown(2) - high) < 0.01f);
    CHECK(std::fabs(t.Shown(1) - high) < 0.01f);
    t.game.ForgetCalls();
    t.game.Ticks(5, 0.01f);  // nothing changes: nothing is written
    CHECK_EQ(t.game.Calls("UnityEngine.RectTransform::set_sizeDelta"), 0);
}

TEST(MenuMark_LeavesWithTheLoadingScreen) {
    Title t;
    t.game.Ticks(3, 0.1f);
    const int handles = Fake()->handles();
    const size_t objects = t.ui.Count();
    for (int i = 0; i < 5; ++i) {
        ++t.ui.scene;
        t.game.frame.place = Place::kMenu;
        t.Load();
        t.game.Ticks(3, 0.1f);
        REQUIRE(t.Word() != nullptr);
        t.game.frame.place = Place::kWorld;
        t.game.Ticks(2);
        CHECK(t.Word() != nullptr);  // not a moment before the title
        t.ui.Remove(t.screen);
        t.loading = {};
        t.game.Ticks(2);
        CHECK_EQ(t.ui.Count(), objects);
        CHECK_EQ(Fake()->handles(), handles);
    }
    // And the main menu has its word again after that.
    ++t.ui.scene;
    t.game.frame.place = Place::kMenu;
    t.Open();
    t.game.Ticks(3, 0.1f);
    CHECK(t.Mark() != nullptr);
}

TEST(MenuMark_TheLoadingScreenGoesWithTheWholeMod) {
    Title t;
    t.Load();
    const size_t objects = t.ui.Count();
    t.game.Ticks(3, 0.1f);
    REQUIRE(t.Word() != nullptr);
    settings::Get().enabled.Set("off");
    runner::SettingsChanged();
    t.game.Ticks(1);
    CHECK_EQ(t.ui.Count(), objects);
    settings::ForgetForTest();
}

TEST(MenuMark_WaitsForTheLayoutOfTheLoadingScreen) {
    Title t;
    t.laidOut = false;
    t.Load();
    t.game.Ticks(3, 0.1f);
    CHECK(t.Word() == nullptr);
    t.laidOut = true;
    t.game.Ticks(2, 0.1f);
    CHECK(t.Word() != nullptr);
}

TEST(MenuMark_AnotherLoadingTitleStaysAsItIs) {
    Title t;
    t.picture = {1024, 1024};
    t.Load();
    const size_t objects = t.ui.Count();
    t.game.Ticks(50, 0.1f);
    CHECK_EQ(t.ui.Count(), objects);
    CHECK(runner::StatusOf(*Feature::Find("menu_mark")).state == runner::State::kRunning);
}
