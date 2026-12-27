// "COMPLETE" in the main menu: on, off, in another scene, with another title.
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
    Vec2 picture{925, 720};
    Title() {
        game.On("UnityEngine.RectTransform::get_rect", [this](Call& c) {
            c.Return(logo && c.self == logo->transform ? Rect{-150, -124.5f, 300, 249} : Rect{});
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
