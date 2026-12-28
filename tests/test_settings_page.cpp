// The settings page, on a small copy of the game's options menu.
#include "compat.h"
#include "ini.h"
#include "probe_feature.h"
#include "quality.h"
#include "runner.h"
#include "temp_dir.h"
#include "test_framework.h"
#include "ui_fake.h"

using namespace sc;
using namespace sc_test;
using Node = UiFake::Node;

namespace {

const std::string kNs = "Sons.Gui.Options.";

// The options of the main menu or of the pause menu: three pages with a tab
// each, in the game's order of objects.
struct Options {
    FakeGame game;
    UiFake ui{game};
    Node *panel = nullptr, *tabs = nullptr, *groups = nullptr;
    Obj* manager = nullptr;
    std::vector<Obj*> pages;
    bool inWorld;

    explicit Options(bool world = false, std::vector<std::string> omit = {})
        : game(With(std::move(omit))), inWorld(world) {
        for (const char* c : {"DisplayOptionsGui", "GraphicsOptionsGui", "AudioOptionsGui"})
            ui.Derive((kNs + c).c_str(), (kNs + "OptionsGui").c_str());
        ui.Derive("UnityEngine.UI.Button.ButtonClickedEvent", "UnityEngine.Events.UnityEventBase");
        ui.Derive((kNs + "CustomGameSetupGuiManager").c_str(), (kNs + "OptionsGuiManager").c_str());
        for (const auto& [field, type, at] : std::vector<std::tuple<const char*, const char*, int>>{
                 {"_items", "System.String[]", 0x10}, {"_size", "System.Int32", 0x18}})
            Fake()->defineField(Fake()->defineClass("System.Collections.Generic", "List<System.String>", "System.Object", -1),
                                field, type, false, at, at == 0x10 ? 8 : 4);
        // The manager shows one page and hides the other.
        game.On(kNs + "OptionsGuiManager::SetActive", [this](Call& c) { Show(c.Arg<Obj*>(0)); });
        game.On("Sons.Gui.LinkTextGui::SetText", [this](Call& c) {
            game.Set(ui.Below(ui.Of(c.self), "TMPro.TMP_Text"), "text", c.Arg<Obj*>(0));
        });
        Open();
        if (world) {
            game.EnterWorld();
            game.StaticField<Obj*>("Sons.Gui.PauseMenu", "_instance") = menu;
        } else {
            game.frame.place = Place::kMenu;
        }
        game.Only("settings_page");
        settings::Get().language.Set("en");
    }
    ~Options() { settings::ForgetForTest(); }
    static std::vector<std::string> With(std::vector<std::string> omit) {
        // Its hook would sit on a function all fake methods of its type share.
        omit.push_back("Sons.Gui.Options.OptionsGuiManager::<OnResetButton>b__26_0");
        return omit;
    }

    Obj* menu = nullptr;

    void Open() {
        Node* root = ui.Make("PauseMenu", nullptr, {"Sons.Gui.PauseMenu", "UnityEngine.Canvas"});
        menu = ui.Get(root, "Sons.Gui.PauseMenu");
        panel = ui.Make("OptionsPanel", root, {kNs + "OptionsGuiManager"}, !inWorld);
        manager = ui.Get(panel, kNs + "OptionsGuiManager");
        game.Field<Obj*>(menu, "_activateForOptions") = ui.List({panel->go});
        tabs = ui.Make("TitlePanel", panel);
        groups = ui.Make("GroupsPanel", panel);
        Node* tip = ui.Make("TooltipPanel", panel, {"UnityEngine.UI.Image", kNs + "OptionGuiTooltipController"});
        Text(ui.Make("Text", tip, {"TMPro.TextMeshProUGUI"}), "");
        ui.Make("PreviousTabButtonPanel", tabs);
        pages.clear();
        for (const char* name : {"Display", "Graphics", "Audio"}) Page(name, ui.Get(tip, kNs + "OptionGuiTooltipController"));
        ui.Make("NextTabButtonPanel", tabs);
        game.Field<Obj*>(manager, "_optionGroups") = ui.List(pages);
        game.Field<Obj*>(manager, "_resetButton") =
            ui.Get(ui.Make("ResetButton", panel, {"UnityEngine.UI.Button"}), "UnityEngine.UI.Button");
        Show(pages[0]);
    }
    void Text(Node* n, const char* text) {
        Obj* t = ui.Get(n, "TMPro.TextMeshProUGUI");
        game.Set(t, "text", game.String(text));
        game.Set(t, "color", Color{0.78f, 0.78f, 0.78f, 1});
        ui.Part(n, "UnityEngine.Localization.Components.LocalizeStringEvent");
    }
    void Page(const std::string& name, Obj* tooltip) {
        Node* tab = ui.Make(name + "Title", tabs, {"UnityEngine.UI.Button", "Sons.Gui.LinkTextGui", "UnityEngine.UI.LayoutElement"});
        ui.Part(tab, "UnityEngine.Localization.Components.LocalizeStringEvent");
        Text(ui.Make("TextBase", ui.Make("ContentPanel", tab), {"TMPro.TextMeshProUGUI"}), name.c_str());
        Node* page = ui.Make(name + "Panel", groups, {kNs + name + "OptionsGui", "Sons.Input.InputGamepadMenuHelper"}, false);
        Obj* gui = ui.Get(page, kNs + "OptionsGui");
        Node* scroll = ui.Make("OptionsScrollPanel", page, {"UnityEngine.UI.ScrollRect"});
        Node* content = ui.Make("Content", ui.Make("Viewport", scroll));
        game.Field<Obj*>(ui.Get(scroll, "UnityEngine.UI.ScrollRect"), "m_Content") = content->transform;
        for (int g = 0; g < 2; ++g) {
            Node* sub = ui.Make("OptionsSubgroup", ui.Make("SettingsGroup", content));
            Text(ui.Make("ScreenLabel", ui.Make("LabelPanel", sub), {"TMPro.TextMeshProUGUI"}), "SCREEN");
            Node* rows = ui.Make("OptionsInteractives", sub);
            for (int r = 0; r < 3; ++r) Dropdown(rows);
            SliderRow(rows);
        }
        // The click of the tab, as the scene file has it.
        Obj* button = ui.Get(tab, "UnityEngine.UI.Button");
        Obj* event = ui.Plain("UnityEngine.UI.Button.ButtonClickedEvent");
        Obj* calls = ui.Plain("UnityEngine.Events.PersistentCallGroup");
        Obj* call = ui.Plain("UnityEngine.Events.PersistentCall");
        Obj* arguments = ui.Plain("UnityEngine.Events.ArgumentCache");
        game.Field<Obj*>(button, "m_OnClick") = event;
        game.Field<Obj*>(event, "m_PersistentCalls") = calls;
        game.Field<Obj*>(calls, "m_Calls") = ui.List({call});
        game.Field<int32_t>(call, "m_Mode") = 2;
        game.Field<Obj*>(call, "m_Arguments") = arguments;
        game.Field<Obj*>(arguments, "m_ObjectArgument") = gui;

        game.Field<Obj*>(gui, "_groupButton") = button;
        game.Field<Obj*>(gui, "_groupParent") = page->go;
        game.Field<Obj*>(gui, "_tooltipController") = tooltip;
        game.Field<Obj*>(gui, "_menuOptions") = ui.List({ui.Plain(kNs + "MenuOptionGui")});
        game.Field<Obj*>(gui, "_currentTooltipPotentialMatches") = ui.List({});
        pages.push_back(gui);
    }
    void Dropdown(Node* rows) {
        Node* row = ui.Make("VSyncOptionGui", rows);
        Text(ui.Make("Label", ui.Make("LabelPanel", row), {"TMPro.TextMeshProUGUI"}), "VSYNC");
        Node* box = ui.Make("DropdownPanel", row);
        Node* d = ui.Make("Dropdown", box, {"Sons.UiElements.SonsDropdown", "Sons.Gui.DropdownEventManager"});
        Text(ui.Make("Label", box, {"TMPro.TextMeshProUGUI"}), "DISABLED");
        Node* popup = ui.Make("Template", box, {"UnityEngine.UI.ScrollRect"}, false);
        game.Field<Obj*>(ui.Get(d, "TMPro.TMP_Dropdown"), "m_Template") = popup->transform;
    }
    void SliderRow(Node* rows) {
        Node* row = ui.Make("GammaOptionGui", rows, {kNs + "LinkSliderToText"});
        Text(ui.Make("Label", ui.Make("LabelPanel", row), {"TMPro.TextMeshProUGUI"}), "GAMMA");
        Node* box = ui.Make("SliderPanel", row);
        Node* readout = ui.Make("ReadoutLabel", box, {"TMPro.TextMeshProUGUI"});
        ui.Make("Slider", box, {"Sons.UiElements.SonsSlider", "Sons.Gui.SliderEventManager"});
        game.Field<Obj*>(ui.Get(row, kNs + "LinkSliderToText"), "_text") = ui.Get(readout, "TMPro.TMP_Text");
    }
    void Show(Obj* gui) {
        Obj*& active = game.Field<Obj*>(manager, "_active");
        for (Obj* page : ListOf())
            ui.SetActive(ui.Of(game.Field<Obj*>(page, "_groupParent")), page == gui);
        active = gui;
    }
    std::vector<Obj*> ListOf() {
        const auto items = unity::ListItems(game.Field<Obj*>(manager, "_optionGroups"));
        return {items.begin(), items.end()};
    }

    // ---- The mod's page
    Node* Page() { return UiFake::Child(groups, "SotfCompletePanel"); }
    Obj* Gui() { return ui.Get(Page(), kNs + "OptionsGui"); }
    Node* Content() { return UiFake::Child(Page(), "OptionsScrollPanel/Viewport/Content"); }
    Node* Block(int i) { return Content()->kids.at(static_cast<size_t>(i))->kids.at(0); }
    // The rows that show, in their order.
    std::vector<std::string> Rows(int block) {
        std::vector<std::string> out;
        for (Node* k : UiFake::Child(Block(block), "OptionsInteractives")->kids)
            if (k->active) out.push_back(k->name.substr(13));  // "SotfComplete "
        return out;
    }
    Node* Row(const std::string& name) {
        for (int b = 0; b < 2; ++b)
            for (Node* k : UiFake::Child(Block(b), "OptionsInteractives")->kids)
                if (k->active && k->name == "SotfComplete " + name) return k;
        return nullptr;
    }
    std::string RowText(const std::string& name) { return ui.TextOf(ui.Below(Row(name), "TMPro.TMP_Text")); }
    Obj* Box(const std::string& name) { return ui.Below(Row(name), "TMPro.TMP_Dropdown"); }
    Obj* Bar(const std::string& name) { return ui.Below(Row(name), "UnityEngine.UI.Slider"); }
    void Pick(const std::string& row, int value) {  // the player, with an arrow
        REQUIRE(Row(row) != nullptr);
        game.Field<int32_t>(Box(row), "m_Value") = value;
        game.Ticks(1);
    }
    // To the section of the test features.
    void Section(const char* name) {
        const auto& names = ui.choices[Box("section")];
        const auto at = std::find(names.begin(), names.end(), name);
        REQUIRE(at != names.end());
        Pick("section", static_cast<int>(at - names.begin()));
        game.Ticks(30);
    }
    // The mouse on a row; without one it leaves them all.
    std::string HelpOf(Node* row) {
        game.Field<Obj*>(Gui(), "_currentTooltipPotentialMatches") = row ? ui.List({row->go}) : ui.List({});
        game.Ticks(1, 0.3f);
        return HelpText();
    }
    std::string HelpText() { return ui.TextOf(ui.Below(HelpNode(), "TMPro.TMP_Text")); }
    Node* HelpNode() {
        Node* found = nullptr;
        for (Node* k : panel->kids)
            if (k->name.starts_with("TooltipPanel(")) found = k;
        return found;
    }
    void OpenPage() {
        game.Ticks(2, 0.2f);
        REQUIRE(Page() != nullptr);
        Show(Gui());
        game.Ticks(10, 0.05f);
    }
};

std::string SectionOf(const Feature& f) { return f.Section(); }

// A check that shows the text it is about.
void CheckText(bool ok, const std::string& text) {
    if (!ok) Fail(__FILE__, __LINE__, text);
}

}  // namespace

TEST(SettingsPage_AddsATabAndAPageToTheGamesOwn) {
    Options o;
    o.game.Ticks(2, 0.2f);
    REQUIRE(o.Page() != nullptr);
    CHECK_EQ(o.ListOf().size(), 4u);
    CHECK(o.ListOf().back() == o.Gui());
    CHECK(!o.ui.Shown(o.Page()));  // the page the game opened stays open
    // The tab stands behind the last one, says what it is, and its click
    // names the new page.
    REQUIRE(o.tabs->kids.size() == 6);
    Node* tab = o.tabs->kids[4];
    CHECK(tab->active && tab->name == "SotfCompleteTitle");
    CHECK(o.ui.TextOf(o.ui.Below(tab, "TMPro.TMP_Text")) == "SOTF-COMPLETE");
    Obj* button = o.ui.Get(tab, "UnityEngine.UI.Button");
    CHECK(o.game.Field<Obj*>(o.Gui(), "_groupButton") == button);
    const auto argument = [&](Obj* b) {
        Obj* group = o.game.Field<Obj*>(o.game.Field<Obj*>(b, "m_OnClick"), "m_PersistentCalls");
        Obj* call = unity::ListItems(o.game.Field<Obj*>(group, "m_Calls"))[0];
        return o.game.Field<Obj*>(o.game.Field<Obj*>(call, "m_Arguments"), "m_ObjectArgument");
    };
    CHECK(argument(button) == o.Gui());
    CHECK(argument(o.game.Field<Obj*>(o.pages[2], "_groupButton")) == o.pages[2]);
    // The game's pages are as they were; the copy has none of their options.
    CHECK_EQ(unity::ListItems(o.game.Field<Obj*>(o.pages[0], "_menuOptions")).size(), 1u);
    CHECK_EQ(unity::ListItems(o.game.Field<Obj*>(o.Gui(), "_menuOptions")).size(), 0u);
    CHECK(o.game.Field<Obj*>(o.Gui(), "_tooltipController") == nullptr);
    // Nothing that translates came along, and it never woke up.
    CHECK(o.ui.Below(o.Page(), "UnityEngine.Localization.Components.LocalizeStringEvent") == nullptr);
    CHECK(o.ui.Below(tab, "UnityEngine.Localization.Components.LocalizeStringEvent") == nullptr);
    CHECK(o.game.Field<Obj*>(o.Gui(), "_firstSelected") ==
          o.ui.Of(o.ui.Below(o.Row("enabled"), "TMPro.TMP_Dropdown"))->go);
}

TEST(SettingsPage_ListsTheRegistryBySection) {
    Options o;
    o.OpenPage();
    CHECK(o.Rows(0) == (std::vector<std::string>{"enabled", "quality", "language", "section"}));
    // Every section with a feature on the page, once.
    std::vector<std::string> sections;
    for (const Feature* f : Feature::All())
        if (!f->Info().hidden && !f->Info().fixed && std::string(f->Id()) != "settings_page" &&
            std::find(sections.begin(), sections.end(), f->Section()) == sections.end())
            sections.push_back(f->Section());
    CHECK_EQ(o.ui.choices[o.Box("section")].size(), sections.size());
    // The probe of the tests has one option of every type.
    settings::SetMode(g_probe, Mode::kOn);
    o.Section(SectionOf(g_probe).c_str());
    const std::vector<std::string> rows = o.Rows(1);
    const auto at = std::find(rows.begin(), rows.end(), "test_probe");
    REQUIRE(at != rows.end() && rows.end() - at >= 6);
    CHECK(std::vector<std::string>(at, at + 6) ==
          (std::vector<std::string>{"test_probe", "test_probe.amount", "test_probe.loud", "test_probe.count",
                                    "test_probe.style", "test_probe.file"}));
    CHECK(o.ui.choices[o.Box("test_probe")] == (std::vector<std::string>{"Off", "On"}));
    CHECK(o.ui.choices[o.Box("test_probe.style")] == (std::vector<std::string>{"Soft", "Normal", "Strong"}));
    CHECK_EQ(o.game.Field<int32_t>(o.Box("test_probe.style"), "m_Value"), 1);
    CHECK_EQ(o.game.Field<float>(o.Bar("test_probe.amount"), "m_Value"), 50.0f);  // steps
    CHECK(std::find(rows.begin(), rows.end(), "test_menu") == rows.end());  // hidden
}

TEST(SettingsPage_ChangesApplyAtOnceAndReachTheFile) {
    TempDir dir(L"page");
    dir.Write(L"a.ini", "; mine\r\n[general]\r\nenabled=on\r\n");
    Options o;
    settings::Open(dir.Str() + L"\\a.ini");
    settings::Get().language.Set("en");
    settings::SetMode(g_probe, Mode::kOn);
    o.OpenPage();
    o.Section(SectionOf(g_probe).c_str());
    o.Pick("test_probe.style", 2);
    CHECK_EQ(static_cast<int>(g_probe.style), 2);
    o.Pick("test_probe.loud", 1);
    CHECK(static_cast<bool>(g_probe.loud));
    o.game.Field<float>(o.Bar("test_probe.amount"), "m_Value") = 25.2f;  // dragged
    o.game.Ticks(1);
    CHECK_EQ(static_cast<float>(g_probe.amount), 0.25f);
    o.Pick("test_probe", 0);
    CHECK(settings::ModeOf(g_probe) == Mode::kOff);
    o.game.Ticks(20);
    CHECK(o.Row("test_probe.style") == nullptr);  // the options of what is off are put away
    CHECK(o.Row("test_probe") != nullptr);
    o.Pick("test_probe", 1);
    CHECK(settings::ModeOf(g_probe) == Mode::kOn);
    o.game.Ticks(20);
    CHECK(o.Row("test_probe.style") != nullptr);
    settings::Flush();
    const std::string text = ReadAll(dir.Path() / L"a.ini");
    CHECK(text.find("; mine") != text.npos);
    CHECK(text.find("test_probe=on") != text.npos);
    CHECK(text.find("test_probe.amount=0.25") != text.npos);
}

// Who closes the options may close the game next.
namespace {
void CloseAndLookAtTheFile(bool world) {
    TempDir dir(L"page_closed");
    const auto path = dir.Write(L"a.ini", "[general]\r\nenabled=on\r\n");
    Options o(world);
    settings::Open(path.wstring());
    o.game.Only("settings_page");  // the file had all the others on again
    settings::Get().language.Set("en");
    settings::SetMode(g_probe, Mode::kOn);
    settings::Flush();
    o.game.frame.paused = world;
    o.ui.SetActive(o.panel, true);  // the player has opened the options
    o.OpenPage();
    o.Section(SectionOf(g_probe).c_str());
    o.Pick("test_probe.style", 2);
    if (world) o.game.frame.paused = false;  // Esc: the whole menu is gone
    else o.Show(o.pages[0]);
    o.game.Ticks(1);
    // Another program may hold the new file for a moment; then it is written again.
    for (int i = 0; i < 800 && ReadAll(path).find("style=strong") == std::string::npos; ++i) Sleep(10);
    CHECK(ReadAll(path).find("test_probe.style=strong") != std::string::npos);
}
}  // namespace
TEST(SettingsPage_ClosedItWritesAtOnce) { CloseAndLookAtTheFile(false); }
TEST(SettingsPage_ClosedWithThePauseMenuItWritesAtOnce) { CloseAndLookAtTheFile(true); }

TEST(SettingsPage_AShortClickOnASliderIsAWholeStep) {
    Options o;
    settings::SetMode(g_probe, Mode::kOn);
    o.OpenPage();
    o.Section(SectionOf(g_probe).c_str());
    Obj* bar = o.Bar("test_probe.count");  // 1 .. 16, at 4
    CHECK_EQ(o.game.Field<float>(bar, "m_Value"), 3.0f);
    o.game.Field<float>(bar, "m_Value") += 0.01f;
    o.game.Ticks(1);
    CHECK_EQ(static_cast<int>(g_probe.count), 5);
    CHECK_EQ(o.game.Field<float>(bar, "m_Value"), 4.0f);
    for (int i = 0; i < 5; ++i) {  // still held: slow, not a step per frame
        o.game.Field<float>(bar, "m_Value") += 0.01f;
        o.game.Ticks(1);
    }
    CHECK_EQ(static_cast<int>(g_probe.count), 5);
    o.game.Ticks(2);
    o.game.Field<float>(bar, "m_Value") -= 0.02f;
    o.game.Ticks(1);
    CHECK_EQ(static_cast<int>(g_probe.count), 4);
    CHECK_EQ(o.game.Field<float>(o.ui.Below(o.Row("test_probe.count"), "Sons.Gui.SliderEventManager"), "_globalMultiplier"),
             15.0f);
}

TEST(SettingsPage_FollowsChangesFromElsewhere) {
    Options o;
    settings::SetMode(g_probe, Mode::kOn);
    o.OpenPage();
    o.Section(SectionOf(g_probe).c_str());
    settings::SetOption(g_probe.style, std::string_view("soft"));
    settings::SetOption(g_probe.amount, 0.9);
    o.game.Ticks(5, 0.1f);
    CHECK_EQ(o.game.Field<int32_t>(o.Box("test_probe.style"), "m_Value"), 0);
    CHECK_EQ(o.game.Field<float>(o.Bar("test_probe.amount"), "m_Value"), 90.0f);
    CHECK_EQ(static_cast<float>(g_probe.amount), 0.9f);
    // Another language: all texts and choices.
    settings::Get().language.Set("ru");
    o.game.Ticks(5, 0.1f);
    // The strings of the fake game know no UTF-8: compare what they make of it.
    const auto ru = [&](const char* text) { return Il2CppApi::Get().StringText(o.game.String(text)); };
    CHECK(o.ui.choices[o.Box("test_probe")][0] == ru("Выкл."));
    CHECK(o.RowText("section") == ru("Раздел"));
}

TEST(SettingsPage_SaysWhatAFeatureDoes) {
    Options o;
    settings::SetMode(g_hostProbe, Mode::kOn);
    settings::SetMode(g_probe, Mode::kOn);
    g_probe.refuse = "no lamps";
    runner::SettingsChanged();
    o.game.Ticks(1);
    o.OpenPage();
    o.Section(SectionOf(g_probe).c_str());
    CHECK(o.RowText("test_probe").find("not in this version of the game") != std::string::npos);
    // The help line shows with the page, and follows the pointer.
    REQUIRE(o.HelpNode() != nullptr);
    CHECK(o.ui.Shown(o.HelpNode()));
    CHECK(o.HelpText().find("features are on") != std::string::npos);
    Node* under = UiFake::Child(o.Row("test_probe"), "DropdownPanel/Label");
    o.game.Field<Obj*>(o.Gui(), "_currentTooltipPotentialMatches") = o.ui.List({under->go});
    o.game.Ticks(5, 0.1f);
    CHECK(o.HelpText().find("no lamps") != std::string::npos);
    o.Show(o.pages[0]);
    o.game.Ticks(1);
    CHECK(!o.ui.Shown(o.HelpNode()));
    g_probe.Clear();
}

// Every row of every section, as the player reads it.
TEST(SettingsPage_ItsTextsAreCleanInBothLanguages) {
    Options o;
    for (Feature* f : Feature::All()) settings::SetMode(*f, Mode::kOn);  // what is off hides its options
    for (const char* language : {"en", "ru"}) {
        settings::Get().language.Set(language);
        const bool russian = std::string(language) == "ru";
        o.OpenPage();
        const size_t sections = o.ui.choices[o.Box("section")].size();
        for (size_t s = 0; s < sections; ++s) {
            o.Pick("section", static_cast<int>(s));
            o.game.Ticks(80);
            for (const std::string& name : o.Rows(1)) {
                Node* row = o.Row(name);
                const std::string help = o.HelpOf(row);
                CheckText(help.find("..") == help.npos, name + ": " + help);
                if (!russian || name.starts_with("test_")) continue;
                for (const char* word : {"Auto", "auto", " or ", " and "})
                    CheckText(help.find(word) == help.npos, name + ": " + help);
                // The names of the choices have to be words of the page's language.
                const std::string file = o.ui.Below(row, "TMPro.TMP_Dropdown") ? o.ui.choices[o.Box(name)].at(0) : "";
                if (file.empty() || file.find(".txt") != file.npos) continue;  // a slider, or the name of a file
                for (const std::string& choice : o.ui.choices[o.Box(name)])
                    CheckText(std::none_of(choice.begin(), choice.end(), [](char c) { return c >= 'a' && c <= 'z'; }),
                              name + ": " + choice);
            }
        }
    }
}

TEST(SettingsPage_NamesTheModsAFeatureIsLeftToInTheReadersLanguage) {
    Options o(true);
    o.game.frame.paused = true;
    o.ui.SetActive(o.panel, true);  // the player has opened the options
    compat::SetModsForTest({"RealFog.dll"});
    settings::SetMode(*Feature::Find("ground_fog"), Mode::kOn);
    settings::Get().language.Set("ru");
    runner::SettingsChanged();
    o.OpenPage();
    const std::string section = Feature::Find("ground_fog")->Section();
    for (size_t s = 0; s < o.ui.choices[o.Box("section")].size() && !o.Row("ground_fog"); ++s) {
        o.Pick("section", static_cast<int>(s));
        o.game.Ticks(80);
    }
    REQUIRE(o.Row("ground_fog") != nullptr);
    const std::string help = o.HelpOf(o.Row("ground_fog"));
    CheckText(help.find("RealFog") != help.npos && help.find("RealWeather") != help.npos, help);
    CheckText(help.find(" or ") == help.npos, help);
    compat::SetModsForTest({});
}

TEST(SettingsPage_ThePresetRowSaysWhatItMeans) {
    Options o;
    settings::ChoosePreset(0);  // the fixture has switched things off
    o.OpenPage();
    const auto choices = [&] { return o.ui.choices[o.Box("quality")]; };
    const auto shown = [&] { return o.game.Field<int32_t>(o.Box("quality"), "m_Value"); };
    using Words = std::vector<std::string>;
    CHECK(choices() == (Words{"Auto (medium)", "Low", "Medium", "High", "Ultra"}));
    CHECK_EQ(shown(), 0);
    o.Section(SectionOf(g_presetProbe).c_str());
    CHECK_EQ(o.game.Field<int32_t>(o.Box("test_preset"), "m_Value"), 0);  // not in medium
    CHECK(o.Row("test_preset.reach") == nullptr);
    CHECK(o.HelpOf(o.Row("test_preset")).find("In the presets: high, ultra.") != std::string::npos);
    // Another preset takes the rows below with it.
    const auto pick = [&](int quality, Tier tier) {
        o.Pick("quality", quality);
        settings::UsePreset(tier);  // as the host does on the next frame
        runner::SettingsChanged();
        o.game.Ticks(20, 0.05f);
    };
    pick(3, Tier::kHigh);
    CHECK_EQ(shown(), 3);
    CHECK_EQ(o.game.Field<int32_t>(o.Box("test_preset"), "m_Value"), 1);
    REQUIRE(o.Row("test_preset.reach") != nullptr);
    CHECK(o.HelpOf(o.Row("test_preset.reach")).find("With this preset: 2.0") != std::string::npos);
    // A value of the player's own: the row says so for as long as there is one.
    o.Pick("test_preset", 0);
    o.game.Ticks(20, 0.05f);
    CHECK(choices() == (Words{"Auto (medium)", "Low", "Medium", "High", "Ultra", "Your own (high)"}));
    CHECK_EQ(shown(), 5);
    CHECK(o.HelpOf(o.Row("quality")).find("differs from the preset") != std::string::npos);
    pick(4, Tier::kUltra);
    CHECK_EQ(choices().size(), 5u);
    CHECK_EQ(shown(), 4);
    CHECK_EQ(o.game.Field<int32_t>(o.Box("test_preset"), "m_Value"), 1);
    CHECK_EQ(static_cast<float>(g_presetProbe.reach), 3.0f);
}

TEST(SettingsPage_NamesTheComputerThePresetIsPickedFor) {
    Options o;
    const std::string info = "UnityEngine.SystemInfo";
    o.game.SetStatic<Obj*>(info, "graphicsDeviceName", o.game.String("NVIDIA GeForce RTX 3080"));
    o.game.SetStatic<int32_t>(info, "graphicsMemorySize", 10053);
    o.game.SetStatic<Obj*>(info, "processorType", o.game.String("Intel(R) CC150 CPU @ 3.50GHz"));
    o.game.SetStatic<int32_t>(info, "processorCount", 16);
    o.game.SetStatic<int32_t>(info, "systemMemorySize", 16334);
    settings::ChoosePreset(0);
    settings::UsePreset(quality::Update(o.game.frame));
    o.OpenPage();
    CHECK(o.ui.choices[o.Box("quality")][0] == "Auto (ultra)");
    const std::string help = o.HelpOf(o.Row("quality"));
    CheckText(help.find("GeForce RTX 3080 with 10 GB, Intel CC150, 16 GB of memory") != help.npos, help);
}

TEST(SettingsPage_SaysWhenTheSettingsCannotBeSaved) {
    TempDir dir(L"page_protected");
    const std::wstring path = dir.Write(L"a.ini", "[general]\r\nenabled=on\r\n").wstring();
    Options o;
    settings::Open(path);
    settings::Get().language.Set("en");
    o.OpenPage();
    const auto heading = [&] { return o.ui.TextOf(o.ui.Below(o.Block(0), "TMPro.TMP_Text")); };
    CHECK(heading().find("cannot be saved") == std::string::npos);
    REQUIRE(CreateDirectoryW((path + L".new").c_str(), nullptr));  // as if the folder were protected
    o.Pick("quality", 1);
    settings::Flush();
    o.game.Ticks(1, 0.3f);
    CheckText(heading().find("settings cannot be saved: the game folder is write-protected") != std::string::npos, heading());
    CHECK_EQ(static_cast<int>(settings::Get().quality), 1);
    RemoveDirectoryW((path + L".new").c_str());
    o.Pick("quality", 2);
    settings::Flush();
    o.game.Ticks(1, 0.3f);
    CHECK(heading().find("cannot be saved") == std::string::npos);
}

TEST(SettingsPage_TheWholeModOffLeavesThePageToTurnItOn) {
    Options o;
    o.OpenPage();
    o.Pick("enabled", 0);
    CHECK(!settings::Get().enabled);
    runner::SettingsChanged();
    o.game.Ticks(5);
    CHECK(o.Page() != nullptr);
    o.Pick("enabled", 1);
    CHECK(static_cast<bool>(settings::Get().enabled));
}

TEST(SettingsPage_InTheWorldItComesWithThePauseMenu) {
    Options o(true);
    o.game.Ticks(20);
    CHECK(o.Page() == nullptr);
    o.game.frame.paused = true;
    o.game.Ticks(2);
    REQUIRE(o.Page() != nullptr);
    CHECK_EQ(o.ListOf().size(), 4u);
    o.game.Ticks(80);  // a few rows per frame, of the section that was chosen last
    // Closing and opening again changes nothing.
    o.game.frame.paused = false;
    o.game.Ticks(5);
    o.game.frame.paused = true;
    const size_t objects = o.ui.Count();
    o.game.Ticks(5);
    CHECK_EQ(o.ListOf().size(), 4u);
    CHECK_EQ(o.ui.Count(), objects);
}

TEST(SettingsPage_ANewSceneGetsAPageOfItsOwn) {
    Options o;
    o.OpenPage();
    o.ui.Remove(o.ui.Of(o.menu));  // the scene is gone, with everything in it
    o.game.Ticks(5, 0.1f);
    o.ui.scene = 2;
    o.Open();
    o.game.Ticks(2, 0.1f);
    REQUIRE(o.Page() != nullptr);
    CHECK_EQ(o.ListOf().size(), 4u);
    CHECK(runner::StatusOf(*Feature::Find("settings_page")).state == runner::State::kRunning);
}

TEST(SettingsPage_TheSetupOfACustomGameIsNotTheOptions) {
    Options o;
    o.ui.Remove(o.ui.Of(o.menu));
    o.ui.scene = 2;
    Node* setup = o.ui.Make("Setup", nullptr, {kNs + "CustomGameSetupGuiManager", "UnityEngine.Canvas"});
    const size_t objects = o.ui.Count();
    o.game.Ticks(20, 0.1f);
    CHECK_EQ(o.ui.Count(), objects);
    CHECK(setup->kids.empty());
}

TEST(SettingsPage_SwitchedOffTenTimesLeavesNoTrace) {
    Options o;
    const size_t objects = o.ui.Count();
    const int handles = Fake()->handles();
    Feature& page = *Feature::Find("settings_page");
    for (int i = 0; i < 10; ++i) {
        settings::SetMode(page, Mode::kOn);
        runner::SettingsChanged();
        o.OpenPage();
        CHECK_EQ(o.ListOf().size(), 4u);
        settings::SetMode(page, Mode::kOff);
        runner::SettingsChanged();
        o.game.Ticks(1);
        CHECK(o.ListOf() == o.pages);
        CHECK(o.ui.Shown(o.ui.Of(o.pages[0])));  // back to a page of the game
        CHECK_EQ(o.ui.Count(), objects);
        o.ui.scene++;
    }
    CHECK_EQ(Fake()->handles(), handles);
    for (Obj* gui : o.pages) CHECK_EQ(unity::ListItems(o.game.Field<Obj*>(gui, "_menuOptions")).size(), 1u);
}

TEST(SettingsPage_AMenuOfAnotherShapeIsLeftAlone) {
    Options o;
    // No page has a slider any more.
    for (Obj* gui : o.pages)
        while (Obj* slider = o.ui.Below(o.ui.Of(gui), "Sons.UiElements.SonsSlider")) o.ui.Remove(o.ui.Of(slider));
    const size_t objects = o.ui.Count();
    o.game.Ticks(20, 0.1f);
    CHECK(o.ListOf() == o.pages);
    CHECK_EQ(o.ui.Count(), objects);
    CHECK(runner::StatusOf(*Feature::Find("settings_page")).state == runner::State::kRunning);
}

TEST(SettingsPage_AMissingNameLeavesItOutWithTheReason) {
    Options o(false, {"Sons.Gui.Options.OptionsGui::_firstSelected"});
    o.game.Ticks(5);
    const runner::Status s = runner::StatusOf(*Feature::Find("settings_page"));
    CHECK(s.state == runner::State::kUnavailable);
    CHECK(s.reason.find("_firstSelected") != s.reason.npos);
}
