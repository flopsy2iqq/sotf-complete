#include "autopilot_script.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <numeric>
#include <sstream>

namespace sc::autopilot {
namespace {

constexpr int kDepth = 8;             // includes and loops inside each other
constexpr size_t kMostCommands = 20000;

struct Failure {
    std::string what;
};

[[noreturn]] void Fail(const std::string& file, int line, const std::string& why) {
    throw Failure{file + ":" + std::to_string(line) + ": " + why};
}

std::string Lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::vector<std::string> Words(const std::string& line, const std::string& file, int number) {
    std::vector<std::string> words;
    size_t i = 0;
    while (i < line.size()) {
        const char c = line[i];
        if (std::isspace(static_cast<unsigned char>(c))) {
            ++i;
        } else if (c == '#') {
            break;
        } else if (c == '"') {
            const size_t end = line.find('"', i + 1);
            if (end == std::string::npos) Fail(file, number, "a quote is not closed");
            words.push_back(line.substr(i + 1, end - i - 1));
            i = end + 1;
        } else {
            size_t end = i;
            while (end < line.size() && !std::isspace(static_cast<unsigned char>(line[end])) && line[end] != '#') ++end;
            words.push_back(line.substr(i, end - i));
            i = end;
        }
    }
    return words;
}

struct Parser {
    const ReadFile& read;
    std::vector<Command>& out;

    void File(const std::string& name, int depth, const std::string& from, int fromLine) {
        if (depth > kDepth) Fail(from, fromLine, "too many scripts inside each other");
        if (!SafeName(name)) Fail(from, fromLine, "\"" + name + "\" is not a file name in the script's folder");
        const auto text = read(name);
        if (!text) Fail(from, fromLine, "there is no " + name);
        std::vector<std::string> lines;
        std::istringstream in(*text);
        for (std::string line; std::getline(in, line);) lines.push_back(line);
        if (!lines.empty() && lines[0].starts_with("\xEF\xBB\xBF")) lines[0].erase(0, 3);
        const size_t end = Block(name, lines, 0, depth);
        if (end != lines.size()) Fail(name, static_cast<int>(end) + 1, "\"end\" without a loop");
    }

    // Reads up to the end of the file, or to the "end" of the loop it is in;
    // gives the number of that line.
    size_t Block(const std::string& name, const std::vector<std::string>& lines, size_t at, int depth) {
        for (; at < lines.size(); ++at) {
            const int number = static_cast<int>(at) + 1;
            Command c;
            c.file = name;
            c.line = number;
            c.words = Words(lines[at], name, number);
            while (!c.words.empty()) {
                const std::string first = c.words[0] = Lower(c.words[0]);
                if (first == "try") {
                    c.mayFail = true;
                    c.words.erase(c.words.begin());
                } else if (first == "within") {
                    const auto seconds = c.words.size() > 1 ? ParseNumber(c.words[1]) : std::nullopt;
                    if (!seconds || *seconds <= 0) Fail(name, number, "within SECONDS COMMAND");
                    c.within = *seconds;
                    c.words.erase(c.words.begin(), c.words.begin() + 2);
                } else {
                    break;
                }
                if (c.words.empty()) Fail(name, number, "there is no command after " + first);
            }
            if (c.words.empty()) continue;
            const std::string& first = c.words[0];
            if (first == "end") {
                return at;
            } else if (first == "loop") {
                const auto n = c.words.size() == 2 ? ParseNumber(c.words[1]) : std::nullopt;
                if (!n || *n < 1 || *n > 1000) Fail(name, number, "loop N, from 1 to 1000");
                if (depth >= kDepth) Fail(name, number, "too many loops inside each other");
                size_t end = at;
                for (int i = 0; i < static_cast<int>(*n); ++i) end = Block(name, lines, at + 1, depth + 1);
                if (end >= lines.size()) Fail(name, number, "the loop has no \"end\"");
                at = end;
            } else if (first == "include") {
                if (c.words.size() != 2) Fail(name, number, "include FILE");
                File(c.words[1], depth + 1, name, number);
            } else {
                out.push_back(std::move(c));
                if (out.size() > kMostCommands) Fail(name, number, "the script is too long");
            }
        }
        return at;
    }
};

}  // namespace

std::string Command::Text() const {
    std::string s;
    for (const std::string& w : words) {
        if (!s.empty()) s += ' ';
        s += w.find(' ') == std::string::npos ? w : "\"" + w + "\"";
    }
    return s;
}

bool ParseScript(const std::string& name, const ReadFile& read, std::vector<Command>* out, std::string* error) {
    std::vector<Command> list;
    try {
        Parser{read, list}.File(name, 0, name, 0);
    } catch (const Failure& f) {
        *error = f.what;
        return false;
    }
    *out = std::move(list);
    return true;
}

std::optional<double> ParseNumber(const std::string& text) {
    if (text.empty()) return std::nullopt;
    char* end = nullptr;
    const double v = std::strtod(text.c_str(), &end);
    if (*end || !std::isfinite(v)) return std::nullopt;
    return v;
}

std::optional<double> ParseHour(const std::string& text) {
    const size_t colon = text.find(':');
    const auto hour = ParseNumber(text.substr(0, colon));
    double value = hour.value_or(-1);
    if (colon != std::string::npos) {
        const auto minute = ParseNumber(text.substr(colon + 1));
        if (!minute || *minute < 0 || *minute >= 60) return std::nullopt;
        value += *minute / 60;
    }
    if (!hour || value < 0 || value > 24) return std::nullopt;
    return value;
}

bool SafeName(const std::string& name) {
    return !name.empty() && name.find("..") == std::string::npos && name.find(':') == std::string::npos &&
           name[0] != '\\' && name[0] != '/';
}

FrameStats Summarize(std::vector<float> ms) {
    FrameStats s;
    s.frames = ms.size();
    if (ms.empty()) return s;
    std::sort(ms.begin(), ms.end(), std::greater<>());
    s.worstMs = ms.front();
    s.meanMs = std::accumulate(ms.begin(), ms.end(), 0.0) / static_cast<double>(ms.size());
    const size_t slow = std::max<size_t>(1, ms.size() / 100);
    const double slowMs = std::accumulate(ms.begin(), ms.begin() + static_cast<std::ptrdiff_t>(slow), 0.0) /
                          static_cast<double>(slow);
    s.meanFps = s.meanMs > 0 ? 1000 / s.meanMs : 0;
    s.lowFps = slowMs > 0 ? 1000 / slowMs : 0;
    return s;
}

}  // namespace sc::autopilot
