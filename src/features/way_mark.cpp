// The way back: a key marks the place where one stands on the map of the GPS.
//
// A mark is one of the game's own locators, as they hang on a planted stick or
// a hang glider, made here and shown by the game's map: at its edge, too, when
// the place is farther away. A locator on its own is known to nobody else; the
// game only shares those that are items, and this one is none.
//
// The game's save knows nothing of them. They are in marks.txt in the mod's
// folder, each with the id the game gives a world, so every world has its own:
// the setting "UID" of the save. A guest's own is a new one every time; they
// have the id of the co-op game, which stays the same for the host's world.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <optional>
#include <sstream>

#include "feature.h"
#include "handy_keys.h"
#include "host.h"
#include "ini.h"

namespace sc {
std::wstring& MarksFolderForTest() {
    static std::wstring folder;
    return folder;
}

namespace {

SC_BINDINGS("way_mark");
SC_CLASS(Locator, "Sons.Gameplay.GPS", "GPSLocator");
SC_FIELD(ActiveLocators, Locator, "static System.Collections.Generic.List<Sons.Gameplay.GPS.GPSLocator> _activeLocators", Obj*);
SC_FIELD(Icons, Locator, "Sons.Gameplay.GPS.GPSLocatorIcons _locatorIcons", Obj*);
SC_FIELD(Style, Locator, "Sons.Gameplay.GPS.GPSLocator.Style _uiStyle", int32_t);
SC_FIELD(IconScale, Locator, "System.Single _iconScale", float);
SC_FIELD(IconId, Locator, "System.Int32 _currentLocatorIconId", int32_t);
SC_FIELD(Pulses, Locator, "System.Boolean _pulseIcon", bool);
SC_FIELD(StaysAtEdge, Locator, "System.Boolean _constrainToScreen", bool);
SC_FIELD(RecordsWay, Locator, "System.Boolean _recordMovementHistory", bool);
SC_FIELD(Beeps, Locator, "System.Boolean _shouldBeepWhenInRange", bool);
SC_FIELD(OnlyAbove, Locator, "System.Boolean _disableBelowTerrain", bool);
SC_FIELD(HasRange, Locator, "System.Boolean _hasMaxVisualRange", bool);
SC_FIELD(OnlyInArea, Locator, "System.Boolean _usePlayerAreaMask", bool);
SC_FIELD(LocatorOn, Locator, "System.Boolean _isActive", bool);
SC_ENUM(kIconOnly, "Sons.Gameplay.GPS.GPSLocator.Style.IconOnly", 2);
SC_CLASS(Setup, "Sons.Gameplay.GameSetup", "GameSetupManager");
SC_METHOD(Setting, Setup, "static System.String GetSetting(System.String, System.String)", Obj*(Obj*, Obj*));
SC_METHOD(CoopId, Setup, "static System.String GetGameId()", Obj*());

// Pictures of the game's own list: a cross that nothing else uses, the yellow
// house, a heart, the flag of a log sled.
constexpr int32_t kPictures[] = {10, 13, 5, 16};
constexpr size_t kMost = 12;
constexpr float kSamePlace = 8;  // m: the key takes the mark away again

class WayMark final : public Feature {
public:
    WayMark()
        : Feature({.id = "way_mark",
                   .section = "interface",
                   .kind = Kind::kLocal,
                   .title = {"Mark the place", "Отметить место"},
                   .help = {"Press the key to mark where you stand on the map of the GPS, and press it there again to "
                            "take the mark away. Only you see your marks",
                            "Нажмите клавишу, и место, где вы стоите, появится на карте GPS; нажмите там ещё раз, и "
                            "отметка исчезнет. Ваши отметки видите только вы"},
                   .everyFrame = true,
                   .bindings = &sc_bindings,
                   .needs = {handy::KeysReady}}) {}

    Choice key{this, "key", handy::FreeKey("N"), handy::FreeKeys(), {"The key", "Клавиша"}};
    Choice picture{this, "picture", 0, {"cross", "house", "heart", "flag"}, {"What a mark looks like", "Как выглядит отметка"}};

    void Tick(const Frame& frame) override {
        key_.Read(key);
        if (key_.Pressed() && handy::PlayerActs(frame)) Toggle(frame);
        if (frame.now < next_) return;
        next_ = frame.now + 1;
        Read(frame);
        // The game drops what is on the map when its scenes change, and the
        // pictures come with the first locator of the world.
        for (Mark& mark : marks_)
            if (!mark.object) Show(mark);
    }

    void Reset() override {
        Forget();
        icons_.Reset();
        key_.Forget();
        next_ = 0;
    }

private:
    struct Mark {
        Vec3 at;
        int picture;
        unity::OwnObject object;
    };

    static std::wstring File() {
        const std::wstring& test = MarksFolderForTest();
        return std::filesystem::path(test.empty() ? host::ModDir() : test) / L"marks.txt";
    }
    // Empty when there is none yet; nullopt when there is one that cannot be read.
    static std::optional<std::string> Load() {
        unsigned long code = 0;
        auto text = ReadText(File(), &code);
        if (!text && (code == 2 || code == 3)) return "";  // no such file, no such folder
        if (!text) LOG_LIMITED(Warn, 3, "way_mark: marks.txt cannot be read, error %lu; it is left as it is", code);
        return text;
    }

    // A line is: the world, the picture, the place.
    static bool Parse(const std::string& line, std::string* world, Mark* mark) {
        std::istringstream in(line);
        return static_cast<bool>(in >> *world >> mark->picture >> mark->at.x >> mark->at.y >> mark->at.z) &&
               std::isfinite(mark->at.x + mark->at.y + mark->at.z);
    }

    static std::string WorldId(const Frame& frame) {
        const auto& api = Il2CppApi::Get();
        Obj* id = frame.IsHost() ? Setting(api.NewString("UID"), nullptr) : CoopId();
        std::string text = id ? api.StringText(id) : "";
        std::replace_if(text.begin(), text.end(), [](unsigned char c) { return c <= ' '; }, '_');
        return text;
    }

    void Forget() {
        for (Mark& mark : marks_) mark.object.Destroy();
        marks_.clear();
        world_.clear();
    }

    // Asked again and again: a new game has an id of its own until the save is read.
    void Read(const Frame& frame) {
        const std::string world = WorldId(frame);
        if (world.empty() || world == world_) return;
        Forget();
        const auto text = Load();
        if (!text) return;
        world_ = world;
        std::istringstream in(*text);
        for (std::string line, owner; std::getline(in, line);) {
            Mark mark{};
            if (Parse(line, &owner, &mark) && owner == world_ && marks_.size() < kMost) marks_.push_back(std::move(mark));
        }
        LOGI("way_mark: %zu marks in this world", marks_.size());
    }

    // The other worlds' lines stay as they are.
    void Write() const {
        const auto before = Load();
        if (!before) return;  // the next mark writes this one, too
        std::string text;
        std::istringstream in(*before);
        Mark mark{};
        for (std::string line, owner; std::getline(in, line);) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (Parse(line, &owner, &mark) && owner != world_) text += line + "\r\n";
        }
        for (const Mark& m : marks_) {
            char line[128];
            std::snprintf(line, sizeof(line), " %d %.2f %.2f %.2f\r\n", m.picture, m.at.x, m.at.y, m.at.z);
            text += world_ + line;
        }
        std::string error;
        if (!WriteText(File(), text, &error))
            LOG_LIMITED(Warn, 3, "way_mark: marks.txt cannot be written: %s", error.c_str());
    }

    void Toggle(const Frame& frame) {
        if (world_.empty()) Read(frame);
        if (world_.empty()) {
            const bool named = !WorldId(frame).empty();
            LOG_LIMITED(Warn, 3, "way_mark: no mark: %s",
                        named ? "marks.txt cannot be read" : "the game has no id for this world");
            handy::Tell(frame, named ? Text{"Not marked: marks.txt cannot be read", "Не отмечено: файл marks.txt не читается"}
                                     : Text{"Not marked: the game has no name for this world",
                                            "Не отмечено: игра не назвала этот мир"}, 4);
            return;
        }
        const auto here = std::find_if(marks_.begin(), marks_.end(), [&](const Mark& m) {
            return std::hypot(m.at.x - frame.playerPos.x, m.at.z - frame.playerPos.z) < kSamePlace;
        });
        if (here != marks_.end()) {
            here->object.Destroy();
            marks_.erase(here);
            handy::Tell(frame, {"The mark is gone", "Отметка убрана"}, 2.5f);
        } else {
            if (marks_.size() >= kMost) {
                handy::Tell(frame, {"No more marks: take one away first", "Отметок больше не поместится: уберите одну"}, 3);
                return;
            }
            marks_.push_back({frame.playerPos, static_cast<int>(picture), {}});
            Show(marks_.back());
            handy::Tell(frame, {"Marked on the GPS", "Место отмечено на GPS"}, 2.5f);
        }
        Write();
        LOGI("way_mark: %zu marks", marks_.size());
    }

    // The list of pictures is an asset every locator of the game points to.
    Obj* AllIcons() {
        if (Obj* known = icons_.Get(); unity::Alive(known)) return known;
        for (Obj* locator : unity::ListItems(ActiveLocators.Get())) {
            Obj* icons = unity::Alive(locator) ? Icons.Get(locator) : nullptr;
            if (!unity::Alive(icons)) continue;
            icons_.Set(icons);
            return icons;
        }
        return nullptr;
    }

    void Show(Mark& mark) {
        Obj* icons = AllIcons();
        if (!icons) return;
        Obj* object = mark.object.Create("sotf-complete mark");
        if (!object) return;
        // The locator looks at its fields when it wakes up: they are there by then.
        unity::SetActive(object, false);
        unity::SetPosition(mark.object.Transform(), mark.at);
        Obj* locator = unity::AddComponent(object, Locator);
        if (!locator) return mark.object.Destroy();
        Icons.Set(locator, icons);
        Style.Set(locator, kIconOnly);
        IconScale.Set(locator, 0.7f);
        IconId.Set(locator, kPictures[std::clamp(mark.picture, 0, 3)]);
        Pulses.Set(locator, false);
        StaysAtEdge.Set(locator, true);
        RecordsWay.Set(locator, false);
        Beeps.Set(locator, false);
        OnlyAbove.Set(locator, false);
        HasRange.Set(locator, false);
        OnlyInArea.Set(locator, false);
        LocatorOn.Set(locator, true);
        unity::SetActive(object, true);
    }

    handy::Hotkey key_;
    std::vector<Mark> marks_;
    ManagedRef icons_;
    std::string world_;  // the game's id of it; empty until known
    double next_ = 0;
};
SC_FEATURE(WayMark);

}  // namespace
}  // namespace sc
