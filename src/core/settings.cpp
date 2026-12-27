#include "settings.h"

#include <windows.h>

#include <cctype>
#include <cstring>
#include <map>
#include <set>

#include "diag_util.h"
#include "ini.h"

namespace sc::settings {
namespace {

struct State {
    std::wstring path;
    FILETIME stamp{};
    double nextLook = 0;
    bool changed = false;
    std::map<const Feature*, Mode> modes;
    std::map<std::string, IniKeyValues> waiting;  // section -> values to write
    double writeAt = -1;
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

void ReadOptions(const IniFile& ini, const OptionOwner& owner) {
    for (OptionBase* o : owner.Options()) {
        const std::string key = owner.IniKey(*o);
        o->Reset();
        const auto value = ini.Get(owner.Section(), key);
        if (value && (!value->empty() || o->Type() == OptionType::kText) && !o->Set(*value))
            WarnOnce(std::string("[") + owner.Section() + "] " + key + "=" + *value + " is not one of " + o->Range() +
                     "; using " + o->Default());
    }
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
        Mode mode = f->Info().mode;
        const auto value = ini.Get(f->Section(), f->Id());
        if (value && !value->empty() && !ParseMode(*value, &mode) && f->SetFromText(*value)) {
            mode = Mode::kOn;
        } else if (value && !value->empty() && !ParseMode(*value, &mode)) {
            WarnOnce(std::string("[") + f->Section() + "] " + f->Id() + "=" + *value + " is not on, off or auto");
        }
        S().modes[f] = mode;
        ReadOptions(ini, *f);
    }
    for (const auto& [section, keys] : ini.All()) {
        const auto at = known.find(section);
        for (const auto& [key, value] : keys)
            if (at == known.end() || !at->second.count(key))
                WarnOnce("[" + section + "] " + key + " is not a setting of this version");
    }
    LogSetLevel(Get().debugLog ? LogLevel::Debug : LogLevel::Info);
    S().changed = true;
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

void WriteOptions(std::string* out, const OptionOwner& owner) {
    for (const OptionBase* o : owner.Options()) {
        Comment(out, Sentence(o->Title().en) + " " + o->Range() + ", default " + o->Default());
        *out += owner.IniKey(*o) + "=" + o->Default() + "\n";
    }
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

const char* ModeText(Mode mode) { return mode == Mode::kOn ? "on" : mode == Mode::kOff ? "off" : "auto"; }

bool ParseMode(std::string_view text, Mode* mode) {
    std::string s(text);
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (s == "on" || s == "1" || s == "true") {
        *mode = Mode::kOn;
    } else if (s == "off" || s == "0" || s == "false") {
        *mode = Mode::kOff;
    } else if (s == "auto") {
        *mode = Mode::kAuto;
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

bool Open(const std::wstring& path) {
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
    const auto ini = IniFile::Load(path);
    Stamp(path, &S().stamp);
    if (!ini) LOGW("settings: %s cannot be read; every value has its default", ToUtf8(path).c_str());
    Apply(ini ? *ini : IniFile());
    return ini.has_value();
}

bool Poll(double now) {
    State& s = S();
    if (!s.waiting.empty()) {
        if (s.writeAt < 0) {
            s.writeAt = now + 0.5;
        } else if (now >= s.writeAt) {
            Flush();
        }
    } else if (now >= s.nextLook) {
        s.nextLook = now + 1;
        FILETIME t{};
        if (!s.path.empty() && Stamp(s.path, &t) && CompareFileTime(&t, &s.stamp) != 0) {
            LOGI("settings: the file changed, reading it again");
            Read();
        }
    }
    const bool changed = s.changed;
    s.changed = false;
    return changed;
}

Mode ModeOf(const Feature& feature) {
    if (feature.Info().fixed) return Mode::kOn;
    const auto it = S().modes.find(&feature);
    return it == S().modes.end() ? feature.Info().mode : it->second;
}

void TryMode(Feature& feature, Mode mode) {
    S().modes[&feature] = mode;
    S().changed = true;
}

void SetMode(Feature& feature, Mode mode) {
    if (feature.Info().fixed) return;
    S().modes[&feature] = mode;
    Later(feature.Section(), feature.Id(), ModeText(mode));
}

bool SetOption(OptionBase& option, std::string_view value) {
    if (!option.Set(value)) return false;
    Later(option.Owner().Section(), option.Owner().IniKey(option), option.Get());
    return true;
}
void SetOption(OptionBase& option, double value) {
    option.SetNumber(value);
    Later(option.Owner().Section(), option.Owner().IniKey(option), option.Get());
}
void ResetToDefaults(Feature& feature) {
    SetMode(feature, feature.Info().mode);
    for (OptionBase* o : feature.Options()) SetOption(*o, o->Default());
}

void Flush() {
    State& s = S();
    if (!s.waiting.empty()) s.saving = Saving::kFine;
    for (const auto& [section, values] : s.waiting) {
        std::string error;
        bool folderRefuses = false;
        if (!s.path.empty() && !WriteIniKeys(s.path, section, values, &error, &folderRefuses)) {
            s.saving = folderRefuses ? Saving::kProtected : Saving::kFailed;
            WarnOnce("the file could not be written: " + error);
        }
    }
    s.waiting.clear();
    s.writeAt = -1;
    Stamp(s.path, &s.stamp);  // our own change is not news
}

Saving LastSaving() { return S().saving; }

std::string DefaultIni() {
    std::string out;
    Comment(&out, "Settings of sotf-complete " SC_VERSION ". The same values are on the mod's page in the game's "
                  "options. This file is read again whenever it changes, also while the game runs.");
    Comment(&out, "A feature is on, off or auto. auto means on, unless another mod that does the same is installed. "
                  "Delete a line, or the whole file, to get the default back.");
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
        std::string text = Sentence(info.title.en) + " " + Sentence(info.help.en) + " on | off | auto, default " +
                           ModeText(info.mode);
        if (!info.yields.empty()) text += "; auto is off with " + YieldNames(*f);
        if (info.kind == Kind::kHost) text += ". In co-op it works for everybody when the host has it, and only then";
        Comment(&out, text);
        out += std::string(f->Id()) + "=" + ModeText(info.mode) + "\n";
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
    for (Feature* f : Feature::All())
        for (OptionBase* o : f->Options()) o->Reset();
}

}  // namespace sc::settings
