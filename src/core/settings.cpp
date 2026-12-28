#include "settings.h"

#include <windows.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstring>
#include <future>
#include <map>
#include <set>
#include <utility>

#include "diag_util.h"
#include "ini.h"

namespace sc::settings {
namespace {

// How a write went, and the time stamp it left on the file.
constexpr double kMoment = 0.5;  // seconds after a change: a slider sends many values
constexpr double kTryAgain = 10;  // after a write that failed

struct Written {
    bool ok = false, folderRefuses = false;
    std::string error;
    FILETIME stamp{};
    bool otherHands = false;  // somebody had changed the file since it was read
    IniSections sections;     // what it was asked to write
};

struct State {
    std::wstring path;
    FILETIME stamp{};
    double nextLook = 0;
    bool changed = false;
    std::map<const Feature*, Mode> modes;  // as the ini has them
    Tier preset = Tier::kMedium;
    IniSections waiting;  // values to write
    double writeAt = -1;
    std::future<Written> writing;  // on a thread of its own
    Saving saving = Saving::kFine;
    std::set<std::string> warned;
    std::string gameLanguage;
};
State& S() {
    static auto* s = new State();
    return *s;
}

void WarnOnce(const std::string& text) {
    if (S().warned.insert(text).second) LOGW("settings: %s", text.c_str());
}

bool Stamp(const std::wstring& path, FILETIME* out) {
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &d)) return false;
    *out = d.ftLastWriteTime;
    return true;
}

// 0.1.0 had "auto" for every feature and for some options. It meant the default.
bool WasAuto(const std::string& value) { return _stricmp(value.c_str(), "auto") == 0; }

Mode DefaultMode(const Feature& feature) {
    return feature.Info().GoesByPreset() ? Mode::kPreset : feature.Info().mode;
}
bool OnWith(Tier preset, const FeatureInfo& info) { return preset >= info.from && preset <= info.upTo; }

void ReadOptions(const IniFile& ini, const OptionOwner& owner) {
    for (OptionBase* o : owner.Options()) {
        const std::string key = owner.IniKey(*o);
        o->Reset();
        const auto value = ini.Get(owner.Section(), key);
        if (value && (!value->empty() || o->Type() == OptionType::kText) && !o->Set(*value) && !WasAuto(*value))
            WarnOnce(std::string("[") + owner.Section() + "] " + key + "=" + *value + " is not one of " + o->Range() +
                     "; using " + o->Default());
    }
}

// Settings of earlier versions that another one has replaced. A player who has
// them in the file has done nothing wrong and is told nothing.
bool IsGone(const std::string& section, const std::string& key) {
    return section == "light" && key == "better_lighter.lighter_white";  // 0.1.0; now lighter_flame
}

void Apply(const IniFile& ini) {
    ReadOptions(ini, Get());
    // Every name the mod knows, to find the ones it does not.
    std::map<std::string, std::set<std::string>> known;
    const auto know = [&](const OptionOwner& owner) {
        auto& keys = known[owner.Section()];
        for (const OptionBase* o : owner.Options()) keys.insert(owner.IniKey(*o));
    };
    know(Get());
    for (Feature* f : Feature::All()) {
        know(*f);
        if (f->Info().fixed) continue;
        known[f->Section()].insert(f->Id());
        Mode mode = DefaultMode(*f);
        const auto value = ini.Get(f->Section(), f->Id());
        if (value && !value->empty() && !WasAuto(*value) && !ParseMode(*value, &mode)) {
            if (f->SetFromText(*value)) mode = Mode::kOn;
            else WarnOnce(std::string("[") + f->Section() + "] " + f->Id() + "=" + *value + " is not on or off");
        }
        if (mode == Mode::kPreset) mode = DefaultMode(*f);  // not every feature knows it
        S().modes[f] = mode;
        ReadOptions(ini, *f);
    }
    for (const auto& [section, keys] : ini.All()) {
        const auto at = known.find(section);
        for (const auto& [key, value] : keys)
            if ((at == known.end() || !at->second.count(key)) && !IsGone(section, key))
                WarnOnce("[" + section + "] " + key + " is not a setting of this version");
    }
    LogSetLevel(Get().debugLog ? LogLevel::Debug : LogLevel::Info);
    S().changed = true;
}

// A write is only done when the disk says so, and a hard disk takes 40 to 120 ms
// for that: a frame that everybody sees. So it happens on another thread. The
// values are valid all the while; only the file is late.
void StartWriting() {
    State& s = S();
    s.writeAt = -1;
    s.writing = std::async(std::launch::async, [path = s.path, read = s.stamp,
                                                sections = std::exchange(s.waiting, {})]() mutable {
        Written w;
        FILETIME found{};
        w.otherHands = Stamp(path, &found) && CompareFileTime(&found, &read) != 0;
        w.ok = path.empty() || WriteIniSections(path, sections, &w.error, &w.folderRefuses);
        Stamp(path, &w.stamp);
        w.sections = std::move(sections);
        return w;
    });
}

// A value that waits already is newer.
void WaitAgain(IniSections sections) {
    for (auto& [section, keys] : sections) {
        auto& list = S().waiting[section];
        for (auto& [key, value] : keys)
            if (std::none_of(list.begin(), list.end(), [&](const auto& w) { return w.first == key; }))
                list.emplace_back(key, std::move(value));
    }
}

// True when no write is under way. wait: until then.
bool WritingIsOver(bool wait) {
    State& s = S();
    if (!s.writing.valid()) return true;
    if (!wait && s.writing.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return false;
    Written w = s.writing.get();
    s.saving = w.ok ? Saving::kFine : w.folderRefuses ? Saving::kProtected : Saving::kFailed;
    if (!w.ok) {
        WarnOnce("the file could not be written: " + w.error);
        WaitAgain(std::move(w.sections));
    }
    // Our own change is not news. One that the player had made by hand just before
    // it is: both are in the file now, and Poll reads it.
    s.stamp = w.otherHands ? FILETIME{} : w.stamp;
    return true;
}

void Read() {
    Stamp(S().path, &S().stamp);
    if (const auto ini = IniFile::Load(S().path)) Apply(*ini);
}

void Later(const char* section, const std::string& key, const std::string& value) {
    auto& list = S().waiting[section];
    bool found = false;
    for (auto& [k, v] : list) {
        if (k != key) continue;
        v = value;
        found = true;
    }
    if (!found) list.emplace_back(key, value);
    S().writeAt = -1;  // Poll gives it a moment: a slider sends many values
    S().changed = true;
}

// Comment lines of at most 110 characters.
void Comment(std::string* out, const std::string& text) {
    constexpr size_t kWidth = 108;
    size_t pos = 0;
    while (pos < text.size()) {
        size_t end = text.size();
        if (end - pos > kWidth) {
            end = text.rfind(' ', pos + kWidth);
            if (end == std::string::npos || end <= pos) end = std::min(text.size(), pos + kWidth);
        }
        *out += "; " + text.substr(pos, end - pos) + "\n";
        pos = end;
        while (pos < text.size() && text[pos] == ' ') ++pos;
    }
}

constexpr const char* kPresets[] = {"low", "medium", "high", "ultra"};

void WriteOptions(std::string* out, const OptionOwner& owner) {
    for (const OptionBase* o : owner.Options()) {
        std::string text = Sentence(o->Title().en) + " " + o->Range();
        if (o->Varies()) {
            text += " | preset, default preset:";
            for (int i = 0; i < 4; ++i)
                text += std::string(i > 0 ? ", " : " ") + kPresets[i] + " " + o->DefaultFor(static_cast<Tier>(i));
        } else {
            text += ", default " + o->Default();
        }
        Comment(out, text);
        *out += owner.IniKey(*o) + "=" + (o->Varies() ? OptionBase::kByPreset : o->Default()) + "\n";
    }
}

// "on from high up", "on up to low", "on from medium to high"
std::string PresetRange(const FeatureInfo& info) {
    const std::string from = kPresets[static_cast<int>(info.from)], upTo = kPresets[static_cast<int>(info.upTo)];
    if (info.from == info.upTo) return "on with " + from;
    if (info.upTo == Tier::kUltra) return "on from " + from + " up";
    return info.from == Tier::kLow ? "on up to " + upTo : "on from " + from + " to " + upTo;
}

}  // namespace

General& Get() {
    static auto* general = new General();
    return *general;
}

const char* Say(const Text& text) {
    const int chosen = Get().language;
    static const bool windows = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_RUSSIAN;
    const std::string& game = S().gameLanguage;
    const bool russian = game.empty() ? windows : game.starts_with("ru");
    return chosen == 2 || (chosen == 0 && russian) ? text.ru : text.en;
}

void SetGameLanguage(std::string_view code) { S().gameLanguage = code; }

const char* ModeText(Mode mode) {
    switch (mode) {
        case Mode::kOff: return "off";
        case Mode::kOn: return "on";
        case Mode::kAlways: return "always";
        case Mode::kPreset: return OptionBase::kByPreset;
    }
    return "";
}

bool ParseMode(std::string_view text, Mode* mode) {
    std::string s(text);
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (s == "on" || s == "1" || s == "true") {
        *mode = Mode::kOn;
    } else if (s == "off" || s == "0" || s == "false") {
        *mode = Mode::kOff;
    } else if (s == "always") {
        *mode = Mode::kAlways;
    } else if (s == OptionBase::kByPreset) {
        *mode = Mode::kPreset;
    } else {
        return false;
    }
    return true;
}

std::string Sentence(std::string text) {
    if (!text.empty() && text.back() != '.') text += '.';
    return text;
}

std::string YieldNames(const Feature& feature, const char* lastWord) {
    const auto name = [](const char* id) -> std::string {
        if (!std::strcmp(id, compat::kSoundPhysics)) return "Sound Physics SOTF";
        if (!std::strcmp(id, compat::kMoreThanLittleThings)) return "More Than Little things";
        if (!std::strcmp(id, compat::kHideHud)) return "HideHUD";
        if (!std::strcmp(id, compat::kRealFog)) return "RealFog";
        if (!std::strcmp(id, compat::kRealWeather)) return "RealWeather";
        if (!std::strcmp(id, compat::kRealisticSeasons)) return "Realistic Seasons";
        if (!std::strcmp(id, compat::kFasterInventoryPanning)) return "Faster Inventory Panning";
        return id;
    };
    std::string out;
    const auto& list = feature.Info().yields;
    for (size_t i = 0; i < list.size(); ++i) {
        if (i > 0) out += i + 1 == list.size() ? std::string(" ") + lastWord + " " : ", ";
        out += name(list[i]);
    }
    return out;
}

namespace {

constexpr std::string_view kHeading = "; Settings of sotf-complete ";

// Our own file, but of another version: its comments may name options that are
// gone, or words that nobody reads any more.
bool OfAnotherVersion(const std::string& text) {
    const size_t at = text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;
    return text.compare(at, kHeading.size(), kHeading) == 0 &&
           text.compare(at + kHeading.size(), std::strlen(SC_VERSION ". "), SC_VERSION ". ") != 0;
}

// 0.1.0 had one default for every computer and wrote it into the file. Where the
// presets decide today, that one was no choice of the player's.
void ForgetFirstDefaults(const std::string& text) {
    if (text.find(std::string(kHeading) + "0.1.0. ") == text.npos) return;
    for (const Feature* f : Feature::All())
        for (OptionBase* o : f->Options())
            if (o->Varies() && !o->GoesByPreset() && o->Get() == o->DefaultFor(Tier::kMedium)) o->Reset();
}

// Today's file with the player's values, which Apply has just read. The old
// one goes into the folder of the logs. When none can be written it is as good.
void Renew(const std::string& before, const IniFile& old) {
    std::string text = DefaultIni();
    const auto put = [&](const char* section, const std::string& key, const std::string& value) {
        text = SetIniKeys(text, section, {{key, value}});
    };
    const auto options = [&](const OptionOwner& owner) {
        for (const OptionBase* o : owner.Options())
            if (o->Varies() ? !o->GoesByPreset() : o->Get() != o->Default())
                put(owner.Section(), owner.IniKey(*o), o->Stored());
    };
    options(Get());
    for (const Feature* f : Feature::All()) {
        if (f->Info().fixed) continue;
        // A developer's switch may have a word of its own for on.
        const auto value = f->Info().hidden ? old.Get(f->Section(), f->Id()) : std::nullopt;
        if (value) put(f->Section(), f->Id(), *value);
        else if (StoredMode(*f) != DefaultMode(*f)) put(f->Section(), f->Id(), ModeText(StoredMode(*f)));
        options(*f);
    }
    const std::wstring& path = S().path;
    std::string error;
    if (WriteText(path.substr(0, path.find_last_of(L"\\/") + 1) + L"logs\\settings-before-the-update.ini", before, &error) &&
        WriteText(path, text, &error))
        LOGI("settings: the file was of another version and is now of this one, with the same values");
    else LOGW("settings: the file of another version stays: %s", error.c_str());
}

}  // namespace

bool Open(const std::wstring& path) {
    WritingIsOver(true);
    S().path = path;
    S().waiting.clear();
    S().saving = Saving::kFine;
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) {
        const size_t sep = path.find_last_of(L"\\/");
        if (sep != std::wstring::npos) CreateDirectoryW(path.substr(0, sep).c_str(), nullptr);
        const HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f != INVALID_HANDLE_VALUE) {
            const std::string text = DefaultIni();
            DWORD written = 0;
            WriteFile(f, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
            CloseHandle(f);
        } else {
            const DWORD code = GetLastError();
            S().saving = code == ERROR_ACCESS_DENIED || code == ERROR_WRITE_PROTECT ? Saving::kProtected : Saving::kFailed;
        }
    }
    const auto text = ReadText(path);
    if (!text) LOGW("settings: %s cannot be read; every value has its default", ToUtf8(path).c_str());
    const IniFile ini = text ? IniFile::Parse(*text) : IniFile();
    Apply(ini);
    if (text && OfAnotherVersion(*text)) {
        ForgetFirstDefaults(*text);
        Renew(*text, ini);
    }
    Stamp(path, &S().stamp);
    return text.has_value();
}

bool Poll(double now) {
    State& s = S();
    if (WritingIsOver(false)) {  // or what has changed since waits for the next write
        const bool refused = s.saving != Saving::kFine;
        if (!s.waiting.empty() && s.writeAt < 0) s.writeAt = now + (refused ? kTryAgain : kMoment);
        if (!s.waiting.empty() && now >= s.writeAt) {
            StartWriting();
        } else if ((s.waiting.empty() || refused) && now >= s.nextLook) {
            s.nextLook = now + 1;
            FILETIME t{};
            if (!s.path.empty() && Stamp(s.path, &t) && CompareFileTime(&t, &s.stamp) != 0) {
                LOGI("settings: the file changed, reading it again");
                s.waiting.clear();  // the player has it their way by hand
                Read();
            }
        }
    }
    const bool changed = s.changed;
    s.changed = false;
    return changed;
}

Mode StoredMode(const Feature& feature) {
    if (feature.Info().fixed) return Mode::kOn;
    const auto it = S().modes.find(&feature);
    return it == S().modes.end() ? DefaultMode(feature) : it->second;
}

Mode ModeOf(const Feature& feature) {
    const Mode mode = StoredMode(feature);
    if (mode != Mode::kPreset) return mode;
    return OnWith(S().preset, feature.Info()) ? Mode::kOn : Mode::kOff;
}

void TryMode(Feature& feature, Mode mode) {
    S().modes[&feature] = mode;
    S().changed = true;
}

void SetMode(Feature& feature, Mode mode) {
    if (feature.Info().fixed) return;
    if (feature.Info().GoesByPreset() && mode == (OnWith(S().preset, feature.Info()) ? Mode::kOn : Mode::kOff))
        mode = Mode::kPreset;
    S().modes[&feature] = mode;
    Later(feature.Section(), feature.Id(), ModeText(mode));
}

bool SetOption(OptionBase& option, std::string_view value) {
    if (!option.Set(value)) return false;
    Later(option.Owner().Section(), option.Owner().IniKey(option), option.Stored());
    return true;
}
void SetOption(OptionBase& option, double value) {
    option.SetNumber(value);
    Later(option.Owner().Section(), option.Owner().IniKey(option), option.Stored());
}
void ResetToDefaults(Feature& feature) {
    SetMode(feature, DefaultMode(feature));
    for (OptionBase* o : feature.Options()) SetOption(*o, o->Varies() ? OptionBase::kByPreset : o->Default());
}

bool UsePreset(Tier tier) {
    if (tier == S().preset) return false;
    S().preset = tier;
    for (const Feature* f : Feature::All()) OptionBase::UsePreset(tier, f->Options());
    return true;
}
Tier Preset() { return S().preset; }

void ChoosePreset(int quality) {
    SetOption(Get().quality, quality);
    for (Feature* f : Feature::All()) {
        if (f->Info().GoesByPreset() && StoredMode(*f) != Mode::kPreset) SetMode(*f, Mode::kPreset);
        for (OptionBase* o : f->Options())
            if (o->Varies() && !o->GoesByPreset()) SetOption(*o, OptionBase::kByPreset);
    }
}

bool OwnValue(const Feature& feature) {
    if (feature.Info().hidden) return false;
    if (feature.Info().GoesByPreset() && (ModeOf(feature) != Mode::kOff) != OnWith(S().preset, feature.Info())) return true;
    for (const OptionBase* o : feature.Options())
        if (o->Varies() && o->Get() != o->Default()) return true;
    return false;
}
bool OwnValues() {
    for (const Feature* f : Feature::All())
        if (OwnValue(*f)) return true;
    return false;
}

void Save() {
    if (S().waiting.empty()) return;
    if (WritingIsOver(false)) StartWriting();
    else S().writeAt = 0;  // the next Poll after it
}

void Flush() {
    WritingIsOver(true);
    if (S().waiting.empty()) return;
    StartWriting();
    WritingIsOver(true);
}

Saving LastSaving() { return S().saving; }

std::string DefaultIni() {
    std::string out;
    Comment(&out, std::string(kHeading.substr(2)) + SC_VERSION ". The same values are on the mod's page in the game's "
                  "options. This file is read again whenever it changes, also while the game runs.");
    Comment(&out, "A feature is on or off. Where it says preset, the quality preset decides: low, medium, high or "
                  "ultra. Delete a line, or the whole file, to get the default back.");
    out += "\n[general]\n";
    WriteOptions(&out, Get());
    const char* section = "";
    for (const Feature* f : Feature::All()) {
        if (f->Info().hidden || f->Info().fixed) continue;
        if (std::strcmp(section, f->Section()) != 0) {
            section = f->Section();
            out += std::string("\n[") + section + "]\n";
        } else {
            out += "\n";
        }
        const FeatureInfo& info = f->Info();
        std::string text = Sentence(info.title.en) + " " + Sentence(info.help.en) + " on | off";
        if (!info.yields.empty()) text += " | always";
        if (info.GoesByPreset()) text += " | preset";
        text += std::string(", default ") + ModeText(DefaultMode(*f));
        if (info.GoesByPreset()) text += ": " + PresetRange(info);
        if (!info.yields.empty())
            text += "; on leaves it to " + YieldNames(*f) + " when that is installed, always does not";
        if (info.kind == Kind::kHost) text += ". In co-op it works for everybody when the host has it, and only then";
        Comment(&out, text);
        out += std::string(f->Id()) + "=" + ModeText(DefaultMode(*f)) + "\n";
        WriteOptions(&out, *f);
    }
    // Notepad of older Windows needs CRLF.
    std::string crlf;
    for (char c : out) {
        if (c == '\n') crlf += '\r';
        crlf += c;
    }
    return crlf;
}

void ForgetForTest() {
    S() = State();
    for (OptionBase* o : Get().Options()) o->Reset();
    for (Feature* f : Feature::All()) {
        OptionBase::UsePreset(S().preset, f->Options());
        for (OptionBase* o : f->Options()) o->Reset();
    }
}

}  // namespace sc::settings
