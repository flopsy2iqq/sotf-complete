#include "options.h"

#include <algorithm>
#include <charconv>
#include <cmath>

namespace sc {
namespace {

std::string Lower(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.remove_suffix(1);
    std::string out(s);
    for (char& c : out)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return out;
}

// A number whatever the locale; a decimal comma is taken as a point, because
// Russian players type one.
bool ToNumber(std::string_view text, double* out) {
    std::string s = Lower(text);
    std::replace(s.begin(), s.end(), ',', '.');
    const char* first = s.data();
    if (!s.empty() && s[0] == '+') ++first;
    const auto [end, err] = std::from_chars(first, s.data() + s.size(), *out);
    return err == std::errc() && end == s.data() + s.size() && std::isfinite(*out);
}

// The shortest text that reads back as the same float: "0.35", "900".
std::string FloatText(float v) {
    char buf[32];
    const auto r = std::to_chars(buf, buf + sizeof(buf), v, std::chars_format::fixed);
    return std::string(buf, r.ptr);
}

}  // namespace

std::string OptionOwner::IniKey(const OptionBase& option) const {
    return *prefix_ ? std::string(prefix_) + "." + option.Key() : option.Key();
}

OptionBase::OptionBase(OptionOwner* owner, const char* key, OptionType type, Text title)
    : owner_(owner), key_(key), type_(type), title_(title) {
    owner->options_.push_back(this);
}

bool Option<bool>::Set(std::string_view text) {
    const std::string s = Lower(text);
    if (s == "on" || s == "1" || s == "true" || s == "yes") {
        value_ = true;
    } else if (s == "off" || s == "0" || s == "false" || s == "no") {
        value_ = false;
    } else {
        return false;
    }
    return true;
}

bool Option<int>::Set(std::string_view text) {
    double v = 0;
    if (!ToNumber(text, &v)) return false;
    SetNumber(v);
    return true;
}
void Option<int>::SetNumber(double v) {
    value_ = static_cast<int>(std::lround(std::clamp(v, static_cast<double>(min_), static_cast<double>(max_))));
}

std::string Option<float>::Get() const { return FloatText(value_); }
std::string Option<float>::Default() const { return FloatText(def_); }
std::string Option<float>::Range() const { return FloatText(min_) + " .. " + FloatText(max_); }
bool Option<float>::Set(std::string_view text) {
    double v = 0;
    if (!ToNumber(text, &v)) return false;
    SetNumber(v);
    return true;
}
void Option<float>::SetNumber(double v) { value_ = std::clamp(static_cast<float>(v), min_, max_); }

bool Choice::Set(std::string_view text) {
    const std::string s = Lower(text);
    for (size_t i = 0; i < names_.size(); ++i) {
        if (s == names_[i]) {
            value_ = static_cast<int>(i);
            return true;
        }
    }
    return false;
}
std::string Choice::Range() const {
    std::string out;
    for (const char* n : names_) out += (out.empty() ? "" : " | ") + std::string(n);
    return out;
}
void Choice::SetNumber(double v) {
    value_ = static_cast<int>(std::lround(std::clamp(v, 0.0, Max())));
}

bool TextOption::Set(std::string_view text) {
    if (text.find_first_of(";\r\n") != std::string_view::npos) return false;
    value_ = text;
    return true;
}

}  // namespace sc
