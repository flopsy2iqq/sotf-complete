// The way back: a key marks the place where one stands on the map of the GPS.
//
// A mark is one of the game's own locators, as they hang on a planted stick or
// a hang glider, made here and shown by the game's map: at its edge, too, when
// the place is farther away. A locator on its own is known to nobody else; the
// game only shares those that are items, and this one is none.
//
// The game's save knows nothing of them. They are in marks.txt in the mod's
// folder, each with the id the game gives a world, so every world has its own.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "feature.h"
#include "handy_keys.h"
#include "host.h"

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
SC_METHOD(GameId, Setup, "static System.String GetGameId()", Obj*());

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
        if (key_.Pressed() && !world_.empty() && handy::PlayerActs(frame)) Toggle(frame);
        if (frame.now < next_) return;
        next_ = frame.now + 1;
        if (world_.empty() && !Read()) return;
        // The game drops what is on the map when its scenes change, and the
        // pictures come with the first locator of the world.
        for (Mark& mark : marks_)
            if (!mark.object) Show(mark);
    }

    void Reset() override {
        for (Mark& mark : marks_) mark.object.Destroy();
        marks_.clear();
        icons_.Reset();
        world_.clear();
        key_.Forget();
        next_ = 0;
    }

private:
    struct Mark {
        Vec3 at;
        int picture;
        unity::OwnObject object;
    };

    static std::filesystem::path File() {
        const std::wstring& test = MarksFolderForTest();
        return std::filesystem::path(test.empty() ? host::ModDir() : test) / L"marks.txt";
    }

    // A line is: the world, the picture, the place.
    static bool Parse(const std::string& line, std::string* world, Mark* mark) {
        std::istringstream in(line);
        return static_cast<bool>(in >> *world >> mark->picture >> mark->at.x >> mark->at.y >> mark->at.z) &&
               std::isfinite(mark->at.x + mark->at.y + mark->at.z);
    }

    bool Read() {
        Obj* id = GameId();
        world_ = id ? Il2CppApi::Get().StringText(id) : "";
        std::replace_if(world_.begin(), world_.end(), [](unsigned char c) { return c <= ' '; }, '_');
        if (world_.empty()) return false;
        std::ifstream in(File());
        for (std::string line, world; std::getline(in, line);) {
            Mark mark{};
            if (Parse(line, &world, &mark) && world == world_ && marks_.size() < kMost) marks_.push_back(std::move(mark));
        }
        LOGI("way_mark: %zu marks in this world", marks_.size());
        return true;
    }

    // The other worlds' lines stay as they are.
    void Write() const {
        std::string others;
        {
            std::ifstream in(File());
            Mark mark{};
            for (std::string line, world; std::getline(in, line);)
                if (Parse(line, &world, &mark) && world != world_) others += line + '\n';
        }
        std::ofstream out(File(), std::ios::trunc);
        out << others;
        for (const Mark& m : marks_) {
            char line[128];
            std::snprintf(line, sizeof(line), " %d %.2f %.2f %.2f\n", m.picture, m.at.x, m.at.y, m.at.z);
            out << world_ << line;
        }
        out.flush();
        if (!out) LOG_LIMITED(Warn, 1, "way_mark: marks.txt cannot be written; the marks are gone with this game");
    }

    void Toggle(const Frame& frame) {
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
