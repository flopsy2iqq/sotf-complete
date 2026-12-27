// foliage: the table of distances and the grass, on the fake game.
#include <windows.h>

#include <filesystem>
#include <fstream>
#include <string>

#include "compat.h"
#include "ini.h"
#include "speed_test.h"
#include "test_framework.h"

using namespace sc_test;

namespace {

constexpr int32_t kTreesType = 0, kBushType = 1, kRocksType = 5;

struct PlantWorld {
    FakeGame game;
    sc::Feature* feature;
    Obj* grass;
    std::map<int32_t, std::array<Obj*, 3>> steps;  // by type

    PlantWorld() {
        game.EnterWorld();
        feature = &game.Only("foliage");
        std::vector<Obj*> kinds;
        for (const int32_t type : {kTreesType, kBushType, kRocksType}) {
            Obj* ranges = game.New("Sons.Lodding.LodRange");
            const char* names[] = {"_lod00", "_lod01", "_lod02"};
            for (int i = 0; i < 3; ++i) {
                Obj* def = game.New("Sons.Lodding.LodRangeDefinition");
                game.Field<float>(def, "_baseEndRange") = 15.0f + 40.0f * i;
                game.Field<float>(def, "_mediumQualityEndRange") = i == 2 ? 75.0f : 0.0f;
                game.Field<Obj*>(ranges, names[i]) = def;
                steps[type][static_cast<size_t>(i)] = def;
            }
            Obj* settings = game.New("Sons.Lodding.LodSettings");
            game.Field<int32_t>(settings, "_settingsType") = type;
            game.Field<Obj*>(settings, "_lodRanges") = ranges;
            kinds.push_back(settings);
        }
        Obj* manager = game.New("Sons.Lodding.LodManager");
        game.Field<Obj*>(manager, "_lodSettings") = game.List(kinds);
        game.StaticField<Obj*>("Sons.Lodding.LodManager", "instance") = manager;

        grass = game.New("AdvancedTerrainGrass.GrassManager");
        game.Field<bool>(grass, "DoRenderGrass") = true;
        SetGrass(0.375f, 60);
        game.On("AdvancedTerrainGrass.GrassManager::GetInstance", [this](Call& c) { c.Return(grass); });
        game.On("AdvancedTerrainGrass.GrassManager::RefreshGrassRenderingSettings", [this](Call& c) {
            game.Field<float>(grass, "CurrentCacheDistance") = c.Arg<float>(3);
            SetGrass(c.Arg<float>(0), c.Arg<float>(1));
        });
    }
    void SetGrass(float density, float distance) {
        game.Field<float>(grass, "CurrentDetailDensity") = density;
        game.Field<float>(grass, "CurrentCullDistance") = distance;
    }
    float Base(int32_t type, int step) { return game.Field<float>(steps[type][static_cast<size_t>(step)], "_baseEndRange"); }
    float Medium(int32_t type, int step) {
        return game.Field<float>(steps[type][static_cast<size_t>(step)], "_mediumQualityEndRange");
    }
    float Distance() { return game.Field<float>(grass, "CurrentCullDistance"); }
    void CheckUntouched() {
        for (const int32_t type : {kTreesType, kBushType, kRocksType}) {
            CHECK_EQ(Base(type, 0), 15.0f);
            CHECK_EQ(Base(type, 1), 55.0f);
            CHECK_EQ(Base(type, 2), 95.0f);
            CHECK_EQ(Medium(type, 2), 75.0f);
        }
        CHECK_EQ(Distance(), 60.0f);
        CHECK(game.Field<bool>(grass, "DoRenderGrass"));
    }
};

// sotf-dlssg next to the program, with its settings file.
struct Dlssg {
    std::filesystem::path dir;
    std::filesystem::file_time_type stamp;

    Dlssg() {
        wchar_t path[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, path, MAX_PATH);
        dir = std::filesystem::path(path).parent_path() / "sotf-dlssg";
        std::filesystem::create_directories(dir);
        sc::compat::SetSotfDlssgForTest(true);
        Write("less");
        stamp = std::filesystem::last_write_time(Ini());
    }
    ~Dlssg() {
        sc::compat::SetSotfDlssgForTest(false);
        std::error_code ec;
        std::filesystem::remove(Ini(), ec);
        std::filesystem::remove(dir, ec);
    }
    std::filesystem::path Ini() const { return dir / "sotf-dlssg.ini"; }
    void Write(const char* level) const {
        std::ofstream(Ini(), std::ios::trunc) << "[bridge]\nfoliage = " << level << "\n";
    }
};

}  // namespace

TEST(Foliage_BelongsToTheLowPreset) {
    PlantWorld w;
    const auto runs = [&](sc::Tier preset) {
        sc::settings::UsePreset(preset);
        // The high presets have its opposite, which is not looked at here.
        sc::settings::SetMode(*sc::Feature::Find("far_plants"), sc::Mode::kOff);
        sc::runner::SettingsChanged();
        w.game.Ticks(3, 0.5f);
        return StateOf(*w.feature) == sc::runner::State::kRunning;
    };
    sc::settings::SetMode(*w.feature, sc::Mode::kPreset);
    for (const sc::Tier preset : {sc::Tier::kMedium, sc::Tier::kHigh, sc::Tier::kUltra}) {
        CHECK(!runs(preset));
        w.CheckUntouched();
    }
    CHECK_EQ(w.game.Calls("AdvancedTerrainGrass.GrassManager::RefreshGrassRenderingSettings"), 0);
    CHECK(runs(sc::Tier::kLow));
    CHECK_EQ(w.Distance(), 30.0f);
    CHECK(!runs(sc::Tier::kHigh));
    w.CheckUntouched();
}

TEST(Foliage_CutsPlantsOnceAndNotAgainAndAgain) {
    PlantWorld w;
    w.game.Ticks(3, 0.5f);
    CHECK_EQ(w.Base(kTreesType, 0), 15.0f);
    CHECK_EQ(w.Base(kTreesType, 1), 30.0f);
    CHECK_EQ(w.Medium(kTreesType, 2), 30.0f);
    CHECK_EQ(w.Base(kBushType, 2), 47.5f);
    CHECK_EQ(w.Base(kRocksType, 2), 95.0f);
    CHECK_EQ(w.Distance(), 30.0f);
    CHECK_EQ(w.game.Calls("AdvancedTerrainGrass.GrassManager::RefreshGrassRenderingSettings"), 1);
    w.game.Ticks(20, 0.5f);  // not cut again and again
    CHECK_EQ(w.Base(kBushType, 2), 47.5f);
    CHECK_EQ(w.Distance(), 30.0f);
}

TEST(Foliage_MinimumDrawsNoGrassAndOffPutsAllBack) {
    PlantWorld w;
    const int handles = Fake()->handles();
    SetOption(*w.feature, "level", "minimum");
    for (int round = 0; round < 10; ++round) {
        w.game.Ticks(3, 0.5f);
        CHECK(!w.game.Field<bool>(w.grass, "DoRenderGrass"));
        CHECK_EQ(w.Base(kTreesType, 1), 20.0f);
        Switch(w.game, *w.feature, false);
        w.CheckUntouched();
        Switch(w.game, *w.feature, true);
    }
    Switch(w.game, *w.feature, false);
    CHECK_EQ(Fake()->handles(), handles);
}

TEST(Foliage_ANewSettingOfTheGameIsTheNewBase) {
    PlantWorld w;
    SetOption(*w.feature, "level", "low");
    w.game.Ticks(3, 0.5f);
    CHECK_EQ(w.Distance(), 30.0f);
    w.SetGrass(0.5f, 120);  // the player chose High
    w.game.Field<float>(w.steps[kBushType][2], "_baseEndRange") = 40;
    w.game.Ticks(3, 0.5f);
    CHECK_EQ(w.Distance(), 60.0f);
    CHECK_EQ(w.Base(kBushType, 2), 20.0f);
    w.feature->Reset();
    CHECK_EQ(w.Distance(), 120.0f);
    CHECK_EQ(w.Base(kBushType, 2), 40.0f);
}

TEST(Foliage_LivesWithoutTheObjectsAndWithoutTheNames) {
    {
        PlantWorld w;
        SetOption(*w.feature, "level", "low");
        w.game.Ticks(3, 0.5f);
        w.game.Kill(w.grass);
        w.game.StaticField<Obj*>("Sons.Lodding.LodManager", "instance") = nullptr;
        w.game.Ticks(3, 0.5f);
        w.game.LeaveWorld();
        w.game.Ticks(2);
        CHECK_EQ(w.Base(kTreesType, 1), 55.0f);  // assets outlive the world: no trace in them
    }
    FakeGame older({"AdvancedTerrainGrass.GrassManager::DoRenderGrass"});
    older.EnterWorld();
    const sc::Feature& f = older.Only("foliage");
    older.Ticks(3, 0.5f);
    CHECK(StateOf(f) == sc::runner::State::kUnavailable);
}

TEST(Foliage_LeavesThePlantsToSotfDlssg) {
    const Dlssg other;
    PlantWorld w;
    SetOption(*w.feature, "level", "low");
    w.game.Ticks(10, 0.5f);
    w.CheckUntouched();
    other.Write("game");
    std::filesystem::last_write_time(other.Ini(), other.stamp + std::chrono::seconds(5));
    w.game.Ticks(70, 0.5f);
    CHECK_EQ(w.Distance(), 30.0f);
    std::filesystem::remove(other.Ini());
    w.game.Ticks(70, 0.5f);
    CHECK_EQ(w.Distance(), 30.0f);
    other.Write("less");
    w.game.Ticks(70, 0.5f);
    w.CheckUntouched();
}

// Reading the settings file of the other mod took 17 ms in the middle of play.
TEST(Foliage_ReadsTheOtherModsSettingsOnlyWhenItHasTo) {
    const Dlssg other;
    PlantWorld w;
    const int before = sc::IniFile::LoadsForTest();
    w.game.Ticks(300, 0.5f);
    CHECK_EQ(sc::IniFile::LoadsForTest(), before + 1);
    std::filesystem::last_write_time(other.Ini(), other.stamp + std::chrono::seconds(5));
    w.game.Ticks(70, 0.5f);
    CHECK_EQ(sc::IniFile::LoadsForTest(), before + 2);
}
