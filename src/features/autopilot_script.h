#pragma once
// The text of an autopilot script, taken apart. Without the game, so that it
// can be tested by itself.
//
// One command per line, words separated by spaces, "two words" in quotes, '#'
// starts a comment. "loop N" ... "end" repeats what is between; "include FILE"
// puts another script there. Both are unrolled when the script is read, so a
// mistake is found before anything runs.
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace sc::autopilot {

struct Command {
    std::string file;
    int line = 0;
    bool mayFail = false;   // "try ...": a failure is logged and the script goes on
    double within = 0;      // "within SECONDS ...": instead of the command's own limit
    std::vector<std::string> words;  // the command itself first, in lower case
    std::string Text() const;
};

// Gives the text of a file in the script's folder.
using ReadFile = std::function<std::optional<std::string>(const std::string& name)>;

// false with "file:line: reason" in *error.
bool ParseScript(const std::string& name, const ReadFile& read, std::vector<Command>* out, std::string* error);

// "14", "14:30" or "14.5" as hours, 0 to 24.
std::optional<double> ParseHour(const std::string& text);
std::optional<double> ParseNumber(const std::string& text);
// A plain file name or a path below the folder: no "..", no drive.
bool SafeName(const std::string& name);

// What "fps" writes down about the frame times it saw, in milliseconds.
struct FrameStats {
    size_t frames = 0;
    double meanMs = 0;
    double meanFps = 0;
    double lowFps = 0;    // the mean of the slowest hundredth of the frames
    double worstMs = 0;
};
FrameStats Summarize(std::vector<float> milliseconds);

}  // namespace sc::autopilot
