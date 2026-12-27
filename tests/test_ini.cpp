// IniFile, LayeredGet, ToInt and the key-level edits (src/core/ini.h).
#include <windows.h>

#include <optional>
#include <string>

#include "ini.h"
#include "temp_dir.h"
#include "test_framework.h"

using namespace sc;
using namespace sc_test;

TEST(Ini_SectionsKeysAndSpaces) {
    auto ini = IniFile::Parse("[VIDEO]\nWIDTH=1920\n  HEIGHT = 1080  \n[CAMERA]\nMODE=DEFAULT\n");
    CHECK(ini.Get("VIDEO", "WIDTH") == std::optional<std::string>("1920"));
    CHECK(ini.Get("VIDEO", "HEIGHT") == std::optional<std::string>("1080"));
    CHECK(ini.Get("CAMERA", "MODE") == std::optional<std::string>("DEFAULT"));
    CHECK(!ini.Get("CAMERA", "WIDTH").has_value());
    CHECK(!ini.Get("NOPE", "WIDTH").has_value());
}

TEST(Ini_CommentLinesAreIgnored) {
    auto ini = IniFile::Parse("; top comment\n# hash comment\n[A]\n;K1=1\n#K2=2\n  ; indented\nK3=3\n");
    CHECK(!ini.Get("A", "K1").has_value());
    CHECK(!ini.Get("A", ";K1").has_value());
    CHECK(!ini.Get("A", "K2").has_value());
    CHECK(ini.Get("A", "K3") == std::optional<std::string>("3"));
}

TEST(Ini_InlineSemicolonEndsValue) {
    auto ini = IniFile::Parse("[FSR]\nACTIVE=0 ; Active; 1 or 0\nOLD_IMPLEMENTATION=3; DLSS\nNAME=a b c\n");
    CHECK(ini.Get("FSR", "ACTIVE") == std::optional<std::string>("0"));
    CHECK(ini.Get("FSR", "OLD_IMPLEMENTATION") == std::optional<std::string>("3"));
    CHECK(ini.Get("FSR", "NAME") == std::optional<std::string>("a b c"));
}

TEST(Ini_NamesAreCaseInsensitive) {
    auto ini = IniFile::Parse("[Compatibility]\nOld_SwapChain=1\n");
    CHECK(ini.Get("COMPATIBILITY", "OLD_SWAPCHAIN") == std::optional<std::string>("1"));
    CHECK(ini.Get("compatibility", "old_swapchain") == std::optional<std::string>("1"));
}

TEST(Ini_LastDuplicateWins) {
    auto ini = IniFile::Parse("[A]\nK=1\nK=2\n[B]\nX=0\n[a]\nk=3\n");
    CHECK(ini.Get("A", "K") == std::optional<std::string>("3"));
    CHECK(ini.Get("B", "X") == std::optional<std::string>("0"));
}

TEST(Ini_BomAndCrlf) {
    auto ini = IniFile::Parse("\xEF\xBB\xBF[A]\r\nK=1\r\nL = two \r\n");
    CHECK(ini.Get("A", "K") == std::optional<std::string>("1"));
    CHECK(ini.Get("A", "L") == std::optional<std::string>("two"));
}

TEST(Ini_EmptyValueIsPresent) {
    auto ini = IniFile::Parse("[A]\nK=\nJ= ; only a comment\nNOEQUALS\n");
    CHECK(ini.Get("A", "K") == std::optional<std::string>(""));
    CHECK(ini.Get("A", "J") == std::optional<std::string>(""));
    CHECK(!ini.Get("A", "NOEQUALS").has_value());
}

TEST(Ini_LoadMissingAndExisting) {
    TempDir dir(L"ini");
    CHECK(!IniFile::Load(dir.Str() + L"\\missing.ini").has_value());
    auto p = dir.Write(L"cfg\\x.ini", "[S]\nK=5\n");
    auto ini = IniFile::Load(p.wstring());
    REQUIRE(ini.has_value());
    CHECK(ini->Get("S", "K") == std::optional<std::string>("5"));
}

TEST(Ini_AllListsEverySectionInLowerCase) {
    const auto ini = IniFile::Parse("[Sound]\nA=1\nb=2\n[light]\nC=x\n");
    CHECK_EQ(ini.All().size(), 2u);
    CHECK_EQ(ini.All().at("sound").size(), 2u);
    CHECK(ini.All().at("light").at("c") == "x");
}

TEST(Ini_ToInt) {
    CHECK(ToInt(std::string("42")) == std::optional<long long>(42));
    CHECK(ToInt(std::string("  7  ")) == std::optional<long long>(7));
    CHECK(ToInt(std::string("\t-3 ")) == std::optional<long long>(-3));
    CHECK(ToInt(std::string("+5")) == std::optional<long long>(5));
    CHECK(ToInt(std::string("0")) == std::optional<long long>(0));
    CHECK(!ToInt(std::string("abc")).has_value());
    CHECK(!ToInt(std::string("12abc")).has_value());
    CHECK(!ToInt(std::string("1 2")).has_value());
    CHECK(!ToInt(std::string("1.5")).has_value());
    CHECK(!ToInt(std::string("")).has_value());
    CHECK(!ToInt(std::string("   ")).has_value());
    CHECK(!ToInt(std::string("-")).has_value());
    CHECK(!ToInt(std::string("+-5")).has_value());
    CHECK(!ToInt(std::string("--5")).has_value());
    CHECK(!ToInt(std::string("99999999999999999999999")).has_value());
    CHECK(!ToInt(std::nullopt).has_value());
}

// ---------------------------------------------------------------- SetIniKeys (what the settings row saves)

TEST(IniEdit_ReplacesValuesAndKeepsEveryOtherByte) {
    const std::string text =
        "\xEF\xBB\xBF; sotf-dlssg settings\r\n"
        "[light]\r\n"
        "enabled=1\r\n"
        "fireflies = 1 ; set by the installer\r\n"
        "  Camera_Flip_Handedness=0\r\n"
        "hotkey=ctrl+f10\r\n"
        "\r\n"
        "[other]\r\n"
        "fireflies=1\r\n";
    const std::string out =
        SetIniKeys(text, "light", {{"fireflies", "0"}, {"camera_flip_handedness", "1"}});
    const std::string expected =
        "\xEF\xBB\xBF; sotf-dlssg settings\r\n"
        "[light]\r\n"
        "enabled=1\r\n"
        "fireflies = 0 ; set by the installer\r\n"
        "  Camera_Flip_Handedness=1\r\n"
        "hotkey=ctrl+f10\r\n"
        "\r\n"
        "[other]\r\n"
        "fireflies=1\r\n";
    if (out != expected) std::printf("  got:\n%s\n", out.c_str());
    CHECK(out == expected);
}

// Missing keys go under the section, after its last key line, with the
// file's own line ending; comment and blank lines after it stay where they are.
TEST(IniEdit_AppendsMissingKeysUnderTheSection) {
    const std::string text =
        "; written by run-testapp.ps1\r\n"
        "[light]\r\n"
        "proxy_without_fg=1\r\n"
        "; the end of the section\r\n"
        "\r\n"
        "[later]\r\n"
        "x=1\r\n";
    const std::string out = SetIniKeys(
        text, "light", {{"fireflies", "0"}, {"camera_flip_handedness", "1"}, {"night_mood", "0"}});
    const std::string expected =
        "; written by run-testapp.ps1\r\n"
        "[light]\r\n"
        "proxy_without_fg=1\r\n"
        "fireflies=0\r\n"
        "camera_flip_handedness=1\r\n"
        "night_mood=0\r\n"
        "; the end of the section\r\n"
        "\r\n"
        "[later]\r\n"
        "x=1\r\n";
    if (out != expected) std::printf("  got:\n%s\n", out.c_str());
    CHECK(out == expected);
    const IniFile ini = IniFile::Parse(out);
    CHECK(ini.Get("light", "night_mood") == std::optional<std::string>("0"));
    CHECK(ini.Get("later", "x") == std::optional<std::string>("1"));
}

TEST(IniEdit_AnEmptySectionGetsTheKeysRightAfterItsHeader) {
    CHECK(SetIniKeys("[light]\r\n[x]\r\n", "light", {{"a", "1"}}) == "[light]\r\na=1\r\n[x]\r\n");
    // No newline at the end of the file: one is added before the new line.
    CHECK(SetIniKeys("[light]\r\nk=2", "light", {{"a", "1"}}) == "[light]\r\nk=2\r\na=1\r\n");
}

TEST(IniEdit_AddsTheSectionWhenMissing) {
    CHECK(SetIniKeys("", "light", {{"a", "1"}, {"b", "0"}}) == "[light]\r\na=1\r\nb=0\r\n");
    CHECK(SetIniKeys("[x]\r\ny=1\r\n", "light", {{"a", "1"}}) == "[x]\r\ny=1\r\n[light]\r\na=1\r\n");
    CHECK(SetIniKeys("[x]\r\ny=1", "light", {{"a", "1"}}) == "[x]\r\ny=1\r\n[light]\r\na=1\r\n");
}

TEST(IniEdit_AnLfFileKeepsLf) {
    CHECK(SetIniKeys("[light]\nk=2\n", "light", {{"k", "3"}, {"a", "1"}}) == "[light]\nk=3\na=1\n");
}

// The reader takes the last of repeated keys (and merges repeated
// sections), so every occurrence is rewritten, and none is added.
TEST(IniEdit_EveryOccurrenceOfAKeyIsRewritten) {
    const std::string out =
        SetIniKeys("[light]\r\nk=1\r\n[x]\r\nk=5\r\n[LIGHT]\r\nk=2\r\n", "light", {{"k", "9"}});
    CHECK(out == "[light]\r\nk=9\r\n[x]\r\nk=5\r\n[LIGHT]\r\nk=9\r\n");
    CHECK(IniFile::Parse(out).Get("light", "k") == std::optional<std::string>("9"));
}

// Comment lines that look like keys are comments to the reader and stay; a
// section without key lines gets the new key right after its header.
TEST(IniEdit_CommentedKeysAreNotTouched) {
    const std::string out = SetIniKeys("[light]\r\n;k=1\r\n# k=1\r\n", "light", {{"k", "0"}});
    CHECK(out == "[light]\r\nk=0\r\n;k=1\r\n# k=1\r\n");
}

TEST(IniEdit_AnEmptyValueIsFilledIn) {
    CHECK(SetIniKeys("[light]\r\nk=\r\nj= ; note\r\n", "light", {{"k", "1"}, {"j", "0"}}) ==
          "[light]\r\nk=1\r\nj= 0; note\r\n");
}

TEST(IniEdit_WriteIniKeysReplacesTheFileThroughANewFile) {
    TempDir dir(L"ini_write");
    const auto path = dir.Write(L"sotf-complete.ini", "[light]\r\nfireflies=1\r\nlog_level=debug\r\n");
    std::string err;
    REQUIRE(WriteIniKeys(path.wstring(), "light", {{"fireflies", "0"}, {"night_mood", "1"}}, &err));
    CHECK(ReadAll(path) == "[light]\r\nfireflies=0\r\nlog_level=debug\r\nnight_mood=1\r\n");
    CHECK(GetFileAttributesW((path.wstring() + L".new").c_str()) == INVALID_FILE_ATTRIBUTES);
}

TEST(IniEdit_WriteIniKeysCreatesAMissingFile) {
    TempDir dir(L"ini_write_new");
    const std::wstring path = dir.Str() + L"\\sub\\sotf-complete.ini";
    std::string err;
    REQUIRE(WriteIniKeys(path, "light", {{"fireflies", "1"}}, &err));
    CHECK(ReadAll(path) == "[light]\r\nfireflies=1\r\n");
}

TEST(IniEdit_WriteIniKeysReportsAnUnwritableTarget) {
    TempDir dir(L"ini_write_fail");
    // A directory where the file should be: the rename cannot replace it.
    const std::wstring path = dir.Str() + L"\\sotf-complete.ini";
    REQUIRE(CreateDirectoryW(path.c_str(), nullptr));
    std::string err;
    CHECK(!WriteIniKeys(path, "light", {{"fireflies", "1"}}, &err));
    CHECK(!err.empty());
    CHECK(GetFileAttributesW((path + L".new").c_str()) == INVALID_FILE_ATTRIBUTES);
}

// What a game folder does that only an administrator may write to.
TEST(IniEdit_WriteIniKeysTellsAProtectedFolderFromOtherTrouble) {
    TempDir dir(L"ini_write_protected");
    const std::wstring path = dir.Write(L"a.ini", "[light]\r\nfireflies=0\r\n").wstring();
    std::string err;
    bool folderRefuses = true;
    SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_READONLY);
    CHECK(!WriteIniKeys(path, "light", {{"fireflies", "1"}}, &err, &folderRefuses));
    CHECK(!folderRefuses);  // only this file
    SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_NORMAL);
    // Creating a file where a folder stands is denied like in a protected one.
    REQUIRE(CreateDirectoryW((path + L".new").c_str(), nullptr));
    CHECK(!WriteIniKeys(path, "light", {{"fireflies", "1"}}, &err, &folderRefuses));
    CHECK(folderRefuses);
    RemoveDirectoryW((path + L".new").c_str());
    CHECK(WriteIniKeys(path, "light", {{"fireflies", "1"}}, &err, &folderRefuses));
    CHECK(!folderRefuses);
}

// A key that is there twice, also in a second section of the same name: every
// occurrence gets the value, so whichever the reader takes is right.
TEST(IniEdit_WriteIniKeysSetsEveryRepeat) {
    TempDir dir(L"ini_write_repeat");
    const auto path = dir.Write(L"sotf-complete.ini",
                                "[light]\r\nglow=0\r\n; a comment\r\nGLOW = 512 ; old\r\n[other]\r\nglow=512\r\n"
                                "[Light]\r\nglow=1024\r\n");
    std::string err;
    REQUIRE(WriteIniKeys(path.wstring(), "light", {{"glow", "auto"}}, &err));
    CHECK(ReadAll(path) ==
          "[light]\r\nglow=auto\r\n; a comment\r\nGLOW = auto ; old\r\n[other]\r\nglow=512\r\n"
          "[Light]\r\nglow=auto\r\n");
}

// A file saved as UTF-16 (Notepad's "Unicode"), or anything else with NUL
// bytes, is not text the key-level edit understands: appending UTF-8 lines to
// it would leave a file of two encodings. It is refused and left as it was.
TEST(IniEdit_WriteIniKeysRefusesAUtf16File) {
    TempDir dir(L"ini_write_utf16");
    const auto utf16 = [](const std::string& ascii, bool bigEndian) {
        std::string out = bigEndian ? "\xFE\xFF" : "\xFF\xFE";
        for (char c : ascii) {
            if (bigEndian) out.push_back('\0');
            out.push_back(c);
            if (!bigEndian) out.push_back('\0');
        }
        return out;
    };
    const std::string ascii = "[light]\r\nfireflies=1\r\n";
    const std::string nul = ascii + std::string(1, '\0') + "\r\n";
    for (const std::string& text : {utf16(ascii, false), utf16(ascii, true), nul}) {
        const auto path = dir.Write(L"sotf-complete.ini", text);
        std::string err;
        CHECK(!WriteIniKeys(path.wstring(), "light", {{"fireflies", "0"}}, &err));
        if (err.find("not UTF-8") == std::string::npos) std::printf("  error: %s\n", err.c_str());
        CHECK(err.find("not UTF-8") != std::string::npos);
        CHECK(ReadAll(path) == text);
        CHECK(GetFileAttributesW((path.wstring() + L".new").c_str()) == INVALID_FILE_ATTRIBUTES);
    }
}
