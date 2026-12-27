// "You have not saved for 30 minutes", when it is true and nothing else is going
// on. The game saves at a bed or a tent and nowhere by itself, and an evening
// is lost more easily than one thinks.
//
// Every way to save goes through one function that writes the file; that is
// where this hears of it. Only time that is played counts, not the pause menu.
#include "events.h"
#include "feature.h"
#include "handy_keys.h"

#include <cmath>
#include <cstdio>

namespace sc {
namespace {

SC_BINDINGS("save_reminder");
SC_CLASS(Saves, "Sons.Save", "SaveGameManager");
SC_METHOD(WriteSave, Saves,
          "static System.Void WriteJsonZip(System.String, Sons.Save.SaveGameManager, System.String, System.Boolean)",
          void(Obj*, Obj*, Obj*, bool));
SC_CLASS(Actors, "Sons.Ai.Vail", "VailActorManager");
SC_METHOD(InFight, Actors,
          "static System.Boolean IsPlayerInCombat(UnityEngine.Vector3, System.Single, System.Single, System.Boolean, System.Boolean)",
          bool(Vec3, float, float, bool, bool));

constexpr float kCalm = 8;    // s without a fight, a menu or the inventory
constexpr float kShown = 5;   // s

class SaveReminder final : public Feature {
public:
    SaveReminder()
        : Feature({.id = "save_reminder",
                   .section = "interface",
                   .kind = Kind::kLocal,
                   .title = {"Reminder to save", "Напоминать о сохранении"},
                   .help = {"A line in the corner when you have not saved for a long time, in a quiet moment",
                            "Строка в углу, если вы давно не сохранялись; появляется, когда вокруг спокойно"},
                   .interval = 0.5f,
                   .bindings = &sc_bindings,
                   .needs = {handy::KeysReady}}) {}

    Option<int> minutes{this, "minutes", 30, 5, 120, {"After how many minutes", "Через сколько минут"}, 5};

    bool Resolve(std::string* error) override {
        instance = this;
        saved_.Remove();  // the tests resolve a feature once per game
        return saved_.Place(WriteSave, &OnSaved, "the game was saved, which leaves nothing in memory to look at", error);
    }

    void Tick(const Frame& frame) override {
        if (justSaved_) {
            justSaved_ = false;
            unsaved_ = quiet_ = 0;
            reminded_ = 0;
        }
        if (frame.paused || frame.unseen) return;
        unsaved_ += frame.dt;
        const auto every = static_cast<float>(minutes) * 60;
        if (unsaved_ < every * static_cast<float>(reminded_ + 1)) return;
        if (!handy::PlayerActs(frame) || frame.underwater || InFight(frame.playerPos, 30, 8, true, false)) {
            quiet_ = 0;
            return;
        }
        quiet_ += frame.dt;
        if (quiet_ < kCalm) return;
        quiet_ = 0;
        reminded_ = static_cast<int>(unsaved_ / every);  // the next one a whole while later
        const int ago = static_cast<int>(std::lround(unsaved_ / 300)) * 5;
        std::snprintf(en_, sizeof(en_), "You have not saved for %d minutes", ago);
        std::snprintf(ru_, sizeof(ru_), "Вы не сохранялись уже %d минут", ago);
        const bool said = handy::Tell(frame, {en_, ru_}, kShown);
        LOGI("save_reminder: %d minutes without a save%s", ago, said ? "" : "; the game's messages are switched off");
    }

    void Reset() override {
        unsaved_ = quiet_ = 0;
        reminded_ = 0;
        justSaved_ = false;
    }

private:
    static void OnSaved(Obj* folder, Obj* manager, Obj* name, bool flag, const void* method) {
        instance->saved_.Original()(folder, manager, name, flag, method);
        instance->justSaved_ = true;
    }

    static inline SaveReminder* instance = nullptr;
    events::Hook<void(Obj*, Obj*, Obj*, bool)> saved_;
    float unsaved_ = 0, quiet_ = 0;
    int reminded_ = 0;
    bool justSaved_ = false;
    char en_[80] = "", ru_[120] = "";
};
SC_FEATURE(SaveReminder);

}  // namespace
}  // namespace sc
