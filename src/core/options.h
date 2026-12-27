#pragma once
// Values the player can change: named, with a range and a default, declared as
// members of the feature that uses them.
//
//     Option<float> cutoff{this, "cutoff_hz", 900, 200, 5000,
//                          {"How dull the outside gets, Hz", "Насколько глухо звучит улица, Гц"}};
//     Option<bool>  rain{this, "rain_on_roof", true, {"Rain on the roof", "Дождь по крыше"}};
//     Choice        style{this, "style", 0, {"soft", "normal", "strong"}, {"Strength", "Сила"}};
//     ...
//     if (rain) SetCutoff(cutoff);
//
// The declaration is all there is: the default ini, the reading of the ini and
// the settings page in the game are made from it. In the ini the option above
// is "indoor_muffle.cutoff_hz=900" in the feature's section.
#include <string>
#include <string_view>
#include <vector>

namespace sc {

// A text the player reads. English and Russian, both always.
struct Text {
    const char* en = "";
    const char* ru = "";
};

class OptionBase;

// What options belong to: a feature, or the mod itself.
class OptionOwner {
public:
    OptionOwner(const char* section, const char* prefix) : section_(section), prefix_(prefix) {}
    OptionOwner(const OptionOwner&) = delete;
    OptionOwner& operator=(const OptionOwner&) = delete;
    const char* Section() const { return section_; }
    const std::vector<OptionBase*>& Options() const { return options_; }
    // The key in the ini: "cutoff_hz", or "indoor_muffle.cutoff_hz" for a feature.
    std::string IniKey(const OptionBase& option) const;

protected:
    ~OptionOwner() = default;

private:
    friend class OptionBase;
    const char* section_;
    const char* prefix_;  // "" or the feature's id
    std::vector<OptionBase*> options_;
};

enum class OptionType { kBool, kInt, kFloat, kChoice, kText };

class OptionBase {
public:
    OptionBase(OptionOwner* owner, const char* key, OptionType type, Text title);
    OptionBase(const OptionBase&) = delete;
    OptionBase& operator=(const OptionBase&) = delete;

    const char* Key() const { return key_; }
    OptionType Type() const { return type_; }
    const Text& Title() const { return title_; }
    const OptionOwner& Owner() const { return *owner_; }

    // The value as the ini spells it.
    virtual std::string Get() const = 0;
    virtual std::string Default() const = 0;
    // Takes a value from the ini or the settings page. A number outside of the
    // range is moved to its end; anything that cannot be read leaves the value
    // alone and gives false.
    virtual bool Set(std::string_view text) = 0;
    void Reset() { Set(Default()); }
    // "200 .. 5000", "soft | normal | strong", "on | off"
    virtual std::string Range() const = 0;

    // For a slider: the value, its ends and its step as numbers. A choice
    // counts its names from 0.
    virtual double Number() const = 0;
    virtual double Min() const = 0;
    virtual double Max() const = 0;
    virtual double Step() const = 0;
    virtual void SetNumber(double value) = 0;

protected:
    ~OptionBase() = default;

private:
    OptionOwner* owner_;
    const char* key_;
    OptionType type_;
    Text title_;
};

template <class T>
class Option;

template <>
class Option<bool> final : public OptionBase {
public:
    Option(OptionOwner* owner, const char* key, bool def, Text title)
        : OptionBase(owner, key, OptionType::kBool, title), value_(def), def_(def) {}
    operator bool() const { return value_; }
    std::string Get() const override { return value_ ? "on" : "off"; }
    std::string Default() const override { return def_ ? "on" : "off"; }
    bool Set(std::string_view text) override;
    std::string Range() const override { return "on | off"; }
    double Number() const override { return value_ ? 1 : 0; }
    double Min() const override { return 0; }
    double Max() const override { return 1; }
    double Step() const override { return 1; }
    void SetNumber(double v) override { value_ = v >= 0.5; }

private:
    bool value_, def_;
};

template <>
class Option<int> final : public OptionBase {
public:
    Option(OptionOwner* owner, const char* key, int def, int min, int max, Text title, int step = 1)
        : OptionBase(owner, key, OptionType::kInt, title), value_(def), def_(def), min_(min), max_(max), step_(step) {}
    operator int() const { return value_; }
    std::string Get() const override { return std::to_string(value_); }
    std::string Default() const override { return std::to_string(def_); }
    bool Set(std::string_view text) override;
    std::string Range() const override { return std::to_string(min_) + " .. " + std::to_string(max_); }
    double Number() const override { return value_; }
    double Min() const override { return min_; }
    double Max() const override { return max_; }
    double Step() const override { return step_; }
    void SetNumber(double v) override;

private:
    int value_, def_, min_, max_, step_;
};

template <>
class Option<float> final : public OptionBase {
public:
    // step 0: a hundredth of the range.
    Option(OptionOwner* owner, const char* key, float def, float min, float max, Text title, float step = 0)
        : OptionBase(owner, key, OptionType::kFloat, title), value_(def), def_(def), min_(min), max_(max),
          step_(step > 0 ? step : (max - min) / 100) {}
    operator float() const { return value_; }
    std::string Get() const override;
    std::string Default() const override;
    bool Set(std::string_view text) override;
    std::string Range() const override;
    double Number() const override { return value_; }
    double Min() const override { return min_; }
    double Max() const override { return max_; }
    double Step() const override { return step_; }
    void SetNumber(double v) override;

private:
    float value_, def_, min_, max_, step_;
};

// One of a few names; converts to its index.
class Choice final : public OptionBase {
public:
    Choice(OptionOwner* owner, const char* key, int def, std::vector<const char*> names, Text title)
        : OptionBase(owner, key, OptionType::kChoice, title), value_(def), def_(def), names_(std::move(names)) {}
    operator int() const { return value_; }
    const std::vector<const char*>& Names() const { return names_; }
    std::string Get() const override { return names_[static_cast<size_t>(value_)]; }
    std::string Default() const override { return names_[static_cast<size_t>(def_)]; }
    bool Set(std::string_view text) override;
    std::string Range() const override;
    double Number() const override { return value_; }
    double Min() const override { return 0; }
    double Max() const override { return static_cast<double>(names_.size()) - 1; }
    double Step() const override { return 1; }
    void SetNumber(double v) override;

private:
    int value_, def_;
    std::vector<const char*> names_;
};

// Free text on one line, without ';': a key, a file name. Not a slider: its
// Number is always 0.
class TextOption final : public OptionBase {
public:
    TextOption(OptionOwner* owner, const char* key, const char* def, Text title)
        : OptionBase(owner, key, OptionType::kText, title), value_(def), def_(def) {}
    operator const std::string&() const { return value_; }
    const std::string& Value() const { return value_; }
    std::string Get() const override { return value_; }
    std::string Default() const override { return def_; }
    bool Set(std::string_view text) override;
    std::string Range() const override { return "text"; }
    double Number() const override { return 0; }
    double Min() const override { return 0; }
    double Max() const override { return 0; }
    double Step() const override { return 0; }
    void SetNumber(double) override {}

private:
    std::string value_, def_;
};

}  // namespace sc
