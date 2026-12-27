#pragma once
// <game>\sotf-complete\sotf-complete.ini, and what the player changes in the
// game. Both ways lead to the same Option objects.
//
// The file is read again when it changes on disk. A name it has and the mod
// does not is reported in the log once. Every value it lacks has its default.
#include <string>

#include "feature.h"

namespace sc::settings {

// [general]
struct General final : OptionOwner {
    General() : OptionOwner("general", "") {}
    Option<bool> enabled{this, "enabled", true, {"The whole mod", "Весь мод"}};
    Choice quality{this, "quality", 0, {"auto", "low", "medium", "high"},
                   {"How much the mod may cost; auto watches the frame rate",
                    "Сколько мод может тратить; auto следит за частотой кадров"}};
    Choice language{this, "language", 0, {"auto", "en", "ru"},
                    {"Language of the settings page", "Язык страницы настроек"}};
    Option<bool> debugLog{this, "debug_log", false, {"Write more into the log", "Писать в журнал подробнее"}};
};
General& Get();

// Reads the file; writes the default one first when there is none.
bool Open(const std::wstring& path);
// Looks at the file's time stamp about once a second and writes changes made
// in the game. True when values changed since the last call, from either side.
bool Poll(double now);

Mode ModeOf(const Feature& feature);
// Changes made in the game: valid at once, in the file a moment later.
void SetMode(Feature& feature, Mode mode);
// The same for now only: not written, and gone when the file is read again.
void TryMode(Feature& feature, Mode mode);
bool SetOption(OptionBase& option, std::string_view value);
void SetOption(OptionBase& option, double value);
void ResetToDefaults(Feature& feature);
void Flush();  // write what is waiting now
// How the last change went into the file. A change that did not is valid until
// the game closes.
enum class Saving {
    kFine,
    kProtected,  // the game folder takes no file from this account
    kFailed,     // anything else; the log says what
};
Saving LastSaving();

// The text in the player's language: [general] language, or with auto that of
// the game, or as long as nobody has said which that is, that of Windows.
const char* Say(const Text& text);
// The game's language as its own settings name it: "ru", "en-US".
void SetGameLanguage(std::string_view code);

const char* ModeText(Mode mode);
bool ParseMode(std::string_view text, Mode* mode);

// The whole default file, with a comment for every value. sc_write_ini writes
// it at build time, so that the shipped file always matches the code.
std::string DefaultIni();

// The mods a feature is left to: "RealFog or RealWeather". `lastWord` stands
// before the last of them.
std::string YieldNames(const Feature& feature, const char* lastWord = "or");
// With a full stop at its end, whether it had one or not.
std::string Sentence(std::string text);

void ForgetForTest();

}  // namespace sc::settings
