// far_plants: the table of distances and the fade, on the fake game.
#include <string>

#include "../src/features/speed_rules.h"
#include "speed_test.h"
#include "test_framework.h"

using namespace sc_test;

namespace {

constexpr int32_t kTreesType = 0, kBushType = 1, kRocksType = 5, kSmallRocksType = 9;

struct Plants {
    FakeGame game;
    sc::Feature* feature;
    std::map<int32_t, Obj*> settings, last;  // by type

    Plants() {
        game.EnterWorld();
        feature = &game.Only("far_plants");
        std::vector<Obj*> all;
        for (const int32_t type : {kTreesType, kBushType, kRocksType, kSmallRocksType}) {
            Obj* ranges = game.New("Sons.Lodding.LodRange");
            const char* names[] = {"_lod00", "_lod01", "_lod02"};
            for (int i = 0; i < 3; ++i) {
                Obj* def = game.New("Sons.Lodding.LodRangeDefinition");
                game.Field<float>(def, "_baseEndRange") = 10.0f * static_cast<float>(i + 1);
                game.Field<float>(def, "_highQualityEndRange") = i == 2 ? 25.0f : 0.0f;
                game.Field<bool>(def, "_overrideQuality") = i == 2;
                game.Field<Obj*>(ranges, names[i]) = def;
                last[type] = def;
            }
            Obj* s = game.New("Sons.Lodding.LodSettings");
            game.Field<int32_t>(s, "_settingsType") = type;
            game.Field<Obj*>(s, "_lodRanges") = ranges;
            game.Field<float>(s, "_stippleNearOffset") = -5;
            settings[type] = s;
            all.push_back(s);
        }
        Obj* manager = game.New("Sons.Lodding.LodManager");
        game.Field<Obj*>(manager, "_lodSettings") = game.List(all);
        game.StaticField<Obj*>("Sons.Lodding.LodManager", "instance") = manager;
        Setting(0);
    }
    void Setting(int32_t index) {  // the player's draw distance: 0 Ultra, 1 High
        game.StaticField<int32_t>("Sons.Lodding.LodManager", "_currentDrawDistanceQualitySettingIndex") = index;
    }
    float Reach(int32_t type) { return game.Field<float>(last[type], "_baseEndRange"); }
    float High(int32_t type) { return game.Field<float>(last[type], "_highQualityEndRange"); }
    float Fade(int32_t type) { return game.Field<float>(settings[type], "_stippleNearOffset"); }
    void CheckUntouched() {
        for (const auto& [type, s] : settings) CHECK(Reach(type) == 30 && High(type) == 25 && Fade(type) == -5);
    }
};

bool About(float a, float b) { return std::abs(a - b) < 0.01f; }

}  // namespace

TEST(FarPlants_WhatVanishesReachesFurtherAndFadesOverIt) {
    Plants p;
    SetOption(*p.feature, "distance", "1.5");
    p.game.Ticks(20, 0.5f);  // not further and further
    for (const int32_t type : {kBushType, kSmallRocksType}) {
        CHECK(About(p.Reach(type), 45) && About(p.High(type), 37.5f));
        CHECK(About(p.Fade(type), -20));  // from 25 m on, where it was
    }
    for (const int32_t type : {kTreesType, kRocksType}) CHECK(p.Reach(type) == 30 && p.Fade(type) == -5);
    // With another setting other distances are in use.
    p.Setting(1);
    p.game.Ticks(2, 0.5f);
    CHECK(About(p.Fade(kBushType), -17.5f));  // from 20 m on
    // The game, or another mod, changes the table.
    p.game.Field<float>(p.last[kBushType], "_highQualityEndRange") = 20;
    p.game.Ticks(2, 0.5f);
    CHECK(About(p.High(kBushType), 30) && About(p.Fade(kBushType), -15));
}

TEST(FarPlants_OffPutsAllBack) {
    Plants p;
    const int handles = Fake()->handles();
    p.game.Ticks(3, 0.5f);
    CHECK(p.Reach(kBushType) > 40);
    Switch(p.game, *p.feature, false);
    p.CheckUntouched();
    CHECK_EQ(Fake()->handles(), handles);
    // A table that is gone is nobody's business any more.
    Switch(p.game, *p.feature, true);
    p.game.Ticks(3, 0.5f);
    p.game.Kill(p.settings[kBushType]);
    p.game.Ticks(3, 0.5f);
    Switch(p.game, *p.feature, false);
    CHECK(StateOf(*p.feature) == sc::runner::State::kOff);
}

TEST(FarPlants_BelongsToTheHighPresetsAndNeverFightsFoliage) {
    Plants p;
    sc::settings::SetMode(*p.feature, sc::Mode::kPreset);
    const auto runs = [&](sc::Tier preset) {
        sc::settings::UsePreset(preset);
        sc::runner::SettingsChanged();
        p.game.Ticks(3, 0.5f);
        return StateOf(*p.feature) == sc::runner::State::kRunning;
    };
    CHECK(!runs(sc::Tier::kLow) && !runs(sc::Tier::kMedium));
    p.CheckUntouched();
    CHECK(runs(sc::Tier::kHigh));
    CHECK(About(p.Reach(kBushType), 42));
    CHECK(runs(sc::Tier::kUltra));
    CHECK(About(p.Reach(kBushType), 54));
    // The player wants fewer plants and more of them: fewer it is.
    sc::Feature& foliage = *sc::Feature::Find("foliage");
    sc::settings::SetMode(foliage, sc::Mode::kOn);
    sc::runner::SettingsChanged();
    p.game.Ticks(40, 0.5f);
    CHECK(About(p.Reach(kBushType), 15));
    CHECK_EQ(p.Fade(kBushType), -5.0f);
    Switch(p.game, foliage, false);
    p.game.Ticks(3, 0.5f);
    CHECK(About(p.Reach(kBushType), 54));
}

// foliage makes the distances shorter with low. When the preset goes from there
// to high in one step, that is not the game's own table.
TEST(FarPlants_FromLowStraightToHighStartsFromTheGamesDistances) {
    Plants p;
    sc::Feature& foliage = *sc::Feature::Find("foliage");
    sc::settings::UsePreset(sc::Tier::kLow);
    for (sc::Feature* f : {p.feature, &foliage}) sc::settings::SetMode(*f, sc::Mode::kPreset);
    const auto choose = [&](sc::Tier preset) {
        sc::settings::UsePreset(preset);
        sc::runner::SettingsChanged();
        p.game.Ticks(3, 0.5f);
    };
    sc::runner::SettingsChanged();
    p.game.Ticks(3, 0.5f);
    CHECK(About(p.Reach(kBushType), 15));
    choose(sc::Tier::kHigh);
    CHECK(About(p.Reach(kBushType), 42));
    choose(sc::Tier::kLow);
    CHECK(About(p.Reach(kBushType), 15));
    CHECK_EQ(p.Fade(kBushType), -5.0f);
    choose(sc::Tier::kMedium);
    p.CheckUntouched();
}

TEST(FarPlants_WithoutTheTableNothingHappens) {
    FakeGame older({"Sons.Lodding.LodSettings::_stippleNearOffset"});
    older.EnterWorld();
    sc::Feature& feature = older.Only("far_plants");
    older.Ticks(3, 0.5f);
    CHECK(StateOf(feature) == sc::runner::State::kUnavailable);
}
