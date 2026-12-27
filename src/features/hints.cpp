// A few hints about what the game leaves unsaid, each once in a lifetime.
//
// They come through the game's own messages at the lower left, one at a time,
// at least ten minutes apart, when nothing else is going on: no fight, no
// cutscene, no menu. With the game's tutorial messages switched off they stay
// away too. What was shown is kept in the mod's folder, not in the save.
//
// Every text states something that was read in the game's code, not a guess:
//  - AdjustStamina lets energy rise up to the vitality, and CalculateVitality
//    makes that out of hydration, fullness and rest;
//  - GainStrengthFromLiftingItem knows logs and stones, and each strength
//    level brings health and damage;
//  - TryRepair is what the repair tool does to a damaged structure.
#include <array>
#include <filesystem>
#include <fstream>
#include <set>

#include "feature.h"
#include "host.h"
#include "settings.h"
#include "ui_kit.h"

namespace sc {

// Tests: where hints_seen.txt lies instead of the mod's folder.
std::wstring& HintsFolderForTest() {
    static std::wstring folder;
    return folder;
}

namespace {

SC_BINDINGS("hints");
SC_CLASS(Hud, "", "HudGui");
SC_FIELD(HudInstance, Hud, "static HudGui _instance", Obj*);
SC_FIELD(Messages, Hud, "UnityEngine.Transform _taskMessagesContainer", Obj*);
SC_METHOD(Display, Hud, "System.Void DisplayGeneralMessage(System.String, System.Single, ItemUiData)",
          void(Obj*, Obj*, float, Obj*));
SC_CLASS(LocalPlayer, "TheForest.Utils", "LocalPlayer");
SC_FIELD(PlayerVitals, LocalPlayer, "static Vitals <Vitals>k__BackingField", Obj*);
SC_CLASS(Vitals, "", "Vitals");
SC_METHOD(VitalityFactor, Vitals, "System.Single GetVitalityFactor()", float(Obj*));
SC_METHOD(EnergyFactor, Vitals, "System.Single GetStaminaToMaxVitalityFactor()", float(Obj*));
SC_FIELD(StrengthLevel, Vitals, "System.Int32 _currentStrengthLevel", int32_t);
SC_CLASS(Cutscenes, "Sons.Cutscenes", "CutsceneManager");
SC_METHOD(InCutscene, Cutscenes, "static System.Boolean IsCutscenePlaying()", bool());
SC_CLASS(Actors, "Sons.Ai.Vail", "VailActorManager");
SC_METHOD(InFight, Actors,
          "static System.Boolean IsPlayerInCombat(UnityEngine.Vector3, System.Single, System.Single, System.Boolean, System.Boolean)",
          bool(Vec3, float, float, bool, bool));
SC_CLASS(Destruction, "Construction", "StructureDestructionManager");
SC_METHOD(FindDamaged, Destruction,
          "static System.Boolean TryGetStructureToRepair(UnityEngine.Vector3, System.Single, Construction.Structure&)",
          bool(Vec3, float, Obj**));

constexpr double kFirst = 90, kBetween = 600, kCalm = 20;  // seconds
constexpr float kShown = 12;

class Hints final : public Feature {
public:
    Hints()
        : Feature({.id = "hints",
                   .section = "interface",
                   .title = {"Rare hints", "Редкие подсказки"},
                   .help = {"A few hints about what the game does not explain, each only once and never in a fight",
                            "Несколько подсказок о том, чего игра не объясняет: каждая один раз и никогда в бою"},
                   .interval = 1,
                   .bindings = &sc_bindings,
                   .needs = {ui::Ready}}) {}

    void Tick(const Frame& frame) override {
        if (!read_) Read();
        if (seen_.size() >= kHints.size()) return;
        if (calmSince_ < 0) {
            calmSince_ = frame.now;
            next_ = frame.now + kFirst;
        }
        Obj* vitals = PlayerVitals.Get();
        if (unity::Alive(vitals)) {
            const int32_t level = StrengthLevel.Get(vitals);
            if (level_ >= 0 && level > level_) stronger_ = true;
            level_ = level;
        }
        if (frame.now < next_) return;
        if (frame.paused || frame.inInventory || frame.underwater || InCutscene() ||
            InFight(frame.playerPos, 30, 8, true, false))
            calmSince_ = frame.now;
        if (frame.now - calmSince_ < kCalm) return;
        Obj* hud = HudInstance.Get();
        // The container sleeps while the player has messages, or the display, off.
        if (!unity::Alive(hud) || !unity::Alive(Messages.Get(hud)) || !unity::IsActive(Messages.Get(hud))) return;

        for (const Hint& hint : kHints) {
            if (seen_.count(hint.id) || !(this->*hint.fits)(frame, vitals)) continue;
            ui::FollowGameLanguage(frame.now);
            Display(hud, Il2CppApi::Get().NewString(settings::Say(hint.text)), kShown, nullptr);
            Remember(hint.id);
            next_ = frame.now + kBetween;
            LOGI("hints: showed \"%s\"; %zu of %zu seen", hint.id, seen_.size(), kHints.size());
            return;
        }
    }

    // A message of the game that is on the screen leaves by itself.
    void Reset() override {
        read_ = stronger_ = false;
        seen_.clear();
        level_ = -1;
        calmSince_ = -1;
        next_ = 0;
    }

private:
    struct Hint {
        const char* id;  // in the file: never change one
        Text text;
        bool (Hints::*fits)(const Frame&, Obj* vitals) const;
    };

    bool Always(const Frame&, Obj*) const { return true; }
    bool EnergyIsCapped(const Frame&, Obj* vitals) const {
        if (!unity::Alive(vitals)) return false;
        const float vitality = VitalityFactor(vitals);
        return vitality < 0.6f && EnergyFactor(vitals) > vitality - 0.05f;
    }
    bool GotStronger(const Frame&, Obj*) const { return stronger_; }
    bool DamageIsNear(const Frame& frame, Obj*) const {
        Obj* found = nullptr;
        return FindDamaged(frame.playerPos, 12, &found) && unity::Alive(found);
    }

    static inline const std::array<Hint, 4> kHints{{
        {"strength",
         {"Carrying logs and stones makes you stronger: more health, harder blows",
          "Чем больше носишь брёвна и камни, тем ты сильнее: больше здоровья, крепче удар"},
         &Hints::GotStronger},
        {"energy",
         {"Energy recovers only as far as food, water and sleep allow",
          "Энергия восстанавливается лишь настолько, насколько ты сыт, напоен и выспался"},
         &Hints::EnergyIsCapped},
        {"repair",
         {"Damaged pieces of a building can be mended with the repair tool",
          "Повреждённые части постройки чинит ремонтный инструмент"},
         &Hints::DamageIsNear},
        {"settings",
         {"sotf-complete: every change has a switch in the game's options",
          "sotf-complete: всё, что меняет мод, включается и выключается в настройках игры"},
         &Hints::Always},
    }};

    static std::filesystem::path File() {
        const std::wstring& test = HintsFolderForTest();
        return std::filesystem::path(test.empty() ? host::ModDir() : test) / L"hints_seen.txt";
    }
    void Read() {
        read_ = true;
        std::ifstream in(File());
        for (std::string line; std::getline(in, line);)
            for (const Hint& hint : kHints)
                if (line == hint.id) seen_.insert(hint.id);
        LOGI("hints: %zu of %zu left", kHints.size() - seen_.size(), kHints.size());
    }
    void Remember(const char* id) {
        seen_.insert(id);
        std::ofstream out(File(), std::ios::app);
        out << id << '\n';
        if (!out) LOGW("hints: hints_seen.txt cannot be written; \"%s\" will come again next time", id);
    }

    std::set<std::string> seen_;
    bool read_ = false, stronger_ = false;
    int32_t level_ = -1;
    double calmSince_ = -1, next_ = 0;
};

SC_FEATURE(Hints);

}  // namespace
}  // namespace sc
