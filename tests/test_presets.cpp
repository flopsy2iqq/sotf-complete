// The quality presets: what goes by them, what the player's own values do to
// that, and what becomes of the file of 0.1.0, which knew "auto" instead.
#include <fstream>
#include <map>
#include <sstream>

#include "ini.h"
#include "log.h"
#include "probe_feature.h"
#include "settings.h"
#include "temp_dir.h"
#include "test_framework.h"

using namespace sc;
using namespace sc_test;

namespace {

PresetProbe& P() { return g_presetProbe; }
bool Has(const std::string& text, const std::string& part) { return text.find(part) != text.npos; }

// Settings in a file of their own; every test starts with the defaults.
struct Own {
    TempDir dir{L"presets"};
    std::filesystem::path path;
    explicit Own(const std::string& text) {
        settings::ForgetForTest();
        path = dir.Write(L"a.ini", text);
        settings::Open(path.wstring());
    }
    ~Own() { settings::ForgetForTest(); }
    std::string Text() {
        settings::Flush();
        return ReadAll(path);
    }
};

}  // namespace

TEST(Presets_DecideWhatIsOnAndHowMuch) {
    Own own("");
    struct Case {
        Tier tier;
        bool on;
        float reach;
        const char* style;
    };
    for (const Case& c : {Case{Tier::kLow, false, 1, "soft"}, Case{Tier::kMedium, false, 1, "normal"},
                          Case{Tier::kHigh, true, 2, "normal"}, Case{Tier::kUltra, true, 3, "strong"}}) {
        settings::UsePreset(c.tier);
        CHECK(settings::Preset() == c.tier);
        CHECK((settings::ModeOf(P()) == Mode::kOn) == c.on);
        CHECK(settings::StoredMode(P()) == Mode::kPreset);
        CHECK_EQ(static_cast<float>(P().reach), c.reach);
        CHECK(P().style.Get() == c.style);
        CHECK_EQ(static_cast<int>(P().count), 4);  // the same in all
        CHECK(!settings::OwnValues());
    }
    CHECK(!settings::UsePreset(Tier::kUltra));  // no news
    CHECK(settings::UsePreset(Tier::kLow));
}

TEST(Presets_AValueOfThePlayersOwnStaysWhateverThePreset) {
    Own own("[test]\ntest_preset=on\ntest_preset.reach=3.5\n");
    settings::UsePreset(Tier::kLow);
    CHECK(settings::ModeOf(P()) == Mode::kOn);
    CHECK_EQ(static_cast<float>(P().reach), 3.5f);
    CHECK(settings::OwnValues() && settings::OwnValue(P()));
    settings::UsePreset(Tier::kHigh);
    CHECK_EQ(static_cast<float>(P().reach), 3.5f);
    settings::SetMode(P(), Mode::kOff);
    settings::UsePreset(Tier::kUltra);
    CHECK(settings::ModeOf(P()) == Mode::kOff);
}

TEST(Presets_BackAtThePresetsValueItGoesByThePresetAgain) {
    Own own("[test]\r\ntest_preset=preset\r\ntest_preset.reach=preset\r\n");
    settings::UsePreset(Tier::kHigh);
    settings::SetOption(P().reach, 3.5);
    settings::SetMode(P(), Mode::kOff);
    CHECK(settings::OwnValues());
    CHECK(Has(own.Text(), "test_preset=off\r\ntest_preset.reach=3.5\r\n"));
    settings::SetOption(P().reach, 2.0);
    settings::SetMode(P(), Mode::kOn);
    CHECK(!settings::OwnValues());
    CHECK(Has(own.Text(), "test_preset=preset\r\ntest_preset.reach=preset\r\n"));
    settings::UsePreset(Tier::kUltra);
    CHECK_EQ(static_cast<float>(P().reach), 3.0f);
}

TEST(Presets_ChoosingOnePutsThePlayersOwnValuesBack) {
    Own own("[general]\r\nquality=auto\r\n[test]\r\ntest_probe=on\r\ntest_probe.amount=0.9\r\ntest_preset=on\r\n"
            "test_preset.reach=3.5\r\ntest_preset.count=7\r\n");
    settings::ChoosePreset(1);
    settings::UsePreset(Tier::kLow);
    CHECK_EQ(static_cast<int>(settings::Get().quality), 1);
    CHECK(!settings::OwnValues());
    CHECK(settings::ModeOf(P()) == Mode::kOff);
    CHECK_EQ(static_cast<float>(P().reach), 1.0f);
    // What no preset has a say in stays the player's.
    CHECK_EQ(static_cast<int>(P().count), 7);
    CHECK(settings::ModeOf(g_probe) == Mode::kOn && g_probe.amount == 0.9f);
    const std::string text = own.Text();
    CHECK(Has(text, "quality=low") && Has(text, "test_preset=preset") && Has(text, "test_preset.reach=preset"));
    CHECK(Has(text, "test_preset.count=7") && Has(text, "test_probe.amount=0.9"));
}

TEST(Presets_TheIniSaysWhatEachOfThemDoes) {
    const std::string text = settings::DefaultIni();
    const IniFile ini = IniFile::Parse(text);
    CHECK(ini.Get("test", "test_preset") == "preset");
    CHECK(ini.Get("test", "test_preset.reach") == "preset");
    CHECK(ini.Get("test", "test_preset.count") == "4");
    // The comments are wrapped: compare the words.
    std::string flat;
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        flat += line.starts_with("; ") ? line.substr(2) + " " : line + "\n";
    }
    CHECK(Has(flat, "on | off | preset, default preset: on from high up"));
    CHECK(Has(flat, "0 .. 4 | preset, default preset: low 1, medium 1, high 2, ultra 3"));
    CHECK(Has(flat, "soft | normal | strong | preset, default preset: low soft, medium normal, high normal, ultra strong"));
    CHECK(Has(flat, "on | off | always, default on; on leaves it to"));
    CHECK(!Has(flat, "auto means"));
}

// The file of 0.1.0, as the setup leaves it after an update: the player's
// lines, and what is new behind them.
TEST(Presets_TheFileOfTheFirstVersionIsReadWithoutLoss) {
    const std::string old =
        "; Settings of sotf-complete 0.1.0. The same values are on the mod's page in the game's\r\n"
        "; options. This file is read again whenever it changes, also while the game runs.\r\n"
        "; A feature is on, off or auto.\r\n\r\n"
        "[general]\r\nenabled=on\r\nquality=high\r\nlanguage=ru\r\n\r\n"
        "[test]\r\ntest_probe=auto\r\ntest_probe.amount=0.75\r\ntest_probe.style=normal\r\n"
        "test_preset=auto\r\ntest_preset.reach=1\r\ntest_preset.style=auto\r\ntest_preset.count=9\r\n";
    Own own(old);
    CHECK(settings::Get().quality == 3 && settings::Get().language == 2);
    CHECK(settings::StoredMode(g_probe) == g_probe.Info().mode);
    CHECK(g_probe.amount == 0.75f);
    // The default that was the same for every computer was no choice.
    CHECK(settings::StoredMode(P()) == Mode::kPreset && P().reach.GoesByPreset() && P().style.GoesByPreset());
    CHECK_EQ(static_cast<int>(P().count), 9);
    // The file is of this version now, and says the same.
    const std::string text = ReadAll(own.path);
    CHECK(text.starts_with("; Settings of sotf-complete " SC_VERSION ". "));
    CHECK(!Has(text, "on, off or auto"));
    const IniFile ini = IniFile::Parse(text);
    CHECK(ini.Get("general", "quality") == "high" && ini.Get("general", "language") == "ru");
    CHECK(ini.Get("test", "test_probe.amount") == "0.75" && ini.Get("test", "test_preset.count") == "9");
    CHECK(ini.Get("test", "test_preset") == "preset" && ini.Get("test", "test_preset.reach") == "preset");
    CHECK(ReadAll(own.path.parent_path() / L"logs" / L"settings-before-the-update.ini") == old);
    // Read again it is the same, and it is not written once more.
    settings::ForgetForTest();
    settings::Open(own.path.wstring());
    CHECK(g_probe.amount == 0.75f && P().count == 9);
    CHECK(ReadAll(own.path) == text);
}

// The whole file that 0.1.0 came with, first as it was and then with what a
// real player had changed in it.
TEST(Presets_TheRealFileOfTheFirstVersion) {
    const std::string shipped = ReadAll(std::filesystem::path(SC_SOURCE_DIR) / L"tests" / L"data" / L"settings-0.1.0.ini");
    REQUIRE(shipped.size() > 10000);
    {
        TempDir logs(L"presets_log");
        LogOpen(logs.Str() + L"\\a.log", LogLevel::Info);
        Own own(shipped);
        const std::string log = ReadAll(logs.Path() / L"a.log");
        LogClose();
        CHECK(Has(log, "is now of this one, with the same values"));
        CHECK(!Has(log, " is not "));  // "one of", "on or off"
        CHECK(!settings::OwnValues());
        CHECK(ReadAll(own.path) == settings::DefaultIni());
    }
    std::string changed = shipped;
    const std::map<std::string, std::string> mine = {
        {"light.cave_eyes", "on"},           {"light.clean_picture.grain", "0.3"},  {"light.soft_shadows.distance", "2"},
        {"speed.foliage", "off"},            {"speed.light_culling", "off"},        {"particles.dust_motes", "on"},
        {"particles.log_weight.amount", "2.5"}, {"general.quality", "auto"},
    };
    const auto apart = [](const std::string& name) {
        const size_t dot = name.find('.');
        return std::pair(name.substr(0, dot), name.substr(dot + 1));
    };
    for (const auto& [name, value] : mine) {
        const auto [section, key] = apart(name);
        REQUIRE(IniFile::Parse(shipped).Get(section, key).has_value());
        changed = SetIniKeys(changed, section, {{key, value}});
    }
    Own own(changed);
    const IniFile now = IniFile::Parse(ReadAll(own.path)), plain = IniFile::Parse(settings::DefaultIni());
    for (const Feature* f : Feature::All()) {
        if (f->Info().hidden || f->Info().fixed) continue;
        std::vector<std::string> keys{f->Id()};
        for (const OptionBase* o : f->Options()) keys.push_back(f->IniKey(*o));
        for (const std::string& key : keys) {
            const auto it = mine.find(std::string(f->Section()) + "." + key);
            const auto expected = it != mine.end() ? it->second : plain.Get(f->Section(), key);
            if (now.Get(f->Section(), key) != expected)
                Fail(__FILE__, __LINE__, key + "=" + now.Get(f->Section(), key).value_or("(gone)") + ", not " + expected.value_or("(none)"));
        }
    }
    CHECK(settings::ModeOf(*Feature::Find("cave_eyes")) == Mode::kOn);
    CHECK(settings::ModeOf(*Feature::Find("foliage")) == Mode::kOff);
}

TEST(Presets_AFileThatThePlayerWroteKeepsItsWords) {
    const std::string mine = "; mine\r\n[test]\r\ntest_preset.reach=1\r\ntest_probe=always\r\n";
    Own own(mine);
    CHECK(!P().reach.GoesByPreset());
    CHECK(settings::ModeOf(g_probe) == Mode::kAlways);
    CHECK(own.Text() == mine);
}
