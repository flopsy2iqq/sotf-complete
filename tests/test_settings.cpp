// options.h, settings.h, compat.h, borrow.h.
#include "borrow.h"
#include "compat.h"
#include "ini.h"
#include "probe_feature.h"
#include "settings.h"
#include "temp_dir.h"
#include "test_framework.h"

using namespace sc;
using namespace sc_test;

namespace {

// Makes sure a write gets another time stamp than the file had.
void Rewrite(const std::filesystem::path& path, const std::string& text) {
    WriteAll(path, text);
    const HANDLE f = CreateFileW(path.c_str(), FILE_WRITE_ATTRIBUTES, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    static uint64_t later = 0;
    FILETIME t;
    GetSystemTimeAsFileTime(&t);
    uint64_t v = (static_cast<uint64_t>(t.dwHighDateTime) << 32 | t.dwLowDateTime) + (later += 50000000);
    t = {static_cast<DWORD>(v), static_cast<DWORD>(v >> 32)};
    SetFileTime(f, nullptr, nullptr, &t);
    CloseHandle(f);
}

// The file once `text` is in it.
std::string OnceWritten(const std::filesystem::path& path, const char* text) {
    for (int i = 0; i < 500 && ReadAll(path).find(text) == std::string::npos; ++i) Sleep(10);
    return ReadAll(path);
}

}  // namespace

TEST(Options_TakeWhatTheIniSaysAndStayInTheirRange) {
    settings::ForgetForTest();
    Probe& p = g_probe;
    CHECK(p.amount.Set("0.25") && p.amount == 0.25f);
    CHECK(p.amount.Set("7") && p.amount == 1.0f);
    CHECK(!p.amount.Set("much") && p.amount == 1.0f);
    CHECK(!p.amount.Set("nan") && p.amount == 1.0f);
    CHECK(p.count.Set("-3") && p.count == 1);
    CHECK(!p.count.Set("2x"));
    CHECK(p.loud.Set("on") && p.loud);
    CHECK(p.loud.Set("0") && !p.loud);
    CHECK(!p.loud.Set("maybe"));
    CHECK(p.style.Set("Strong") && p.style == 2);
    CHECK(!p.style.Set("huge") && p.style == 2);
    CHECK(p.file.Set("a b.txt") && p.file.Value() == "a b.txt");
    CHECK(!p.file.Set("a;b"));
    settings::ForgetForTest();
    CHECK(p.amount == 0.5f && p.style == 1 && p.file.Value().empty());
}

TEST(Options_ASliderSeesNumbers) {
    settings::ForgetForTest();
    g_probe.style.SetNumber(1.6);
    CHECK_EQ(static_cast<int>(g_probe.style), 2);
    g_probe.style.SetNumber(99);
    CHECK_EQ(static_cast<int>(g_probe.style), 2);
    CHECK_EQ(g_probe.style.Max(), 2.0);
    g_probe.amount.SetNumber(-1);
    CHECK_EQ(g_probe.amount.Number(), 0.0);
    settings::ForgetForTest();
}

// The shipped file has to say what the code does without it.
TEST(Settings_TheDefaultIniGivesTheDefaults) {
    const std::string text = settings::DefaultIni();
    const IniFile ini = IniFile::Parse(text);
    CHECK(ini.Get("general", "quality") == "auto");
    CHECK(ini.Get("test", "test_probe") == "off");
    CHECK(ini.Get("test", "test_probe.amount") == "0.5");
    CHECK(ini.Get("test", "test_probe.style") == "normal");
    CHECK(text.find("0 .. 1") != text.npos);
    CHECK(text.find("RealFog") != text.npos);
    CHECK(text.find("test_menu") == text.npos);  // hidden
    TempDir dir(L"settings_default");
    const auto path = dir.Write(L"a.ini", text);
    settings::ForgetForTest();
    REQUIRE(settings::Open(path.wstring()));
    for (const Feature* f : Feature::All()) {
        CHECK(settings::StoredMode(*f) == (f->Info().GoesByPreset() ? Mode::kPreset : f->Info().mode));
        for (const OptionBase* o : f->Options()) CHECK(o->Get() == o->Default() && o->GoesByPreset() == o->Varies());
    }
    CHECK(!settings::OwnValues());
    settings::ForgetForTest();
}

TEST(Settings_AMissingFileIsWrittenAndAChangedOneReadAgain) {
    settings::ForgetForTest();
    TempDir dir(L"settings_reload");
    const auto path = dir.Path() / L"sotf-complete" / L"sotf-complete.ini";
    REQUIRE(settings::Open(path.wstring()));
    CHECK(ReadAll(path) == settings::DefaultIni());
    CHECK(settings::Poll(0));  // just read
    CHECK(!settings::Poll(1.5));
    Rewrite(path, "[test]\r\ntest_probe=on\r\ntest_probe.amount=0.75\r\n");
    CHECK(settings::Poll(3));
    CHECK(settings::ModeOf(g_probe) == Mode::kOn);
    CHECK(g_probe.amount == 0.75f);
    CHECK(g_probe.count == 4);  // not in the file: the default
    Rewrite(path, "[test]\r\n");
    CHECK(settings::Poll(5));
    CHECK(settings::ModeOf(g_probe) == Mode::kOff && g_probe.amount == 0.5f);
    settings::ForgetForTest();
}

TEST(Settings_AChangeInTheGameIsWrittenAfterAMomentAndIsNotNews) {
    settings::ForgetForTest();
    TempDir dir(L"settings_write");
    const auto path = dir.Write(L"a.ini", "; mine\r\n[test]\r\ntest_probe.amount=0.1 ; note\r\n");
    REQUIRE(settings::Open(path.wstring()));
    settings::Poll(0);
    settings::SetMode(g_probe, Mode::kOn);
    settings::SetOption(g_probe.amount, 0.3);
    settings::SetOption(g_probe.amount, 0.4);
    CHECK(settings::SetOption(g_probe.style, "strong"));
    CHECK(!settings::SetOption(g_probe.style, "nonsense"));
    CHECK(settings::Poll(1));
    CHECK(ReadAll(path).find("0.4") == std::string::npos);  // a slider may still move
    settings::Poll(2);
    settings::Poll(2.01);  // whether the disk is done or not
    const std::string text = OnceWritten(path, "0.4");
    CHECK(text.find("test_probe.amount=0.4 ; note") != text.npos);
    CHECK(text.find("test_probe=on") != text.npos && text.find("test_probe.style=strong") != text.npos);
    CHECK(text.find("; mine") == 0);
    settings::Flush();  // nothing waits: only until the thread has said how it went
    CHECK(!settings::Poll(4));
    CHECK(!settings::Poll(6));
    CHECK(g_probe.amount == 0.4f);
    settings::ForgetForTest();
}

// The disk is slow, so the file is written while the game goes on.
TEST(Settings_AChangeDuringAWriteIsNotLost) {
    settings::ForgetForTest();
    TempDir dir(L"settings_twice");
    const auto path = dir.Write(L"a.ini", "[test]\r\n");
    REQUIRE(settings::Open(path.wstring()));
    settings::Poll(0);
    double now = 1;
    for (int i = 1; i <= 20; ++i) {
        settings::SetOption(g_probe.amount, i * 0.04);
        settings::SetOption(settings::Get().debugLog, i % 2 ? "on" : "off");
        settings::Poll(now += 0.01);
        settings::Poll(now += 0.6);  // the write starts, or the one before is still under way
    }
    settings::SetOption(g_probe.count, 7);
    for (int i = 0; i < 500 && ReadAll(path).find("test_probe.count=7") == std::string::npos; ++i) {
        Sleep(10);
        settings::Poll(now += 0.3);
    }
    settings::Flush();
    const std::string text = ReadAll(path);
    CHECK(text.find("test_probe.amount=0.8") != text.npos);
    CHECK(text.find("debug_log=off") != text.npos);
    CHECK(text.find("test_probe.count=7") != text.npos);
    CHECK(settings::LastSaving() == settings::Saving::kFine);
    CHECK(!settings::Poll(now + 5) && !settings::Poll(now + 7));  // all of it was our own
    CHECK(g_probe.amount == 0.8f);
    settings::ForgetForTest();
}

// A click in the game, and in the second before it is written the player saves the
// file in an editor: both count, and at once.
TEST(Settings_AnEditByHandJustBeforeAWriteIsRead) {
    settings::ForgetForTest();
    TempDir dir(L"settings_both");
    const auto path = dir.Write(L"a.ini", "[test]\r\n");
    REQUIRE(settings::Open(path.wstring()));
    settings::Poll(0);
    settings::SetOption(g_probe.amount, 0.3);
    settings::Poll(1);  // it is noted when to write
    Rewrite(path, "[test]\r\ntest_probe.count=7\r\n");
    settings::Poll(2);
    settings::Flush();
    CHECK(settings::Poll(4) || settings::Poll(6));
    CHECK_EQ(static_cast<int>(g_probe.count), 7);
    CHECK(g_probe.amount == 0.3f);
    const std::string text = ReadAll(path);
    CHECK(text.find("test_probe.count=7") != text.npos && text.find("test_probe.amount=0.3") != text.npos);
    CHECK(!settings::Poll(8) && !settings::Poll(10));  // once
    settings::ForgetForTest();
}

TEST(Settings_WhatCouldNotBeWrittenIsTriedAgain) {
    settings::ForgetForTest();
    TempDir dir(L"settings_again");
    const auto path = dir.Write(L"a.ini", "[test]\r\n").wstring();
    REQUIRE(settings::Open(path));
    REQUIRE(CreateDirectoryW((path + L".new").c_str(), nullptr));  // a virus scanner holds it, say
    settings::SetOption(g_probe.amount, 0.3);
    settings::SetOption(g_probe.count, 7);
    settings::Flush();
    CHECK(settings::LastSaving() == settings::Saving::kProtected);
    settings::SetOption(g_probe.amount, 0.4);  // the newer value has to win
    RemoveDirectoryW((path + L".new").c_str());
    double now = 1;
    for (int i = 0; i < 300 && ReadAll(path).find("0.4") == std::string::npos; ++i) {
        settings::Poll(now += 0.1);
        Sleep(1);
    }
    settings::Flush();
    const std::string text = ReadAll(path);
    CHECK(text.find("test_probe.amount=0.4") != text.npos);
    CHECK(text.find("test_probe.count=7") != text.npos);
    CHECK(settings::LastSaving() == settings::Saving::kFine);
    settings::ForgetForTest();
}

// While nothing can be written the player may still change the file by hand.
TEST(Settings_TheFileIsReadAlsoWhileNothingCanBeWritten) {
    settings::ForgetForTest();
    TempDir dir(L"settings_by_hand");
    const auto path = dir.Write(L"a.ini", "[test]\r\n").wstring();
    REQUIRE(settings::Open(path));
    REQUIRE(CreateDirectoryW((path + L".new").c_str(), nullptr));
    settings::SetOption(g_probe.amount, 0.3);
    settings::Flush();
    Rewrite(path, "[test]\r\ntest_probe.amount=0.9\r\n");
    for (double now = 1; now < 4; now += 0.1) settings::Poll(now);
    CHECK(g_probe.amount == 0.9f);
    RemoveDirectoryW((path + L".new").c_str());
    settings::Flush();
    CHECK(ReadAll(path).find("0.9") != std::string::npos);  // and is not written over
    settings::ForgetForTest();
}

TEST(Settings_AChangeThatCannotBeWrittenIsNotKeptSecret) {
    settings::ForgetForTest();
    TempDir dir(L"settings_protected");
    const auto path = dir.Write(L"a.ini", "[test]\r\n").wstring();
    REQUIRE(settings::Open(path));
    const auto change = [](double value) {
        settings::SetOption(g_probe.amount, value);
        settings::Flush();
        return settings::LastSaving();
    };
    CHECK(settings::LastSaving() == settings::Saving::kFine);
    CHECK(change(0.3) == settings::Saving::kFine);
    REQUIRE(CreateDirectoryW((path + L".new").c_str(), nullptr));  // as if the folder were protected
    CHECK(change(0.4) == settings::Saving::kProtected);
    CHECK(g_probe.amount == 0.4f);  // for now
    settings::Flush();              // nothing to write: no news
    CHECK(settings::LastSaving() == settings::Saving::kProtected);
    RemoveDirectoryW((path + L".new").c_str());
    CHECK(change(0.5) == settings::Saving::kFine);
    SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_READONLY);
    CHECK(change(0.6) == settings::Saving::kFailed);
    SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_NORMAL);

    // Not even the first file can be made: a file stands where its folder should be.
    CHECK(!settings::Open(path + L"\\sotf-complete.ini"));
    CHECK(settings::LastSaving() == settings::Saving::kFailed);
    settings::ForgetForTest();
}

TEST(Settings_TheModsAFeatureYieldsToAreNamedInTheReadersLanguage) {
    const Feature& fog = *Feature::Find("ground_fog");
    CHECK(settings::YieldNames(fog) == "RealFog or RealWeather");
    CHECK(settings::YieldNames(fog, "или") == "RealFog или RealWeather");
}

TEST(Settings_WhatCannotBeReadLeavesTheDefault) {
    settings::ForgetForTest();
    TempDir dir(L"settings_bad");
    const auto path = dir.Write(L"a.ini", "[test]\ntest_probe=perhaps\ntest_probe.amount=lots\ntest_probe.count=\n"
                                          "nonsense=1\n[other]\nx=1\n");
    CHECK(settings::Open(path.wstring()));
    CHECK(settings::ModeOf(g_probe) == Mode::kOff);
    CHECK(g_probe.amount == 0.5f && g_probe.count == 4);
    settings::ForgetForTest();
}

TEST(Settings_TheLanguageDecidesTheText) {
    settings::ForgetForTest();
    settings::Get().language.Set("ru");
    CHECK(std::string(settings::Say(g_probe.loud.Title())) == "Громко");
    settings::Get().language.Set("en");
    CHECK(std::string(settings::Say(g_probe.loud.Title())) == "Loud");
    // auto follows the game, once somebody has said which language it speaks.
    settings::SetGameLanguage("ru");
    CHECK(std::string(settings::Say(g_probe.loud.Title())) == "Loud");
    settings::Get().language.Set("auto");
    CHECK(std::string(settings::Say(g_probe.loud.Title())) == "Громко");
    settings::SetGameLanguage("en-US");
    CHECK(std::string(settings::Say(g_probe.loud.Title())) == "Loud");
    settings::ForgetForTest();
}

TEST(Compat_ModsAreRecognisedByTheirFileNames) {
    compat::SetModsForTest({"Sound_Physics-SOTF.dll", "Real Fog 2.dll", "FasterInventoryPanning.dll"});
    CHECK(compat::Loaded(compat::kFasterInventoryPanning));
    CHECK(compat::Loaded(compat::kSoundPhysics));
    CHECK(compat::Loaded(compat::kRealFog));
    CHECK(!compat::Loaded(compat::kHideHud));
    compat::SetModsForTest({});
    TempDir dir(L"compat");
    dir.Write(L"Mods\\HideHUD.dll", "");
    dir.Write(L"Mods\\RealWeather\\RealWeather.dll", "");
    dir.Write(L"Mods\\readme.txt", "");
    compat::Detect(dir.Str());
    CHECK(compat::Loaded(compat::kHideHud) && compat::Loaded(compat::kRealWeather));
    CHECK_EQ(compat::Mods().size(), 2u);
    CHECK(!compat::SotfDlssgLoaded());
    compat::Detect(dir.Str() + L"\\nothing");
    CHECK(compat::Mods().empty());
}

// A change that creeps is too small to be written in one step. What is there
// then is still the mod's own value, not a new one of the game's: taking it for
// the base made fires a little dimmer every few minutes, for good.
TEST(Borrowed_ASlowChangeDoesNotBecomeTheBase) {
    float light = 1000, factor = 1;
    Borrowed<float> b;
    const auto write = [&](float v) { light = v; };
    int wrong = 0;
    for (int i = 0; i < 20000; ++i) {
        factor += i % 2000 < 1000 ? -0.00009f : 0.00009f;
        b.Update(light, [&](float base) { return base * factor; }, write);
        wrong += b.Base() != 1000.0f;
    }
    CHECK_EQ(wrong, 0);
    b.Restore(light, write);
    CHECK_EQ(light, 1000.0f);
}

TEST(Borrowed_GivesBackExactlyWhatItTook) {
    float value = 1;
    Borrowed<float> b;
    const auto write = [&](float v) { value = v; };
    b.Update(value, [](float base) { return base * 0.5f; }, write);
    b.Update(value, [](float base) { return base * 1.00015f; }, write);  // nearly nothing left of the change
    CHECK(value != 1.0f);
    b.Restore(value, write);
    CHECK_EQ(value, 1.0f);
}

TEST(Borrowed_FollowsWhoeverElseWrites) {
    float light = 10;
    Borrowed<float> b;
    const auto half = [](float base) { return base / 2; };
    const auto write = [&](float v) { light = v; };
    b.Update(light, half, write);
    CHECK_EQ(light, 5.0f);
    b.Update(light, half, write);
    CHECK_EQ(light, 5.0f);  // not a quarter
    light = 8;              // the game's flicker
    b.Update(light, half, write);
    CHECK_EQ(light, 4.0f);
    b.Restore(light, write);
    CHECK_EQ(light, 8.0f);
    b.Restore(light, write);
    CHECK_EQ(light, 8.0f);
    b.Update(light, half, write);
    light = 3;  // another mod
    b.Restore(light, write);
    CHECK_EQ(light, 3.0f);
}
