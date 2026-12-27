// way_mark: marks on the GPS, kept for each world by itself.
#include <fstream>

#include "handy_hands.h"
#include "temp_dir.h"

namespace sc {
std::wstring& MarksFolderForTest();
}

using namespace sc_test;
using sc::Vec3;

namespace {

constexpr const char* kLocator = "Sons.Gameplay.GPS.GPSLocator";

SC_BINDINGS("test: way_mark");
SC_CLASS(Locator, "Sons.Gameplay.GPS", "GPSLocator");

struct Map : HandyPlayer {
    TempDir folder{L"marks"};
    Obj *cave = nullptr, *icons = nullptr;
    std::string world = "ab12 cd";

    explicit Map(std::vector<std::string> omit = {}) : HandyPlayer(std::move(omit)) {
        REQUIRE(sc_bindings.Resolve(nullptr));
        sc::MarksFolderForTest() = folder.Str();
        icons = game.New("Sons.Gameplay.GPS.GPSLocatorIcons");
        cave = game.Component(game.NewGameObject("CaveEntrance", {kLocator}), kLocator);
        game.Field<Obj*>(cave, "_locatorIcons") = icons;
        game.StaticField<Obj*>(kLocator, "_activeLocators") = game.List({cave});
        game.On("Sons.Gameplay.GameSetup.GameSetupManager::GetGameId", [this](Call& c) { c.Return(game.String(world.c_str())); });
        feature = &game.Only("way_mark");
        game.Ticks(3, 0.5f);
    }
    ~Map() { sc::MarksFolderForTest().clear(); }
    std::vector<Obj*> Marks() {
        std::vector<Obj*> all;
        for (Obj* l : sc::unity::SlowFindAll(Locator, true))
            if (l != cave) all.push_back(l);
        return all;
    }
    void Go(float x) { game.frame.playerPos = {x, 5, 0}; }
    void Mark(float x) {
        Go(x);
        Press(kN);
    }
    std::string File() {
        std::ifstream in(std::filesystem::path(folder.Str()) / L"marks.txt");
        return {std::istreambuf_iterator<char>(in), {}};
    }
    void Restart() {
        Switch(false);
        Switch(true);
        game.Ticks(3, 0.5f);
    }
};

}  // namespace

TEST(WayMark_TheKeyMarksAndTakesAway) {
    Map m;
    CHECK(m.Marks().empty());
    m.Mark(100);
    REQUIRE(m.Marks().size() == 1u);
    Obj* mark = m.Marks()[0];
    CHECK(m.game.Field<Obj*>(mark, "_locatorIcons") == m.icons);
    CHECK_EQ(m.game.Field<int32_t>(mark, "_currentLocatorIconId"), 10);
    CHECK(m.game.Field<bool>(mark, "_isActive"));
    CHECK(m.game.Field<bool>(mark, "_constrainToScreen"));
    CHECK(sc::unity::IsActive(mark));
    CHECK_EQ(sc::unity::Position(sc::unity::TransformOf(mark)).x, 100.0f);
    CHECK_EQ(m.told.back(), "Marked on the GPS");
    m.Mark(150);
    CHECK_EQ(m.Marks().size(), 2u);
    m.Mark(104);  // near the first one
    CHECK_EQ(m.told.back(), "The mark is gone");
    REQUIRE(m.Marks().size() == 1u);
    CHECK_EQ(sc::unity::Position(sc::unity::TransformOf(m.Marks()[0])).x, 150.0f);
}

TEST(WayMark_EveryWorldKeepsItsOwn) {
    Map m;
    m.Mark(100);
    m.Mark(200);
    m.world = "other";
    m.Restart();
    CHECK(m.Marks().empty());
    m.Mark(-50);
    CHECK_EQ(m.Marks().size(), 1u);
    m.world = "ab12 cd";
    m.Restart();
    CHECK_EQ(m.Marks().size(), 2u);
    m.Mark(100);
    CHECK_EQ(m.Marks().size(), 1u);
    CHECK(m.File().find("other 0 -50.00") != std::string::npos);
    CHECK(m.File().find("ab12_cd 0 100.00") == std::string::npos);
}

TEST(WayMark_ABrokenFileIsNoTrouble) {
    Map m;
    {
        std::ofstream out(std::filesystem::path(m.folder.Str()) / L"marks.txt");
        out << "ab12_cd\n\nab12_cd x 1 2 3\nab12_cd 99 7 8 9\nab12_cd 1 nan 1 1\n";
    }
    m.Restart();
    CHECK_EQ(m.Marks().size(), 1u);
    m.Mark(300);
    CHECK_EQ(m.Marks().size(), 2u);
}

TEST(WayMark_ThereIsAnEndToThem) {
    Map m;
    for (int i = 0; i < 14; ++i) m.Mark(static_cast<float>(i * 50));
    CHECK_EQ(m.Marks().size(), 12u);
    CHECK_EQ(m.told.back(), "No more marks: take one away first");
}

TEST(WayMark_ComesBackWhenTheGameDropsIt) {
    Map m;
    m.Mark(100);
    for (Obj* mark : m.Marks()) m.game.Kill(sc::unity::GameObjectOf(mark)), m.game.Kill(mark);
    m.game.Ticks(4, 0.5f);
    CHECK_EQ(m.Marks().size(), 1u);
}

TEST(WayMark_WaitsForTheFirstLocator) {
    Map m;
    m.game.StaticField<Obj*>(kLocator, "_activeLocators") = m.game.List({});
    m.Restart();
    m.Mark(100);
    CHECK(m.Marks().empty());
    m.game.StaticField<Obj*>(kLocator, "_activeLocators") = m.game.List({m.cave});
    m.game.Ticks(4, 0.5f);
    CHECK_EQ(m.Marks().size(), 1u);
}

TEST(WayMark_OffLeavesNothing) {
    Map m;
    m.Mark(100);
    const int before = m.game.Living("UnityEngine.GameObject");
    for (int i = 0; i < 3; ++i) {
        m.Switch(false);
        CHECK(m.Marks().empty());
        CHECK_EQ(m.game.Living("UnityEngine.GameObject"), before - 1);
        m.Switch(true);
        m.game.Ticks(3, 0.5f);
        CHECK_EQ(m.Marks().size(), 1u);
    }
}

TEST(WayMark_AGameWithoutTheName) {
    Map m({"Sons.Gameplay.GPS.GPSLocator::_pulseIcon"});
    CHECK(m.State() == sc::runner::State::kUnavailable);
}
