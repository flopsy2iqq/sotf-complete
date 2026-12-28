// The mod's own page in the game's options, in the main menu and in the pause
// menu.
//
// It is a copy of the game's Display page: the same scroll view, headings, rows
// and fonts, with a tab of its own beside the others. The game's own code
// drives it: the tab is a copied button whose stored click ("show this page")
// now names the copy, the page is in the manager's list, so the shoulder
// buttons reach it, and the arrows, the keyboard and the controller work a row
// as they work the game's. The mod only looks at the rows' values.
//
// What is on it comes from the registry: every feature that is not hidden, by
// section, with its options. A new feature needs nothing here.
//
// sotf-dlssg has a row on the Graphics page and a hook there. This page is
// neither made from that one nor does it touch it.
#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

#include "diag_util.h"
#include "events.h"
#include "feature.h"
#include "guard.h"
#include "hardware.h"
#include "quality.h"
#include "runner.h"
#include "settings.h"
#include "ui_kit.h"

namespace sc {
namespace {

SC_BINDINGS("settings_page");
SC_CLASS(Manager, "Sons.Gui.Options", "OptionsGuiManager");
SC_FIELD(Pages, Manager, "System.Collections.Generic.List<Sons.Gui.Options.OptionsGui> _optionGroups", Obj*);
SC_FIELD(OpenPage, Manager, "Sons.Gui.Options.OptionsGui _active", Obj*);
SC_FIELD(ResetButton, Manager, "UnityEngine.UI.Button _resetButton", Obj*);
SC_METHOD(ShowPage, Manager, "System.Void SetActive(Sons.Gui.Options.OptionsGui)", void(Obj*, Obj*));
SC_OPTIONAL_METHOD(ResetConfirmed, Manager, "System.Void <OnResetButton>b__26_0()", void(Obj*));

SC_CLASS(Page, "Sons.Gui.Options", "OptionsGui");
SC_FIELD(PageLabel, Page, "TMPro.TMP_Text _groupLabel", Obj*);
SC_FIELD(PageTooltip, Page, "Sons.Gui.Options.OptionGuiTooltipController _tooltipController", Obj*);
SC_FIELD(PageTab, Page, "UnityEngine.UI.Button _groupButton", Obj*);
SC_FIELD(PagePanel, Page, "UnityEngine.GameObject _groupParent", Obj*);
SC_FIELD(PageFirst, Page, "UnityEngine.GameObject _firstSelected", Obj*);
SC_FIELD(PageOptions, Page, "System.Collections.Generic.List<Sons.Gui.Options.MenuOptionGui> _menuOptions", Obj*);
SC_FIELD(PageLast, Page, "UnityEngine.GameObject _lastSelected", Obj*);
SC_FIELD(PagePointed, Page, "System.Collections.Generic.List<UnityEngine.GameObject> _currentTooltipPotentialMatches",
         Obj*);
SC_CLASS(DisplayPage, "Sons.Gui.Options", "DisplayOptionsGui");
SC_CLASS(GraphicsPage, "Sons.Gui.Options", "GraphicsOptionsGui");
SC_CLASS(Tooltip, "Sons.Gui.Options", "OptionGuiTooltipController");
SC_FIELD(TooltipBackAlpha, Tooltip, "System.Single _initialBackgroundColorAlpha", float);

SC_CLASS(PauseMenu, "Sons.Gui", "PauseMenu");
SC_FIELD(PauseMenuNow, PauseMenu, "static Sons.Gui.PauseMenu _instance", Obj*);
SC_FIELD(PauseMenuOptions, PauseMenu, "System.Collections.Generic.List<UnityEngine.GameObject> _activateForOptions",
         Obj*);

SC_CLASS(Button, "UnityEngine.UI", "Button");
SC_CLASS(ScrollRect, "UnityEngine.UI", "ScrollRect");
SC_FIELD(ScrollContent, ScrollRect, "UnityEngine.RectTransform m_Content", Obj*);
SC_CLASS(GamepadHelper, "Sons.Input", "InputGamepadMenuHelper");
SC_METHOD(GamepadStartsAt, GamepadHelper, "System.Void SetLastActiveControl(UnityEngine.GameObject)",
          void(Obj*, Obj*));
SC_FIELD(GamepadWhiteList, GamepadHelper, "System.Boolean _useWhiteList", bool);
SC_CLASS(LinkText, "Sons.Gui", "LinkTextGui");
SC_METHOD(PutLinkText, LinkText, "System.Void SetText(System.String)", void(Obj*, Obj*));
SC_CLASS(LayoutElement, "UnityEngine.UI", "LayoutElement");
SC_METHOD(PreferWidth, LayoutElement, "System.Void set_preferredWidth(System.Single)", void(Obj*, float));

SC_CLASS(Dropdown, "TMPro", "TMP_Dropdown");
SC_FIELD(DropdownPopup, Dropdown, "UnityEngine.RectTransform m_Template", Obj*);
SC_CLASS(DropdownArrows, "Sons.Gui", "DropdownEventManager");
SC_FIELD(ArrowsWrap, DropdownArrows, "System.Boolean _wrapAround", bool);
SC_CLASS(Slider, "Sons.UiElements", "SonsSlider");
SC_FIELD(SliderStep, Slider, "System.Single _stepSize", float);
SC_CLASS(SliderReadout, "Sons.Gui.Options", "LinkSliderToText");
SC_FIELD(ReadoutText, SliderReadout, "TMPro.TMP_Text _text", Obj*);
SC_CLASS(SliderArrows, "Sons.Gui", "SliderEventManager");
SC_FIELD(ArrowSpeed, SliderArrows, "System.Single _globalMultiplier", float);

// ---- Words

constexpr Text kOff{"Off", "Выкл."}, kOn{"On", "Вкл."};

// The quality presets by themselves, and in brackets behind another word.
constexpr Text kPresets[] = {{"Low", "Низкий"}, {"Medium", "Средний"}, {"High", "Высокий"}, {"Ultra", "Ультра"}};
constexpr Text kPresetsSmall[] = {{"low", "низкий"}, {"medium", "средний"}, {"high", "высокий"}, {"ultra", "ультра"}};

// The names of a choice as the ini spells them, for the player.
std::string ValueText(const char* name) {
    struct Word {
        const char* name;
        Text text;
    };
    static constexpr Word kWords[] = {
        {"off", kOff}, {"on", kOn},
        {"auto", {"As in the game", "Как в игре"}},  // the language
        {"none", {"None", "Нет"}},
        {"low", {"Low", "Низко"}}, {"medium", {"Medium", "Средне"}}, {"high", {"High", "Высоко"}},
        {"soft", {"Soft", "Мягко"}}, {"normal", {"Normal", "Обычно"}}, {"strong", {"Strong", "Сильно"}},
        {"weak", {"Weak", "Слабо"}}, {"full", {"Full", "Полностью"}}, {"half", {"Half", "Наполовину"}},
        {"few", {"Few", "Мало"}}, {"some", {"Some", "Немного"}}, {"many", {"Many", "Много"}},
        {"small", {"Small", "Мелко"}}, {"large", {"Large", "Крупно"}}, {"huge", {"Huge", "Очень крупно"}},
        {"slow", {"Slow", "Медленно"}}, {"fast", {"Fast", "Быстро"}},
        {"game", {"As in the game", "Как в игре"}}, {"less", {"Less", "Меньше"}}, {"minimum", {"Minimum", "Минимум"}},
        {"short", {"Short", "Коротко"}}, {"long", {"Long", "Долго"}},
        {"cross", {"Cross", "Крестик"}}, {"house", {"House", "Домик"}},
        {"heart", {"Heart", "Сердечко"}}, {"flag", {"Flag", "Флажок"}},
        {"en", {"English", "English"}}, {"ru", {"Русский", "Русский"}},
    };
    for (const Word& w : kWords)
        if (std::strcmp(w.name, name) == 0) return settings::Say(w.text);
    std::string out = name;
    std::replace(out.begin(), out.end(), '_', ' ');
    return out;
}

std::string SectionText(const char* section) {
    struct Word {
        const char* name;
        Text text;
    };
    static constexpr Word kWords[] = {
        {"sound", {"Sound", "Звук"}},
        {"light", {"Light and weather", "Свет и погода"}},
        {"particles", {"Particles", "Частицы"}},
        {"world", {"World", "Мир"}},
        {"building", {"Building", "Строительство"}},
        {"interface", {"Interface", "Интерфейс"}},
        {"speed", {"Performance", "Производительность"}},
        {"cinema", {"Camera and video", "Камера и видео"}},
    };
    for (const Word& w : kWords)
        if (std::strcmp(w.name, section) == 0) return settings::Say(w.text);
    return section;
}

// What the feature does right now: a few words beside its name.
Text StateWords(runner::State state) {
    switch (state) {
        case runner::State::kOff: return {"", ""};
        case runner::State::kYields: return {"left to another mod", "оставлено другому моду"};
        case runner::State::kNotHost: return {"only the host can", "может только хост"};
        case runner::State::kUnavailable: return {"not in this version of the game", "нет в этой версии игры"};
        case runner::State::kWaiting: return {"starts in the world", "включится в мире"};
        case runner::State::kRunning: return {"works", "работает"};
        case runner::State::kResting: return {"had an error, will try again", "была ошибка, попробует снова"};
        case runner::State::kFailed: return {"stopped after an error", "остановлено после ошибки"};
    }
    return {"", ""};
}

std::string Small(const std::string& text) {
    return text.empty() ? "" : "  <size=65%><color=#9A9A9A>" + text + "</color></size>";
}
// Texts from outside must not be read as tags.
std::string Plain(std::string text) {
    std::replace(text.begin(), text.end(), '<', '(');
    std::replace(text.begin(), text.end(), '>', ')');
    return text;
}

std::string NumberText(double value, double step) {
    const int digits = step >= 0.999 ? 0 : step >= 0.0999 ? 1 : step >= 0.00999 ? 2 : 3;
    char text[32];
    std::snprintf(text, sizeof(text), "%.*f", digits, value);
    return text;
}

// ---- The page

constexpr const char* kSelf = "settings_page";
constexpr const char* kTitle = "SOTF-COMPLETE";

class SettingsPage final : public Feature {
public:
    SettingsPage()
        : Feature({.id = kSelf,
                   .section = "interface",
                   .kind = Kind::kLocal,
                   .mode = Mode::kOn,
                   .title = {"Settings page in the game", "Страница настроек в игре"},
                   .help = {"The mod's own page in the game's options. Without it the mod is set up in this file",
                            "Страница мода в настройках игры. Без неё мод настраивается в файле"},
                   .inMenu = true,
                   .always = true,
                   .evenWhenOff = true,
                   .bindings = &sc_bindings,
                   .needs = {ui::Ready}}) {}

    bool Resolve(std::string*) override {
        self_ = this;
        // The game's button resets every setting of the game. On the mod's
        // page it has to mean the mod's, and the question before it is the
        // game's own.
        std::string why;
        if (ResetConfirmed && !reset_.Placed() &&
            !reset_.Place(ResetConfirmed, &OnResetConfirmed, "nothing shows that the question was answered with yes", &why))
            LOGW("%s: the reset button stays off on the mod's page: %s", kSelf, why.c_str());
        return true;
    }

    void Tick(const Frame& frame) override {
        // In a world there is nothing to do until the pause menu opens.
        if (frame.InWorld() && !frame.paused) {
            if (std::exchange(wasPaused_, false)) settings::Save();
            return;
        }
        if (attached_ && !unity::Alive(manager_.Get())) Forget();  // its scene is gone
        if (!attached_) {
            if (Obj* manager = FindManager(frame)) Attach(manager);
            wasPaused_ = frame.paused;
            if (!attached_) return;
        }
        wasPaused_ = frame.paused;
        const bool open = unity::IsActive(page_.Get());
        if (open != open_) {
            open_ = open;
            if (!open) settings::Save();  // who closes the options may close the game next
            unity::SetActive(help_.Get(), open);
            if (!reset_.Placed()) ui::SetInteractable(ResetButton.Get(manager_.Get()), !open);
            nextLook_ = 0;
        }
        if (next_ < wanted_.size()) Continue();
        if (!open) return;
        ReadRows();
        if (frame.now < nextLook_ && frame.now > nextLook_ - 1) return;
        nextLook_ = frame.now + 0.2;
        ui::FollowGameLanguage(frame.now);
        Refresh();
    }

    void Reset() override {
        if (attached_ && unity::Alive(manager_.Get())) Detach();
        Forget();
    }

private:
    // What a row stands for.
    struct Entry {
        enum Kind { kGeneral, kSection, kMode, kOption } kind = kGeneral;
        Feature* feature = nullptr;
        OptionBase* option = nullptr;
        bool operator==(const Entry&) const = default;
        bool Slides() const {
            return option && (option->Type() == OptionType::kInt || option->Type() == OptionType::kFloat);
        }
    };
    struct Row {
        Entry entry;
        bool used = false, slides = false;
        ManagedRef root, transform, widget, label, readout;
        int shown = -1;           // index of a dropdown, step of a slider
        float raw = 0;            // where the slider was on the last tick
        bool moving = false;
        std::string labelText, readoutText;
        std::vector<std::string> choices;
        const char* language = nullptr;  // of the choices
    };

    // ---- Finding the options

    // The class itself: the setup of a custom game derives from it.
    static bool IsOptions(Obj* object) {
        return unity::Alive(object) && Il2CppApi::Get().ClassOf(object) == Manager.Get();
    }

    Obj* FindManager(const Frame& frame) {
        if (frame.InWorld()) {
            if (wasPaused_) return nullptr;  // looked when the menu opened
            Obj* menu = PauseMenuNow.Get();
            if (!unity::Alive(menu)) return nullptr;
            for (Obj* part : unity::ListItems(PauseMenuOptions.Get(menu))) {
                Obj* found = unity::Alive(part) ? unity::GetComponentInChildren(part, Manager, true) : nullptr;
                if (IsOptions(found)) return found;
            }
            LOGW("%s: the pause menu has no options to add a page to", kSelf);
            return nullptr;
        }
        // The options of the main menu are a scene of their own. It is looked
        // through at once when it appears, and now and then after that.
        const int32_t scene = ui::ActiveScene();
        if (scene != scene_) {
            scene_ = scene;
            looks_ = 0;
            nextSearch_ = frame.now;
        }
        if (frame.place != Place::kMenu || frame.now < nextSearch_) return nullptr;
        nextSearch_ = frame.now + (++looks_ < 10 ? 0.1 : 2.0);
        for (Obj* found : ui::OnCanvases(Manager))
            if (IsOptions(found)) return found;
        return nullptr;
    }

    // ---- Making the page

    void Attach(Obj* manager) {
        manager_.Set(manager);
        attached_ = true;
        const char* missing = Build(manager);
        if (!missing) {
            LOGI("%s: added to the options, %zu features in %zu sections", kSelf, CountFeatures(), sections_.size());
            return;
        }
        LOGW("%s: the options are built in another way than expected (%s); the page is left out here", kSelf, missing);
        Detach();
        // The manager stays known, so that nobody tries again on every tick.
    }

    // nullptr when all is well, else what was not found.
    const char* Build(Obj* manager) {
        Obj* pages = Pages.Get(manager);
        const auto list = unity::ListItems(pages);
        Obj* source = nullptr;
        Obj* lastTab = nullptr;
        for (Obj* page : list) {
            if (!unity::Alive(page) || GraphicsPage.Is(page)) continue;
            if (!source || DisplayPage.Is(page)) source = page;
        }
        for (Obj* page : list)
            if (unity::Alive(page) && unity::Alive(PageTab.Get(page))) lastTab = PageTab.Get(page);
        if (!source || !lastTab) return "no page to copy";

        // The page.
        Obj* sourcePanel = PagePanel.Get(source);
        if (!unity::Alive(sourcePanel)) sourcePanel = unity::GameObjectOf(source);
        Obj* page = nursery_.Clone(sourcePanel, unity::Parent(unity::TransformOf(sourcePanel)));
        if (!page) return "the page cannot be copied";
        page_.Set(page);
        unity::SetName(page, "SotfCompletePanel");
        Obj* gui = unity::GetComponent(page, Page);
        if (!gui) return "the copied page";
        gui_.Set(gui);
        ui::ListClear(PageOptions.Get(gui));
        ui::ListClear(PagePointed.Get(gui));
        PageTooltip.Set(gui, nullptr);  // the mod has its own help line
        PageLast.Set(gui, nullptr);
        PagePanel.Set(gui, page);
        if (const char* missing = BuildContent(page)) return missing;

        // The tab.
        Obj* tab = nursery_.Clone(unity::GameObjectOf(lastTab), unity::Parent(unity::TransformOf(lastTab)));
        if (!tab) return "the tab cannot be copied";
        tab_.Set(tab);
        unity::SetName(tab, "SotfCompleteTitle");
        Obj* button = unity::GetComponentInChildren(tab, Button, true);
        Obj* words = unity::GetComponentInChildren(tab, LinkText, true);
        if (!button || !words) return "the parts of a tab";
        if (!ui::SetClickArgument(button, gui)) return "the click of a tab";
        PutLinkText(words, Il2CppApi::Get().NewString(kTitle));
        if (Obj* size = unity::GetComponent(tab, LayoutElement)) PreferWidth(size, 300);
        ui::SetSiblingIndex(unity::TransformOf(tab), ui::SiblingIndex(unity::TransformOf(lastTab)) + 1);
        ui::SetInteractable(button, true);
        PageTab.Set(gui, button);
        PageLabel.Set(gui, unity::GetComponentInChildren(tab, ui::TextClass(), true));

        // The help line, a copy of the game's.
        if (Obj* tooltip = PageTooltip.Get(source); unity::Alive(tooltip)) {
            Obj* help = nursery_.Clone(unity::GameObjectOf(tooltip), unity::Parent(unity::TransformOf(tooltip)));
            help_.Set(help);
            if (help) {
                // The game fades its line in and out; this one is simply there.
                const float backAlpha = TooltipBackAlpha.Get(tooltip);
                ui::DestroyNow(unity::GetComponentInChildren(help, Tooltip, true));
                Obj* text = unity::GetComponentInChildren(help, ui::TextClass(), true);
                helpText_.Set(text);
                Color color = ui::TextColor(text);
                color.a = 1;
                ui::SetTextColor(text, color);
                if (Obj* back = unity::GetComponent(help, ui::ImageClass())) {
                    color = ui::GraphicColor(back);
                    color.a = backAlpha > 0 ? backAlpha : 0.235f;
                    ui::SetGraphicColor(back, color);
                }
            }
        }

        FindSections();
        section_ = std::min(section_, sections_.empty() ? size_t{0} : sections_.size() - 1);
        Rebuild();
        while (next_ < wanted_.size() && next_ < general_) Continue();
        if (rows_.empty()) return "no row was made";
        Obj* first = unity::GameObjectOf(rows_.front().widget.Get());
        PageFirst.Set(gui, first);
        if (Obj* pad = unity::GetComponent(page, GamepadHelper)) {
            GamepadWhiteList.Set(pad, false);
            GamepadStartsAt(pad, first);
        }
        ui::ListAdd(pages, gui, Page.Get());
        unity::SetActive(tab, true);
        return nullptr;
    }

    // Empties the scroll view, keeps one row of each kind as a pattern and
    // leaves two blocks: the mod as a whole, and the chosen section.
    const char* BuildContent(Obj* page) {
        Obj* content = ScrollContent.Get(unity::GetComponentInChildren(page, ScrollRect, true));
        if (!unity::Alive(content)) return "the scroll view";
        Obj* dropdown = unity::GetComponentInChildren(content, Dropdown, true);
        Obj* slider = unity::GetComponentInChildren(content, Slider, true);
        if (!dropdown || !slider) return "a row with a dropdown and one with a slider";
        // row / DropdownPanel / Dropdown
        Obj* dropdownRow = unity::Parent(unity::Parent(unity::TransformOf(dropdown)));
        Obj* sliderRow = unity::Parent(unity::Parent(unity::TransformOf(slider)));
        Obj* rows = unity::Parent(dropdownRow);
        // Content / group / subgroup / {heading, rows}
        Obj* subgroup = unity::Parent(rows);
        Obj* group = unity::Parent(subgroup);
        if (!group || unity::Parent(group) != content) return "the order of groups and rows";

        ui::DestroyNow(unity::GameObjectOf(DropdownPopup.Get(dropdown)));  // it never opens; forty of them cost
        if (Obj* arrows = unity::GetComponent(dropdown, DropdownArrows)) ArrowsWrap.Set(arrows, false);
        if (Obj* readout = unity::GetComponentInChildren(sliderRow, SliderReadout, true))
            unity::SetEnabled(readout, false);  // the mod writes the number itself
        SliderStep.Set(slider, 1);
        dropdownPattern_.Set(unity::GameObjectOf(dropdownRow));
        sliderPattern_.Set(unity::GameObjectOf(sliderRow));
        nursery_.Store(dropdownPattern_.Get());
        nursery_.Store(sliderPattern_.Get());
        const auto keepOnly = [](Obj* parent, Obj* child) {
            for (int32_t i = unity::ChildCount(parent) - 1; i >= 0; --i)
                if (Obj* c = unity::Child(parent, i); c != child) ui::DestroyNow(unity::GameObjectOf(c));
        };
        keepOnly(rows, nullptr);
        keepOnly(group, subgroup);
        keepOnly(content, group);

        Obj* second = nursery_.Clone(unity::GameObjectOf(group), content);
        if (!second) return "a group cannot be copied";
        const int32_t at = ui::SiblingIndex(rows);
        for (int i = 0; i < 2; ++i) {
            Obj* block = i == 0 ? group : unity::TransformOf(second);
            Obj* inner = unity::Child(block, 0);
            blocks_[i].Set(unity::Child(inner, at));
            headings_[i].Set(unity::GetComponentInChildren(inner, ui::TextClass(), true));
            headingTexts_[i].clear();
            unity::SetActive(unity::GameObjectOf(block), true);
            unity::SetActive(unity::GameObjectOf(inner), true);
        }
        return blocks_[0] && blocks_[1] && headings_[0] ? nullptr : "the blocks of the page";
    }

    void Detach() {
        Obj* manager = manager_.Get();
        Obj* gui = gui_.Get();
        if (gui) {
            Obj* pages = Pages.Get(manager);
            ui::ListRemove(pages, gui);
            const auto left = unity::ListItems(pages);
            if (OpenPage.Get(manager) == gui && !left.empty()) ShowPage(manager, left[0]);
        }
        if (open_ && !reset_.Placed()) ui::SetInteractable(ResetButton.Get(manager), true);
        for (ManagedRef* part : {&tab_, &help_, &page_}) {
            if (unity::Alive(part->Get())) unity::Destroy(part->Get());
            part->Reset();
        }
        ForgetParts();
    }

    void ForgetParts() {
        nursery_.Destroy();
        for (ManagedRef* part : {&page_, &gui_, &tab_, &help_, &helpText_, &dropdownPattern_, &sliderPattern_,
                                 &blocks_[0], &blocks_[1], &headings_[0], &headings_[1]})
            part->Reset();
        rows_.clear();
        wanted_.clear();
        next_ = general_ = 0;
        open_ = false;
        helpShown_.clear();
        headingTexts_[0].clear(), headingTexts_[1].clear();
    }
    void Forget() {
        ForgetParts();
        manager_.Reset();
        attached_ = false;
        wasPaused_ = false;
        looks_ = 0;
        nextSearch_ = 0;
    }

    // ---- What is on it

    static bool Shown(const Feature& f) {
        return !f.Info().hidden && !f.Info().fixed && std::strcmp(f.Id(), kSelf) != 0;
    }
    static size_t CountFeatures() {
        return static_cast<size_t>(std::count_if(All().begin(), All().end(), [](Feature* f) { return Shown(*f); }));
    }
    void FindSections() {
        sections_.clear();
        for (const Feature* f : All())
            if (Shown(*f) && std::none_of(sections_.begin(), sections_.end(),
                                          [&](const char* s) { return std::strcmp(s, f->Section()) == 0; }))
                sections_.push_back(f->Section());
    }

    // Lists the rows the page should have. Rows that stay are kept; the others
    // are put away now and the new ones follow, a few per frame.
    void Rebuild() {
        settings::General& general = settings::Get();
        wanted_.clear();
        for (OptionBase* o : {static_cast<OptionBase*>(&general.enabled), static_cast<OptionBase*>(&general.quality),
                              static_cast<OptionBase*>(&general.language)})
            wanted_.push_back({Entry::kGeneral, nullptr, o});
        if (!sections_.empty()) wanted_.push_back({Entry::kSection});
        general_ = wanted_.size();
        for (Feature* f : All()) {
            if (sections_.empty() || !Shown(*f) || std::strcmp(f->Section(), sections_[section_]) != 0) continue;
            wanted_.push_back({Entry::kMode, f, nullptr});
            // The options of what is off would only be in the way.
            if (settings::ModeOf(*f) == Mode::kOff) continue;
            for (OptionBase* o : f->Options()) wanted_.push_back({Entry::kOption, f, o});
        }
        for (Row& row : rows_) {
            if (!row.used || std::find(wanted_.begin(), wanted_.end(), row.entry) != wanted_.end()) continue;
            row.used = false;
            unity::SetActive(row.root.Get(), false);
        }
        next_ = 0;
    }

    // Puts the next rows in place: many when they only have to be found again,
    // two when they have to be made.
    void Continue() {
        for (int made = 0, seen = 0; next_ < wanted_.size() && made < 2 && seen < 12; ++next_, ++seen) {
            const Entry& entry = wanted_[next_];
            const size_t block = next_ < general_ ? 0 : 1;
            const auto index = static_cast<int32_t>(block ? next_ - general_ : next_);
            Row* row = nullptr;
            for (Row& r : rows_)
                if (r.used && r.entry == entry) row = &r;
            if (!row) {
                ++made;
                for (Row& r : rows_)
                    if (!r.used && r.slides == entry.Slides() && block == 1) row = &r;
                if (!row) row = Make(entry.Slides(), blocks_[block].Get());
                if (!row) continue;
                row->entry = entry;
                row->used = true;
                Dress(*row);
                unity::SetActive(row->root.Get(), true);
            }
            if (ui::SiblingIndex(row->transform.Get()) != index) ui::SetSiblingIndex(row->transform.Get(), index);
        }
    }

    Row* Make(bool slides, Obj* block) {
        Obj* made = nursery_.Clone(slides ? sliderPattern_.Get() : dropdownPattern_.Get(), block);
        if (!made) return nullptr;
        Row row;
        row.slides = slides;
        row.root.Set(made);
        row.transform.Set(unity::TransformOf(made));
        Obj* widget = unity::GetComponentInChildren(made, slides ? static_cast<const ClassRef&>(Slider) : Dropdown, true);
        row.widget.Set(widget);
        // The first text of a row is its name.
        row.label.Set(unity::GetComponentInChildren(made, ui::TextClass(), true));
        if (slides) row.readout.Set(ReadoutText.Get(unity::GetComponentInChildren(made, SliderReadout, true)));
        if (!widget || !row.label) {
            unity::Destroy(made);
            return nullptr;
        }
        rows_.push_back(std::move(row));
        return &rows_.back();
    }

    // Gives a row the range or the choices of its entry.
    void Dress(Row& row) {
        row.labelText.clear();
        row.readoutText.clear();
        row.language = settings::Say(kOn);
        unity::SetName(row.root.Get(), RowName(row.entry).c_str());
        Obj* widget = row.widget.Get();
        if (row.slides) {
            const int steps = Steps(*row.entry.option);
            row.shown = ValueNow(row.entry);
            ui::SetSlider(widget, 0, static_cast<float>(steps), static_cast<float>(row.shown));
            row.raw = static_cast<float>(row.shown);
            row.moving = false;
            // The game sets this to the length of the slider, so that holding
            // an arrow takes as long for every one.
            if (Obj* arrows = unity::GetComponent(widget, SliderArrows)) ArrowSpeed.Set(arrows, static_cast<float>(steps));
        } else {
            row.shown = ValueNow(row.entry);
            row.choices = ChoicesOf(row.entry);
            ui::SetChoices(widget, row.choices, row.shown);
            if (Obj* arrows = unity::GetComponent(widget, DropdownArrows))
                ArrowsWrap.Set(arrows, row.entry.kind == Entry::kSection);
        }
        Label(row);
    }

    static std::string RowName(const Entry& entry) {
        std::string name = "SotfComplete ";
        if (entry.feature) name += entry.feature->Id();
        if (entry.option) name += std::string(entry.feature ? "." : "") + entry.option->Key();
        if (entry.kind == Entry::kSection) name += "section";
        return name;
    }

    std::vector<std::string> ChoicesOf(const Entry& entry) const {
        std::vector<std::string> out;
        if (entry.kind == Entry::kMode) return {settings::Say(kOff), settings::Say(kOn)};
        if (IsPreset(entry)) return PresetChoices();
        if (entry.kind == Entry::kSection) {
            for (const char* s : sections_) out.push_back(SectionText(s));
            return out;
        }
        switch (entry.option->Type()) {
            case OptionType::kBool: return {settings::Say(kOff), settings::Say(kOn)};
            case OptionType::kChoice:
                for (const char* n : static_cast<const Choice*>(entry.option)->Names()) out.push_back(ValueText(n));
                return out;
            default:  // a text can only be changed in the file
                return {entry.option->Get().empty() ? "-" : Plain(entry.option->Get())};
        }
    }

    static int Steps(const OptionBase& o) {
        const double step = o.Step() > 0 ? o.Step() : 1;
        return std::max(1, static_cast<int>(std::lround((o.Max() - o.Min()) / step)));
    }

    static bool IsPreset(const Entry& entry) { return entry.option == &settings::Get().quality; }
    // "Auto (high)", the four presets, and "Your own (high)" for as long as
    // something differs from the preset.
    static std::vector<std::string> PresetChoices() {
        const auto with = [](Text word, Tier tier) {
            return std::string(settings::Say(word)) + " (" + settings::Say(kPresetsSmall[static_cast<int>(tier)]) + ")";
        };
        std::vector<std::string> out{with({"Auto", "Авто"}, quality::Automatic())};
        for (const Text& t : kPresets) out.push_back(settings::Say(t));
        if (settings::OwnValues()) out.push_back(with({"Your own", "Свой"}, settings::Preset()));
        return out;
    }
    static constexpr int kOwnPreset = 5;

    // The position a row should show.
    int ValueNow(const Entry& entry) const {
        if (entry.kind == Entry::kSection) return static_cast<int>(section_);
        if (entry.kind == Entry::kMode) return settings::ModeOf(*entry.feature) == Mode::kOff ? 0 : 1;
        if (IsPreset(entry) && settings::OwnValues()) return kOwnPreset;
        const OptionBase& o = *entry.option;
        if (entry.Slides())
            return static_cast<int>(std::lround((o.Number() - o.Min()) / (o.Step() > 0 ? o.Step() : 1)));
        return static_cast<int>(o.Number());
    }

    // ---- What the player does

    void ReadRows() {
        for (Row& row : rows_) {
            Obj* widget = row.used ? row.widget.Get() : nullptr;
            if (!widget) continue;
            const int now = row.slides ? SliderStepOf(row, widget) : ui::ChoiceOf(widget);
            if (now == row.shown) continue;
            row.shown = now;
            Take(row.entry, now);
            Label(row);
            if (row.entry.kind == Entry::kMode || row.entry.kind == Entry::kSection) {
                Rebuild();
                return;  // rows_ is as it was, wanted_ is not
            }
        }
    }

    // The step a slider is at. The arrows start slowly, as in the game; so that
    // a short click does something, the first movement is always a whole step.
    static int SliderStepOf(Row& row, Obj* widget) {
        const float raw = ui::SliderValue(widget);
        const float moved = raw - row.raw;
        row.raw = raw;
        const bool started = !row.moving;
        row.moving = std::fabs(moved) > 1e-4f;
        const int now = static_cast<int>(std::lround(raw));
        if (!row.moving || !started || now != row.shown) return now;
        const int next = std::clamp(now + (moved > 0 ? 1 : -1), 0, Steps(*row.entry.option));
        row.raw = static_cast<float>(next);
        ui::SetSlider(widget, 0, static_cast<float>(Steps(*row.entry.option)), row.raw);
        return next;
    }

    void Take(const Entry& entry, int value) {
        if (entry.kind == Entry::kSection) {
            section_ = std::min(static_cast<size_t>(std::max(value, 0)), sections_.size() - 1);
            return;
        }
        if (entry.kind == Entry::kMode) {
            settings::SetMode(*entry.feature, value > 0 ? Mode::kOn : Mode::kOff);
            return;
        }
        if (IsPreset(entry)) {
            if (value < kOwnPreset) settings::ChoosePreset(value);
            return;
        }
        OptionBase& o = *entry.option;
        if (o.Type() == OptionType::kText) return;
        settings::SetOption(o, entry.Slides() ? o.Min() + value * (o.Step() > 0 ? o.Step() : 1) : value);
    }

    void ResetSettings() {
        LOGI("%s: every setting of the mod goes back to its default", kSelf);
        for (OptionBase* o : settings::Get().Options()) settings::SetOption(*o, o->Default());
        for (Feature* f : All())
            if (Shown(*f)) settings::ResetToDefaults(*f);
        Rebuild();
        nextLook_ = 0;
    }

    static void OnResetConfirmed(Obj* manager, const void* method) {
        SettingsPage* page = self_;
        if (page && page->attached_ && page->open_ && manager == page->manager_.Get()) {
            const GuardResult r = Guarded([&] { page->ResetSettings(); });
            if (!r) LOGE("%s: reset: %s", kSelf, r.what.c_str());
            return;
        }
        page->reset_.Original()(manager, method);
    }

    // ---- What the player sees

    void Label(Row& row) {
        const Entry& e = row.entry;
        std::string text;
        if (e.kind == Entry::kSection) {
            text = settings::Say({"Section", "Раздел"});
        } else if (e.kind == Entry::kGeneral) {
            const settings::General& g = settings::Get();
            text = settings::Say(e.option == &g.enabled   ? Text{"The whole mod", "Весь мод"}
                                 : e.option == &g.quality ? Text{"Quality preset", "Пресет качества"}
                                                          : Text{"Language of this page", "Язык этой страницы"});
        } else if (e.kind == Entry::kMode) {
            text = settings::Say(e.feature->Info().title);
            text += Small(settings::Say(StateWords(runner::StatusOf(*e.feature).state)));
        } else {
            text = std::string("<color=#9A9A9A>    ") + settings::Say(e.option->Title()) + "</color>";
        }
        ui::SetTextIfChanged(row.label.Get(), &row.labelText, text);
        if (row.slides) {
            const OptionBase& o = *e.option;
            ui::SetTextIfChanged(row.readout.Get(), &row.readoutText, NumberText(o.Number(), o.Step()));
        }
    }

    // Five times a second while the page is open.
    void Refresh() {
        bool rebuild = false;
        const char* language = settings::Say(kOn);
        for (Row& row : rows_) {
            if (!row.used) continue;
            if (row.language != language || (IsPreset(row.entry) && row.choices != PresetChoices())) Dress(row);
            const int now = ValueNow(row.entry);
            if (now != row.shown) {  // changed in the file, by a reset or by the game
                row.shown = now;
                if (row.slides) {
                    row.raw = static_cast<float>(now);
                    ui::SetSlider(row.widget.Get(), 0, static_cast<float>(Steps(*row.entry.option)), row.raw);
                } else {
                    ui::SetChoice(row.widget.Get(), now);
                }
                rebuild = rebuild || row.entry.kind == Entry::kMode;
            }
            Label(row);
        }
        if (rebuild) Rebuild();
        ui::SetTextIfChanged(headings_[0].Get(), &headingTexts_[0], std::string(kTitle) + " " SC_VERSION + SavingTrouble());
        if (!sections_.empty())
            ui::SetTextIfChanged(headings_[1].Get(), &headingTexts_[1], SectionText(sections_[section_]));
        ui::SetTextIfChanged(helpText_.Get(), &helpShown_, Help(PointedRow()));
    }

    // Beside the heading, where it stays while the player goes on changing rows.
    static std::string SavingTrouble() {
        const char* what = nullptr;
        switch (settings::LastSaving()) {
            case settings::Saving::kFine: return "";
            case settings::Saving::kProtected:
                what = settings::Say({"settings cannot be saved: the game folder is write-protected",
                                      "настройки не сохраняются: папка игры защищена от записи"});
                break;
            case settings::Saving::kFailed:
                what = settings::Say({"settings cannot be saved, the mod's log says why",
                                      "настройки не сохраняются, причина в логе мода"});
                break;
        }
        return std::string("  <size=65%><color=#D9A441>") + what + "</color></size>";
    }

    // The row under the mouse, or the one the controller has selected. The
    // page's own script lists both for its tooltip.
    const Row* PointedRow() const {
        for (Obj* object : unity::ListItems(PagePointed.Get(gui_.Get()))) {
            Obj* at = unity::Alive(object) ? unity::TransformOf(object) : nullptr;
            for (int up = 0; at && up < 5; ++up, at = unity::Parent(at))
                for (const Row& row : rows_)
                    if (row.used && row.transform.Get() == at) return &row;
        }
        return nullptr;
    }

    std::string Help(const Row* row) const {
        if (!row) return Summary();
        const Entry& e = row->entry;
        const settings::General& g = settings::Get();
        if (e.kind == Entry::kSection)
            return settings::Say({"Which features are listed below", "Какие улучшения показаны ниже"});
        if (e.kind == Entry::kGeneral) {
            if (e.option == &g.enabled)
                return settings::Say({"Off: the game as it is without the mod, at once and without a restart",
                                      "Выкл.: игра как без мода, сразу и без перезапуска"});
            if (e.option == &g.quality) return PresetHelp();
            return settings::Say({"The language of this page and of the hints", "Язык этой страницы и подсказок"});
        }
        if (e.kind == Entry::kOption) {
            const OptionBase& o = *e.option;
            std::string text = settings::Sentence(settings::Say(o.Title())) + " ";
            if (o.Type() == OptionType::kText)
                return text + settings::Say({"Changed in sotf-complete.ini", "Меняется в файле sotf-complete.ini"});
            const std::string usual = e.Slides() ? NumberText(std::atof(o.Default().c_str()), o.Step())
                                                 : ValueText(o.Default().c_str());
            return text + settings::Say(o.Varies() ? Text{"With this preset: ", "С этим пресетом: "}
                                                   : Text{"Usually: ", "Обычно: "}) + usual;
        }
        const FeatureInfo& info = e.feature->Info();
        std::string text = settings::Sentence(settings::Say(info.help));
        const runner::Status status = runner::StatusOf(*e.feature);
        char cost[48] = "";
        switch (status.state) {
            case runner::State::kYields:
                text += std::string(" ") + settings::Say({"Left to ", "Оставлено моду "}) +
                        settings::YieldNames(*e.feature, settings::Say({"or", "или"})) +
                        settings::Say({". Write always in sotf-complete.ini to have it from this mod",
                                       ". Чтобы это делал наш мод, впишите always в sotf-complete.ini"}) + ".";
                break;
            case runner::State::kUnavailable:
            case runner::State::kResting:
            case runner::State::kFailed:
                text += " (" + Plain(status.reason) + ")";
                break;
            case runner::State::kRunning:
                std::snprintf(cost, sizeof(cost), " %.2f %s", status.averageMs,
                              settings::Say({"ms per frame", "мс на кадр"}));
                text += cost;
                break;
            default:
                break;
        }
        if (info.GoesByPreset()) {
            text += std::string(" ") + settings::Say({"In the presets: ", "В пресетах: "});
            for (int i = static_cast<int>(info.from); i <= static_cast<int>(info.upTo); ++i)
                text += std::string(i > static_cast<int>(info.from) ? ", " : "") + settings::Say(kPresetsSmall[i]);
            text += ".";
        }
        if (info.kind == Kind::kHost)
            text += std::string(" ") + settings::Say({"In co-op it is up to the host.", "В кооперативе решает хост."});
        return text;
    }

    // What the computer is made of, and what that means for the preset.
    static std::string PresetHelp() {
        if (settings::OwnValues())
            return settings::Say({"Something below differs from the preset. Choosing a preset puts it back",
                                  "Ниже есть отличия от пресета. Выбор пресета их уберёт"});
        const hardware::Computer& computer = quality::Machine();
        if (computer.card.empty())
            return settings::Say({"Auto picks the preset by the frame rate", "Авто подбирает пресет по частоте кадров"});
        char text[256];
        std::snprintf(text, sizeof(text),
                      settings::Say({"Auto picks the preset for this computer: %s with %d GB, %s, %d GB of memory",
                                     "Авто подбирает пресет под этот компьютер: %s %d ГБ, %s, память %d ГБ"}),
                      hardware::ShortName(computer.card).c_str(), hardware::Gigabytes(computer.cardMemory),
                      hardware::ShortName(computer.processor).c_str(), hardware::Gigabytes(computer.memory));
        return Plain(text);
    }

    static std::string Summary() {
        int works = 0, all = 0;
        for (const Feature* f : All()) {
            if (!Shown(*f)) continue;
            ++all;
            const runner::State state = runner::StatusOf(*f).state;
            works += state == runner::State::kRunning || state == runner::State::kWaiting;
        }
        char text[160];
        std::snprintf(text, sizeof(text),
                      settings::Say({"%d of %d features are on, %.2f ms per frame", "Включено %d из %d, %.2f мс на кадр"}),
                      works, all, runner::TotalMs());
        std::string out = text;
        if (compat::SotfDlssgLoaded())
            out += settings::Say({". Frame generation of sotf-dlssg is on the Graphics page",
                                  ". Генерация кадров sotf-dlssg на странице «Графика»"});
        return out;
    }

    static inline SettingsPage* self_ = nullptr;
    events::Hook<void(Obj*)> reset_;

    bool attached_ = false, open_ = false, wasPaused_ = false;
    int32_t scene_ = -1;
    int looks_ = 0;
    double nextSearch_ = 0, nextLook_ = 0;
    ui::Nursery nursery_;
    ManagedRef manager_, page_, gui_, tab_, help_, helpText_, dropdownPattern_, sliderPattern_;
    ManagedRef blocks_[2], headings_[2];
    std::string headingTexts_[2], helpShown_;
    std::vector<const char*> sections_;
    size_t section_ = 0;
    std::vector<Entry> wanted_;
    size_t next_ = 0, general_ = 0;  // the next one to place; how many belong to the first block
    std::vector<Row> rows_;
};

SC_FEATURE(SettingsPage);

}  // namespace
}  // namespace sc
