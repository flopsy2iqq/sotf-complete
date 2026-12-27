#include "hardware.h"

#include <algorithm>
#include <cctype>
#include <cmath>

#include "bind.h"
#include "il2cpp_api.h"

namespace sc::hardware {
namespace {

SC_BINDINGS("hardware");
SC_CLASS(SystemInfo, "UnityEngine", "SystemInfo");
SC_METHOD(CardName, SystemInfo, "static System.String get_graphicsDeviceName()", Obj*());
SC_METHOD(CardMemory, SystemInfo, "static System.Int32 get_graphicsMemorySize()", int32_t());
SC_METHOD(ProcessorName, SystemInfo, "static System.String get_processorType()", Obj*());
SC_METHOD(Threads, SystemInfo, "static System.Int32 get_processorCount()", int32_t());
SC_METHOD(Memory, SystemInfo, "static System.Int32 get_systemMemorySize()", int32_t());
SC_CLASS(Screen, "UnityEngine", "Screen");
SC_METHOD(Width, Screen, "static System.Int32 get_width()", int32_t());
SC_METHOD(Height, Screen, "static System.Int32 get_height()", int32_t());

std::string Upper(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}
bool Has(const std::string& text, const char* part) { return text.find(part) != text.npos; }

// The first number of three or four digits, and what stands right behind it:
// 3080 and "" in "RTX 3080 TI", 6600 and 'M' in "RX 6600M".
struct Model {
    int number = 0;
    char suffix = 0;
};
Model ModelOf(const std::string& name) {
    for (size_t i = 0; i < name.size(); ++i) {
        if (!std::isdigit(static_cast<unsigned char>(name[i]))) continue;
        size_t end = i;
        while (end < name.size() && std::isdigit(static_cast<unsigned char>(name[end]))) ++end;
        if (end - i == 3 || end - i == 4) return {std::stoi(name.substr(i, end - i)), end < name.size() ? name[end] : '\0'};
        i = end;
    }
    return {};
}

constexpr int kLaptop = -8;       // the same name in a laptop is one class less, nearly
constexpr int kIntegrated = 35;   // a part of the processor

int Nvidia(const std::string& name) {
    const int number = ModelOf(name).number;
    const int generation = number / 100, tens = number % 100;
    // An RTX A2000 or a Quadro RTX 4000 counts in another way.
    if (generation < 7 || tens == 0 || Has(name, "QUADRO")) return 0;
    // How many classes a generation is ahead of the GTX 10.
    const int ahead = generation == 7    ? -20
                      : generation == 9  ? -10
                      : generation == 10 ? 0
                      : generation == 16 ? 5
                      : generation == 20 ? 10
                      : generation == 30 ? 20
                      : generation == 40 ? (tens >= 70 ? 30 : 25)
                                         : 32;
    int strength = tens + ahead;
    if (Has(name, " TI")) strength += 5;
    if (Has(name, "SUPER")) strength += 4;
    if (Has(name, "LAPTOP") || Has(name, "MAX-Q") || Has(name, "MOBILE")) strength += kLaptop;
    return strength;
}

int Amd(const std::string& name) {
    if (Has(name, "RADEON VII")) return 85;
    if (!Has(name, "RX") || Has(name, "GRAPHICS")) return kIntegrated;
    if (Has(name, "VEGA")) return 75;
    const Model model = ModelOf(name);
    if (model.number == 0) return 0;
    int strength = 0;
    if (model.number < 1000) {
        strength = model.number % 100 - 18;  // RX 400 and 500
    } else if (model.number >= 9000) {
        strength = model.number / 10 % 10 * 10 + 34;
    } else {
        const int generation = model.number / 1000, tens = model.number / 100 % 10 * 10;
        strength = tens + (generation == 5 ? 9 : generation == 6 ? 18 : 20);
        if (generation == 6 && tens <= 50) strength -= 15;  // the 6400 and 6500 are half a card
    }
    if (Has(name, "XTX")) strength += 7;
    else if (Has(name, "XT")) strength += 4;
    if (model.suffix == 'M' || model.suffix == 'S') strength += kLaptop;
    return strength;
}

int Intel(const std::string& name) {
    if (!Has(name, "ARC")) return 25;
    const size_t at = name.find_first_of("0123456789");
    if (at == name.npos || at == 0) return kIntegrated;
    if (name[at - 1] == 'B') return 82;
    if (name[at - 1] != 'A') return kIntegrated;
    return name[at] == '3' ? 45 : name[at] == '5' ? 68 : 74;
}

}  // namespace

bool Ready(std::string* error) { return sc_bindings.Resolve(error); }

Computer Look() {
    const auto text = [](Obj* s) { return s ? Il2CppApi::Get().StringText(s) : std::string(); };
    Computer c;
    c.card = text(CardName());
    c.cardMemory = CardMemory();
    c.processor = text(ProcessorName());
    c.threads = Threads();
    c.memory = Memory();
    c.width = Width();
    c.height = Height();
    return c;
}

int Strength(const std::string& card, int memoryMb) {
    const std::string name = Upper(card);
    int strength = 0;
    if (Has(name, "NVIDIA") || Has(name, "GEFORCE")) strength = Nvidia(name);
    else if (Has(name, "RADEON") || Has(name, "AMD")) strength = Amd(name);
    else if (Has(name, "INTEL")) strength = Intel(name);
    if (strength > 0) return strength;
    if (memoryMb <= 0) return 70;
    return memoryMb >= 15000 ? 100 : memoryMb >= 9500 ? 90 : memoryMb >= 7500 ? 80 : memoryMb >= 5500 ? 70 : 55;
}

Tier Limit(const Computer& c) {
    Tier most = Tier::kUltra;
    const auto limit = [&](int value, int low, int medium, int high) {
        if (value <= 0) return;
        most = std::min(most, value < low ? Tier::kLow : value < medium ? Tier::kMedium : value < high ? Tier::kHigh : Tier::kUltra);
    };
    limit(c.cardMemory, 3500, 5000, 7500);  // "8 GB" and "4 GB" are a little less
    limit(c.threads, 6, 8, 12);
    limit(c.memory, 7000, 10000, 0);
    return most;
}

Tier Suits(const Computer& c) {
    double strength = Strength(c.card, c.cardMemory);
    if (c.width > 0 && c.height > 0) {
        // Twice the pixels are nearly one and a half classes; a small picture
        // helps less, because not everything grows with it.
        const double times = std::log2(static_cast<double>(c.width) * c.height / (1920.0 * 1080.0));
        strength -= times > 0 ? 14 * times : std::max(times, -1.0) * 8;
    }
    return std::min(Limit(c), strength >= 97   ? Tier::kUltra
                              : strength >= 78 ? Tier::kHigh
                              : strength >= 68 ? Tier::kMedium
                                               : Tier::kLow);
}

std::string ShortName(std::string name) {
    if (const size_t at = name.find(" @"); at != name.npos) name.resize(at);
    if (const size_t at = name.find("-Core Processor"); at != name.npos) {  // "AMD Ryzen 5 5600X 6-Core Processor"
        const size_t space = name.rfind(' ', at);
        name.resize(space == name.npos ? at : space);
    }
    if (const size_t at = name.find(" w/ Radeon"); at != name.npos) name.resize(at);
    if (const size_t at = name.find(" with Radeon"); at != name.npos) name.resize(at);
    for (const char* noise : {"(R)", "(r)", "(TM)", "(tm)", "NVIDIA ", " CPU", " Processor"})
        for (size_t at = name.find(noise); at != name.npos; at = name.find(noise)) name.erase(at, std::string(noise).size());
    std::string out;
    for (const char c : name)
        if (c != ' ' || (!out.empty() && out.back() != ' ')) out += c;
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

int Gigabytes(int mb) { return static_cast<int>(std::lround(mb / 1024.0)); }

}  // namespace sc::hardware
