// Plays the game from a script, for testing the mod in the real game and for
// filming it without a person at the keyboard. A tool for developers: it is
// not in the shipped ini and not on the settings page. In the ini,
//
//     [debug]
//     autopilot=trailer.txt
//
// runs <game>\sotf-complete\trailer.txt once the main menu is up. When the
// script has ended, writing the file again runs it again, so a session can be
// driven step by step. docs/AUTOPILOT.md lists the commands.
//
// Its limits do not depend on the script: it stops in a network game, it stops
// at the first fault of any feature of the mod, and from the first script on
// the game saves nothing until it is closed.
#include "autopilot.h"

#include <windows.h>

#include <cmath>
#include <deque>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

#include "autopilot_script.h"
#include "autopilot_tools.h"
#include "cinema_camera.h"
#include "diag_util.h"
#include "events.h"
#include "feature.h"
#include "guard.h"
#include "host.h"
#include "runner.h"
#include "settings.h"
#include "world.h"

namespace sc {

// As world.cpp and quality.cpp declare them.
struct TimeOfDay {
    int32_t day, hour, minute, second, millisecond, pad;  // as saved
    int64_t ticks;                                        // a TimeSpan since day 0: what the game counts with
};
SC_VALUE_TYPE(TimeOfDay, "Sons.Environment.TimeOfDay", 32);
struct FrameTiming {
    double cpu, cpuMain, cpuPresentWait, cpuRender, gpu;
    uint64_t start, firstSubmit, present, complete;
    float heightScale, widthScale;
    uint32_t syncInterval, pad;
};
SC_VALUE_TYPE(FrameTiming, "UnityEngine.FrameTiming", 88);

namespace autopilot {
namespace {

SC_BINDINGS("autopilot");

// ---- The menu, loading, the intro
SC_CLASS(GameObject, "UnityEngine", "GameObject");
SC_METHOD(FindObject, GameObject, "static UnityEngine.GameObject Find(System.String)", Obj*(Obj*));
SC_CLASS(Selectable, "UnityEngine.UI", "Selectable");
SC_METHOD(IsInteractable, Selectable, "System.Boolean IsInteractable()", bool(Obj*));
SC_CLASS(Button, "UnityEngine.UI", "Button");
SC_METHOD(Press, Button, "System.Void Press()", void(Obj*));
SC_CLASS(LoadScene, "Sons.Loading", "LoadScene");
SC_METHOD(IsLoading, LoadScene, "static System.Boolean get_IsLoading()", bool());
SC_CLASS(Cutscenes, "Sons.Cutscenes", "CutsceneManager");
SC_METHOD(CutscenePlaying, Cutscenes, "static System.Boolean IsCutscenePlaying()", bool());
SC_METHOD(SkipCutscene, Cutscenes, "static System.Void SkipActiveCutscene()", void());
SC_CLASS(Application, "UnityEngine", "Application");
SC_METHOD(RunInBackground, Application, "static System.Boolean get_runInBackground()", bool());
SC_METHOD(SetRunInBackground, Application, "static System.Void set_runInBackground(System.Boolean)", void(bool));
SC_METHOD(QuitGame, Application, "static System.Void Quit()", void());

// ---- Saving. Every way to save ends in this one.
SC_CLASS(SaveGame, "Sons.Save", "SaveGameManager");
SC_METHOD(Save, SaveGame, "static System.Void Save(System.String, System.String, System.Boolean)",
          void(Obj*, Obj*, bool));

// ---- The console, for what it already does well
SC_CLASS(Console, "TheForest", "DebugConsole");
SC_METHOD(ConsoleInstance, Console, "static TheForest.DebugConsole GetInstance()", Obj*());
SC_METHOD(ConsoleInput, Console, "System.Void HandleConsoleInput(System.String)", void(Obj*, Obj*));
SC_METHOD(ConsoleGodMode, Console, "System.Void _godmode(System.String)", void(Obj*, Obj*));
SC_METHOD(ConsoleEquip, Console, "System.Void _equipitem(System.String)", void(Obj*, Obj*));

// ---- Time, season, weather
SC_CLASS(Clock, "Sons.Environment", "TimeOfDayHolder");
SC_METHOD(SetDirectTime, Clock,
          "static System.Boolean SetDirectTime(Sons.Environment.TimeOfDay, System.Boolean, System.Single, "
          "UnityEngine.Object, System.Boolean)",
          bool(TimeOfDay, bool, float, Obj*, bool));
SC_METHOD(SetTimeSpeed, Clock, "static System.Void SetBaseTimeSpeed(System.Single)", void(float));
SC_CLASS(Seasons, "Sons.Atmosphere", "SeasonsManager");
SC_METHOD(SeasonsInstance, Seasons, "static Sons.Atmosphere.SeasonsManager get_Instance()", Obj*());
SC_METHOD(SetSwitchInstant, Seasons, "static System.Void SetSeasonSwitchInstant(System.Boolean)", void(bool));
SC_METHOD(LockSeason, Seasons, "System.Void LockSeason(Sons.Atmosphere.SeasonsManager.Season)", void(Obj*, int32_t));
SC_METHOD(UnlockSeason, Seasons, "System.Void UnlockSeason()", void(Obj*));
SC_ENUM(kWinter, "Sons.Atmosphere.SeasonsManager.Season.Winter", 3);
SC_CLASS(Weather, "TheForest.World", "WeatherSystem");
SC_FIELD(WeatherInstance, Weather, "static TheForest.World.WeatherSystem Instance", Obj*);
SC_FIELD(RainCheckWait, Weather, "System.Single _baseTimeToWaitBeforeCheckingForRain", float);
SC_FIELD(RainDuration, Weather, "System.Single _activeRainDurationSeconds", float);
SC_METHOD(ForceRain, Weather, "System.Void ForceRain(System.Int32)", void(Obj*, int32_t));
SC_CLASS(Clouds, "Sons.Atmosphere", "CloudManager");
SC_FIELD(CloudsInstance, Clouds, "static Sons.Atmosphere.CloudManager _instance", Obj*);
SC_METHOD(LockClouds, Clouds, "System.Void LockStormFactor(System.Single)", void(Obj*, float));
SC_METHOD(StartRaining, Weather, "System.Void StartRaining()", void(Obj*));
SC_METHOD(StopRaining, Weather, "System.Void StopRaining()", void(Obj*));
SC_METHOD(TriggerLightning, Weather, "System.Void TriggerLightning()", void(Obj*));
SC_CLASS(UnityTime, "UnityEngine", "Time");
SC_METHOD(SetTimeScale, UnityTime, "static System.Void set_timeScale(System.Single)", void(float));
SC_METHOD(SetCaptureDelta, UnityTime, "static System.Void set_captureDeltaTime(System.Single)", void(float));

// ---- The player
SC_CLASS(LocalPlayer, "TheForest.Utils", "LocalPlayer");
SC_FIELD(PlayerInstance, LocalPlayer, "static TheForest.Utils.LocalPlayer _instance", Obj*);
SC_METHOD(SetLookRotation, LocalPlayer,
          "static System.Void SetLookRotation(UnityEngine.Vector2, System.Boolean, System.Boolean)",
          void(Vec2, bool, bool));
SC_METHOD(AddItem, LocalPlayer, "System.Boolean AddItem(System.Int32, System.Int32, System.Boolean)",
          bool(Obj*, int32_t, int32_t, bool));
SC_CLASS(Teleport, "TheForest.Utils", "PlayerTeleportUtil");
SC_METHOD(GotoPosition, Teleport, "static System.Void GotoPosition(UnityEngine.Vector3)", void(Vec3));
SC_CLASS(Items, "Sons.Items.Core", "ItemDatabaseManager");
SC_METHOD(AllItems, Items, "static System.Collections.Generic.List<Sons.Items.Core.ItemData> get_Items()", Obj*());
SC_CLASS(ItemData, "Sons.Items.Core", "ItemData");
SC_FIELD(ItemName, ItemData, "System.String _name", Obj*);
SC_FIELD(ItemId, ItemData, "System.Int32 _id", int32_t);

// ---- Creatures
SC_CLASS(WorldSimulation, "Sons.Ai.Vail", "VailWorldSimulation");
SC_METHOD(SetAiDisabled, WorldSimulation, "static System.Void SetDisabled(System.Boolean)", void(bool));
SC_CLASS(Actors, "Sons.Ai.Vail", "VailActorManager");
SC_METHOD(ActiveOfClass, Actors, "static System.Int32 GetActiveCountForClass(Sons.Ai.Vail.VailActorClassId)",
          int32_t(int32_t));
SC_METHOD(RemoveOfClass, Actors, "static System.Void RemoveActors(Sons.Ai.Vail.VailActorClassId)", void(int32_t));
SC_ENUM(kCannibal, "Sons.Ai.Vail.VailActorClassId.Cannibal", 1);
SC_ENUM(kCreepy, "Sons.Ai.Vail.VailActorClassId.Creepy", 2);

// ---- Buildings
SC_CLASS(Structures, "Sons.Crafting.Structures", "StructureCraftingSystem");
SC_FIELD(RecipeDatabase, Structures, "Sons.Crafting.Structures.StructureRecipeDatabase _recipeDatabase", Obj*);
SC_METHOD(PlaceStructure, Structures,
          "System.Void PlaceStructureNode(Sons.Crafting.Structures.StructureRecipe, UnityEngine.Vector3, "
          "UnityEngine.Quaternion, System.Boolean, Sons.TerrainDetail.WorldLocatorId, System.Boolean, "
          "System.Boolean, BoltEntity)",
          void(Obj*, Obj*, Vec3, Quat, bool, Obj*, bool, bool, Obj*));
SC_CLASS(Database, "Sons.Crafting.Structures", "StructureRecipeDatabase");
SC_FIELD(Recipes, Database, "System.Collections.Generic.List<Sons.Crafting.Structures.StructureRecipe> _recipes", Obj*);
SC_CLASS(Recipe, "Sons.Crafting.Structures", "StructureRecipe");
SC_FIELD(RecipeId, Recipe, "System.Int32 _id", int32_t);
SC_FIELD(RecipeName, Recipe, "System.String _displayName", Obj*);
SC_CLASS(Builder, "Construction", "ConstructionVailActions");
SC_METHOD(BuildFire, Builder,
          "UnityEngine.GameObject Sons.Ai.Vail.IConstructionVailActions.BuildFire(UnityEngine.Vector3, "
          "UnityEngine.Quaternion)",
          Obj*(Obj*, Vec3, Quat));
SC_METHOD(BuildTarp, Builder,
          "UnityEngine.GameObject Sons.Ai.Vail.IConstructionVailActions.BuildTarp(UnityEngine.Vector3, "
          "UnityEngine.Quaternion)",
          Obj*(Obj*, Vec3, Quat));
SC_CLASS(UiManager, "Sons.Gui", "UiManager");
SC_METHOD(SetHintsOff, UiManager, "static System.Void SetShowTutorialsUiOffUserOverride(System.Boolean)", void(bool));
SC_CLASS(Prefabs, "Sons.Prefabs", "PrefabManager");
SC_FIELD(PrefabsInstance, Prefabs, "static Sons.Prefabs.PrefabManager _instance", Obj*);
SC_FIELD(PrefabList, Prefabs, "System.Collections.Generic.List<Sons.Prefabs.PrefabDefinition> _definitions", Obj*);
SC_METHOD(CreatePrefab, Prefabs,
          "System.Boolean TryCreateInstance(System.String, UnityEngine.Vector3, UnityEngine.GameObject&)",
          bool(Obj*, Obj*, Vec3, Obj**));
SC_CLASS(PrefabDefinition, "Sons.Prefabs", "PrefabDefinition");
SC_FIELD(PrefabId, PrefabDefinition, "System.String _id", Obj*);

// ---- Measuring
SC_CLASS(ScreenCapture, "UnityEngine", "ScreenCapture");
SC_METHOD(Capture, ScreenCapture, "static System.Void CaptureScreenshot(System.String, System.Int32)",
          void(Obj*, int32_t));
SC_CLASS(Timing, "UnityEngine", "FrameTiming");
SC_CLASS(Timings, "UnityEngine", "FrameTimingManager");
SC_METHOD(CaptureTimings, Timings, "static System.Void CaptureFrameTimings()", void());
SC_METHOD(LatestTimings, Timings,
          "static System.UInt32 GetLatestTimings(System.UInt32, UnityEngine.FrameTiming[])", uint32_t(uint32_t, Obj*));

constexpr int64_t kTicksPerHour = 36'000'000'000;
constexpr float kForever = 1e9f;

struct Globals {
    std::wstring folder;
    bool block = false;
    events::Hook<void(Obj*, Obj*, bool)> save;
};
Globals& G() {
    static auto* g = new Globals();
    return *g;
}

// A hook, because there is nothing to look at: by the time a save can be seen,
// it has been written. The compiled game passes no method, so only a call that
// names another one is let through (the tests share one function for several).
void OnSave(Obj* folder, Obj* name, bool flag, const void* method) {
    if (G().block && (!method || method == Save.Info())) {
        LOG_LIMITED(Info, 20, "autopilot: the game wanted to save; not in this session");
        return;
    }
    G().save.Original()(folder, name, flag, method);
}

}  // namespace

Obj* Str(const std::string& text) { return Il2CppApi::Get().NewString(text.c_str()); }
std::string TextOf(Obj* string) { return string ? Il2CppApi::Get().StringText(string) : std::string(); }

void Fail(const std::string& why) { throw std::runtime_error(why); }

std::string Lower(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return s;
}
bool Same(const std::string& a, const std::string& b) { return Lower(a) == Lower(b); }

float Number(const std::string& text) {
    const auto v = ParseNumber(text);
    if (!v) Fail("\"" + text + "\" is not a number");
    return static_cast<float>(*v);
}
static bool OnOff(const std::string& text) {
    if (Same(text, "on")) return true;
    if (Same(text, "off")) return false;
    Fail("\"" + text + "\" is not on or off");
}
std::string Fixed(double v, int digits) {
    char text[64];
    std::snprintf(text, sizeof(text), "%.*f", digits, v);
    return text;
}
std::string At(Vec3 p) { return Fixed(p.x, 2) + " " + Fixed(p.y, 2) + " " + Fixed(p.z, 2); }

static std::optional<std::string> ReadText(const std::wstring& path) {
    std::ifstream f(std::filesystem::path(path), std::ios::binary);
    if (!f) return std::nullopt;
    std::ostringstream all;
    all << f.rdbuf();
    return all.str();
}
static uint64_t StampOf(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &d)) return 0;
    return (static_cast<uint64_t>(d.ftLastWriteTime.dwHighDateTime) << 32) | d.ftLastWriteTime.dwLowDateTime;
}
static std::wstring PathIn(const std::string& name) {
    if (!SafeName(name)) Fail("\"" + name + "\" is not a file name in the mod's folder");
    return Folder() + L"\\" + ToWide(name);
}

const Named& Pick(const std::vector<Named>& list, const std::string& wanted, const char* what) {
    const auto number = ParseNumber(wanted);
    const Named* found = nullptr;
    std::string others;
    int parts = 0;
    for (const Named& n : list) {
        if ((number && n.id == static_cast<int32_t>(*number)) || Same(n.name, wanted)) return n;
        if (Lower(n.name).find(Lower(wanted)) == std::string::npos) continue;
        found = &n;
        if (++parts <= 8) others += (parts > 1 ? ", " : "") + n.name + " (" + std::to_string(n.id) + ")";
    }
    if (parts == 1) return *found;
    Fail(std::string(parts ? "more than one " : "there is no ") + what + " \"" + wanted + "\"" +
         (parts ? ": " + others : ""));
}

// The classes "find" was asked for. They stay: a table keeps a list of them.
static const ClassRef& FindClass(const std::string& name) {
    static auto* table = new BindTable("autopilot: find");
    static auto* known = new std::map<std::string, ClassRef*>();
    auto& slot = (*known)[name];
    if (!slot) {
        const size_t dot = name.rfind('.');
        std::vector<std::string> spaces;
        if (dot != std::string::npos) {
            spaces = {name.substr(0, dot)};
        } else {
            spaces = {"", "Construction", "Sons.Gameplay", "Sons.Ai.Vail", "Sons.Crafting.Structures", "Sons.Atmosphere",
                      "Sons.Environment", "TheForest.World", "TheForest.Utils", "UnityEngine", "FMODUnity",
                      "UnityEngine.Rendering", "UnityEngine.Rendering.HighDefinition"};
        }
        const std::string cls = dot == std::string::npos ? name : name.substr(dot + 1);
        for (const std::string& ns : spaces) {
            std::string why;
            if (!Il2CppApi::Get().FindClass(ns, cls, &why)) continue;
            slot = new ClassRef(*table, (new std::string(ns))->c_str(), (new std::string(cls))->c_str(), true);
            break;
        }
        if (!slot) Fail("there is no class " + name + " (give its namespace too: Construction.FireStructure)");
    }
    std::string why;
    if (!*slot && !slot->Resolve(&why)) Fail(why);
    return *slot;
}

std::vector<Found> Nearest(const std::string& cls, Vec3 from, size_t most) {
    std::vector<std::pair<float, Obj*>> list;
    const unity::ObjArray all = unity::SlowFindAll(FindClass(cls));
    for (Obj* o : all)
        if (Obj* t = unity::Alive(o) ? unity::TransformOf(o) : nullptr)
            list.emplace_back(Distance(unity::Position(t), from), o);
    std::sort(list.begin(), list.end());
    std::vector<Found> out;
    for (size_t i = 0; i < list.size() && i < most; ++i)
        out.push_back({list[i].first, unity::Position(unity::TransformOf(list[i].second)),
                       unity::Name(unity::GameObjectOf(list[i].second)), list[i].second});
    LOGI("autopilot:   %zu of %s", list.size(), cls.c_str());
    return out;
}

// Slow for a script, some 50 ms: only for what is done once by a command.
static Obj* AnyOf(const ClassRef& cls) {
    const unity::ObjArray all = unity::SlowFindAll(cls);
    return all.size() ? unity::OrNull(*all.begin()) : nullptr;
}

std::vector<Named> RecipeList(Obj* craftingSystem, std::vector<Obj*>* objects) {
    std::vector<Named> list;
    for (Obj* r : unity::ListItems(Recipes.Get(RecipeDatabase.Get(craftingSystem)))) {
        if (!unity::Alive(r)) continue;
        list.push_back({RecipeId.Get(r), TextOf(RecipeName.Get(r)) + " / " + unity::Name(r)});
        objects->push_back(r);
    }
    return list;
}

Vec3 Ground(Vec3 p, bool anyHeight) {
    static const int32_t solid = unity::LayerMaskOf({"Default", "BasicCollider", "Prop", "Terrain"});
    static const int32_t terrain = unity::LayerMaskOf({"Terrain"});
    RaycastHit hit{};
    if (!anyHeight && unity::Raycast({p.x, p.y + 2, p.z}, {0, -1, 0}, 60, solid, &hit)) return hit.point;
    if (unity::Raycast({p.x, 1500, p.z}, {0, -1, 0}, 3000, terrain, &hit)) return hit.point;
    return p;
}

bool PressButton(const char* name) {
    Obj* object = unity::OrNull(FindObject(Str(name)));  // active ones only
    Obj* button = object ? unity::GetComponent(object, Button) : nullptr;
    if (!button || !unity::Enabled(button) || !IsInteractable(button)) return false;
    Press(button);
    return true;
}

namespace {

class Autopilot final : public Feature {
public:
    Autopilot()
        : Feature({.id = "autopilot",
                   .section = "debug",
                   .mode = Mode::kOff,
                   .title = {"Autopilot", "Автопилот"},
                   .help = {"Plays the game from a script, for tests and films.",
                            "Играет по сценарию: для проверок и съёмки."},
                   .inMenu = true,
                   .always = true,
                   .hidden = true,
                   .tool = true,
                   .bindings = &sc_bindings,
                   .needs = {cinema::CameraReady, InputReady, BuildReady, LabReady, FriendsReady, FilmReady}}) {}

    bool SetFromText(std::string_view text) override {
        const std::string name(text);
        if (!SafeName(name)) return false;
        if (name != file_) begun_ = false;
        file_ = name;
        return true;
    }

    bool Resolve(std::string* error) override {
        return G().save.Placed() ||
               G().save.Place(Save, &OnSave, "a session with a script must not write a save", error);
    }

    void Tick(const Frame& real) override {
        // The script's own clock. A recording takes longer than what it shows, and
        // a second of film has to be a second for the script as well.
        clock_ += recordStep_ > 0 ? recordStep_ : std::max(0.0, real.now - realNow_);
        realNow_ = real.now;
        Frame frame = real;
        frame.now = clock_;
        if (!begun_) {
            begun_ = true;
            Load();
        }
        if (running_) Watch(frame);
        Keep(frame);
        if (running_) {
            Run(frame);
        } else if (frame.now >= nextLook_) {
            nextLook_ = frame.now + 1;
            const uint64_t stamp = StampOf(PathIn(file_));
            if (stamp && stamp != stamp_) Load();
        }
        lastNow_ = frame.now;
    }

    void Reset() override {
        if (running_) End("switched off", false);
        PutBack();
        if (settings::ModeOf(*this) == Mode::kOff) begun_ = false;
    }

private:
    struct Entry {
        const char* name;
        size_t least, most;  // arguments
        double limit;        // seconds; 0: the command sets it itself
        bool world;          // needs a world
        bool (Autopilot::*run)(const Args&, const Frame&);  // true when it is done
        const char* usage;
    };
    static const std::vector<Entry>& Table();

    // ---- The script

    void Load() {
        const std::wstring path = PathIn(file_);
        stamp_ = StampOf(path);
        commands_.clear();
        next_ = 0;
        running_ = false;
        nextLook_ = nextWatch_ = 0;
        std::string why;
        const auto read = [](const std::string& name) { return ReadText(PathIn(name)); };
        if (!ParseScript(file_, read, &commands_, &why)) {
            LOGE("autopilot: %s", why.c_str());
            return;
        }
        for (const Command& c : commands_) {
            const Entry* e = FindEntry(c.words[0]);
            const size_t given = c.words.size() - 1;
            if (e && given >= e->least && given <= e->most) continue;
            LOGE("autopilot: %s:%d: %s", c.file.c_str(), c.line,
                 e ? (std::string("write it as ") + e->usage).c_str() : ("unknown command " + c.words[0]).c_str());
            return;
        }
        if (commands_.empty()) {
            LOGW("autopilot: %s is empty", file_.c_str());
            return;
        }
        broken_.clear();
        for (const Feature* f : Feature::All())
            if (Faulty(*f)) broken_.push_back(f);
        G().block = true;
        running_ = true;
        started_ = false;
        failures_ = 0;
        scriptStart_ = -1;
        quitOnFailure_ = false;
        LOGI("autopilot: ==== %s, %zu commands; the game saves nothing from now on", file_.c_str(), commands_.size());
    }

    static const Entry* FindEntry(const std::string& name) {
        for (const Entry& e : Table())
            if (name == e.name) return &e;
        return nullptr;
    }

    static bool Faulty(const Feature& f) {
        const auto state = runner::StatusOf(f).state;
        return state == runner::State::kFailed || state == runner::State::kResting;
    }

    // The limits no command can lift.
    void Watch(const Frame& f) {
        if (scriptStart_ < 0) {
            scriptStart_ = f.now;
            background_ = RunInBackground();
            backgroundSet_ = true;
            SetRunInBackground(true);  // nobody clicks on the window
        }
        if (f.role != Role::kSingle) return End("this is a network game", false);
        if (f.now < nextWatch_) return;
        nextWatch_ = f.now + 0.25;
        for (const Feature* feature : Feature::All()) {
            if (feature == this || !Faulty(*feature)) continue;
            if (std::find(broken_.begin(), broken_.end(), feature) != broken_.end()) continue;
            return End(std::string("a fault of ") + feature->Id() + ": " + runner::StatusOf(*feature).reason, false);
        }
    }

    void Run(const Frame& f) {
        if (next_ >= commands_.size()) return End("", true);
        const Command& c = commands_[next_];
        const Entry& e = *FindEntry(c.words[0]);
        first_ = !started_;
        if (first_) {
            started_ = true;
            step_ = 0;
            retryAt_ = 0;
            note_.clear();
            commandStart_ = f.now;
            limit_ = e.limit;
            LOGI("autopilot: %s:%d > %s", c.file.c_str(), c.line, c.Text().c_str());
        }
        elapsed_ = f.now - commandStart_;
        bool done = false;
        std::string failure;
        const Args args(c.words.begin() + 1, c.words.end());
        if (e.world && !f.InWorld()) {
            failure = "there is no world yet; wait_world comes first";
        } else {
            const GuardResult r = Guarded([&] { done = (this->*e.run)(args, f); });
            if (!r) failure = r.what;
        }
        const double limit = c.within > 0 ? c.within : limit_;
        if (failure.empty() && !done && elapsed_ > limit)
            failure = "not done after " + Fixed(limit, 0) + " s" + (note_.empty() ? "" : ": " + note_);
        if (!running_ || (failure.empty() && !done)) return;
        started_ = false;
        ++next_;
        if (failure.empty()) {
            LOGI("autopilot: %s:%d ok, %.2f s", c.file.c_str(), c.line, elapsed_);
        } else if (c.mayFail) {
            ++failures_;
            LOGW("autopilot: %s:%d failed, %.2f s: %s; going on", c.file.c_str(), c.line, elapsed_, failure.c_str());
        } else {
            LOGE("autopilot: %s:%d FAILED, %.2f s: %s", c.file.c_str(), c.line, elapsed_, failure.c_str());
            End("a command failed", false);
        }
    }

    // After a fault everything goes back; after the last line the world stays
    // as the script made it, for the next one.
    void End(const std::string& why, bool ok) {
        running_ = started_ = false;
        LetGo();
        const double seconds = scriptStart_ < 0 ? 0 : lastNow_ - scriptStart_;
        if (ok) {
            LOGI("autopilot: ==== %s finished: %zu commands, %d failed, %.1f s", file_.c_str(), commands_.size(),
                 failures_, seconds);
            return;
        }
        LOGE("autopilot: ==== %s STOPPED before command %zu of %zu, %.1f s: %s", file_.c_str(), next_ + 1,
             commands_.size(), seconds, why.c_str());
        PutBack();
        if (quitOnFailure_) QuitGame();
    }

    // What goes on while the commands follow each other.
    void Keep(const Frame& f) {
        KeepKeys();
        KeepLab();
        if (!f.InWorld() && camera_.Held()) camera_.Release();
        const float step = recordStep_ > 0 ? recordStep_ : f.dt;
        if (flying_) {
            flown_ += step;
            camera_.Place(path_.At(flown_), false);
            if (!camera_.Held() || flown_ >= path_.Seconds()) flying_ = false;
        }
        if (f.InWorld() && handsOff_) hands_.Update(f.now);
        if (f.InWorld() && noEnemies_ && f.now >= enemiesAt_) {
            enemiesAt_ = f.now + 1;
            for (const int32_t cls : {kCannibal, kCreepy})
                if (ActiveOfClass(cls) > 0) RemoveOfClass(cls);
        }
        if (recordStep_ > 0 && HasCanvas()) {
            ++recorded_;
            FilmPicture();
        } else if (recordStep_ > 0) {
            char number[24];
            std::snprintf(number, sizeof(number), "\\%06d.png", ++recorded_);
            Capture(Str(ToUtf8(recordFolder_) + number), 1);
        }
    }

    void PutBack() {
        const auto part = [](const char* what, auto&& fn) {
            const GuardResult r = Guarded(fn);
            if (!r) LOGW("autopilot: putting back %s: %s", what, r.what.c_str());
        };
        flying_ = false;
        part("the keys", [&] { LetGo(); });
        part("the plan in hand", [&] { ForgetBuilding(); });
        part("the film", [&] { ForgetFilm(); });
        part("the lab", [&] { ForgetLab(); });
        part("the friends", [&] { ForgetFriends(); });
        part("the camera", [&] { camera_.Release(); });
        part("the hands", [&] {
            handsOff_ = false;
            hands_.Restore();
        });
        part("the interface", [&] { hud_.Restore(); });
        part("the hints", [&] {
            if (std::exchange(hintsOff_, false)) SetHintsOff(false);
        });
        part("the clock", [&] {
            if (std::exchange(timeSet_, false)) SetTimeSpeed(1);
            if (std::exchange(scaleSet_, false)) SetTimeScale(1);
            if (std::exchange(recordStep_, 0.0f) > 0) Film(0);
        });
        part("the season", [&] {
            if (Obj* s = std::exchange(seasonSet_, false) ? unity::OrNull(SeasonsInstance()) : nullptr) UnlockSeason(s);
        });
        part("the weather", [&] {
            Obj* w = std::exchange(weatherSet_, false) ? unity::OrNull(WeatherInstance.Get()) : nullptr;
            if (!w) return;
            RainCheckWait.Set(w, checkWait_);
            RainDuration.Set(w, rainDuration_);
            if (Obj* clouds = unity::OrNull(CloudsInstance.Get())) LockClouds(clouds, -1);
        });
        part("the creatures", [&] {
            noEnemies_ = false;
            if (std::exchange(aiOff_, false)) SetAiDisabled(false);
        });
        part("god mode", [&] {
            if (std::exchange(god_, false)) GodMode(false);
        });
        part("the settings", [&] {
            for (const auto& [option, value] : options_) option->Set(value);
            options_.clear();
            for (const auto& [feature, mode] : modes_) settings::TryMode(*feature, mode);
            modes_.clear();
            if (std::exchange(suspended_, false)) runner::Suspend(false);
        });
        part("the window", [&] {
            if (std::exchange(backgroundSet_, false)) SetRunInBackground(background_);
        });
    }

    // ---- Commands. true = done; false = ask again on the next frame.

    Step Now() { return {first_, elapsed_, step_, retryAt_, limit_, note_}; }
    // Those of the other files (autopilot_tools.h).
    bool More(const Args& a, const Frame& f) {
        const std::string& name = commands_[next_].words[0];
        if (name == "look" && camera_.Held()) Fail("the film camera has the view; \"cam off\" comes first");
        for (const auto& list : {InputCommands(), BuildCommands(), LabCommands(), LifeCommands(), FriendCommands(), FilmCommands()})
            for (const MoreCommand& m : list)
                if (name == m.name) return m.run(a, f, Now());
        Fail("nobody knows the command " + name);
    }

    bool Click(const char* name) {
        note_ = std::string("waiting for the button ") + name;
        return PressButton(name);
    }

    // The way through the menu that the game's own test of a new game takes.
    bool NewGame(const Args& a, const Frame& f) {
        if (f.InWorld() && step_ < 3) Fail("a game is already running");
        static const std::map<std::string, const char*> kModes = {{"normal", "NormalButton"},
                                                                  {"hard", "HardButton"},
                                                                  {"hardsurvival", "HardSurvivalButton"},
                                                                  {"peaceful", "PeacefulButton"},
                                                                  {"creative", "CreativeButton"}};
        const auto mode = kModes.find(a.empty() ? "normal" : Lower(a[0]));
        if (mode == kModes.end()) Fail("the difficulties are normal, hard, hardsurvival, peaceful, creative");
        if (step_ == 3) {
            note_ = "the game does not start to load";
            return f.place != Place::kMenu || IsLoading();
        }
        if (f.now < retryAt_) return false;
        retryAt_ = f.now + 0.5;  // the search goes through every object of the menu
        const char* names[] = {"SinglePlayerButton", "NewGameButton", mode->second};
        if (!Click(names[step_])) {
            // The menu takes no clicks while its opening runs, although its buttons say they do: the click before
            // this one was lost if the page it opens does not come.
            if (step_ > 0 && f.now > clickedAt_ + 4) --step_;
            return false;
        }
        LOGI("autopilot:   clicked %s", names[step_]);
        clickedAt_ = f.now;
        ++step_;
        retryAt_ = f.now + 1.5;  // the next page fades in
        return false;
    }

    bool WaitWorld(const Args&, const Frame& f) {
        const bool cutscene = !IsLoading() && f.place != Place::kMenu && CutscenePlaying();
        if (cutscene && f.now >= retryAt_) {
            retryAt_ = f.now + 1;
            SkipCutscene();
        }
        note_ = cutscene ? "a cutscene cannot be skipped" : "the world is not loaded";
        if (!f.InWorld() || cutscene || IsLoading()) {
            settledAt_ = f.now + 3;
            return false;
        }
        if (first_) settledAt_ = f.now + 3;
        return f.now >= settledAt_;
    }

    bool Wait(const Args& a, const Frame&) {
        const float seconds = Number(a[0]);
        limit_ = seconds + 60;
        return elapsed_ >= seconds;
    }

    bool Time(const Args& a, const Frame&) {
        const auto hour = ParseHour(a[0]);
        if (!hour) Fail("the time is written as 14, 14:30 or 14.5");
        const int64_t ticks = std::llround(*hour * static_cast<double>(kTicksPerHour)) % (24 * kTicksPerHour);
        const auto seconds = static_cast<int32_t>(ticks / 10'000'000);
        const TimeOfDay t{0, seconds / 3600, seconds / 60 % 60, seconds % 60, 0, 0, ticks};
        SetDirectTime(t, true, -1, nullptr, false);
        return true;
    }
    bool FreezeTime(const Args& a, const Frame&) { return Speed(OnOff(a[0]) ? 0.0f : 1.0f); }
    bool TimeSpeed(const Args& a, const Frame&) { return Speed(std::clamp(Number(a[0]), 0.0f, 1000.0f)); }
    bool Speed(float speed) {
        SetTimeSpeed(speed);
        timeSet_ = speed != 1;
        return true;
    }
    bool TimeScale(const Args& a, const Frame&) {
        const float scale = std::clamp(Number(a[0]), 0.05f, 4.0f);
        SetTimeScale(scale);
        scaleSet_ = scale != 1;
        return true;
    }

    void SetSeason(int32_t season) {
        Obj* s = unity::OrNull(SeasonsInstance());
        if (!s) Fail("the seasons are not there");
        SetSwitchInstant(true);
        LockSeason(s, season);
        seasonSet_ = true;
    }
    bool Season(const Args& a, const Frame&) {
        const char* names[] = {"spring", "summer", "autumn", "winter"};
        for (int32_t i = 0; i < 4; ++i)
            if (Same(a[0], names[i])) return SetSeason(i), true;
        Fail("the seasons are spring, summer, autumn, winter");
    }

    bool WeatherIs(const Args& a, const Frame& f) {
        const std::string name = Lower(a[0]);
        if (name == "lightning") return Lightning(a, f);
        static const std::map<std::string, int32_t> kKinds = {{"clear", 0}, {"light", 1}, {"medium", 2},
                                                              {"heavy", 3}, {"cloudy", 4}, {"snow", 2}};
        const auto kind = kKinds.find(name);
        if (kind == kKinds.end()) Fail("the weather is clear, light, medium, heavy, cloudy, snow or lightning");
        Obj* w = unity::OrNull(WeatherInstance.Get());
        if (!w) Fail("the weather is not there");
        if (!weatherSet_) {
            checkWait_ = RainCheckWait.Get(w);
            rainDuration_ = RainDuration.Get(w);
            weatherSet_ = true;
        }
        if (name == "snow") SetSeason(kWinter);
        // Now, and until the script says otherwise: the game rolls the dice
        // for the weather after a wait, and ends a rain after its duration.
        const bool wet = kind->second >= 1 && kind->second <= 3;
        if (!wet) StopRaining(w);
        ForceRain(w, kind->second);
        if (wet) StartRaining(w);
        // The game lets the clouds grow long before a rain; a script has them at once.
        static constexpr float kClouds[] = {0, 0.5f, 0.75f, 1, 0.6f};
        if (Obj* clouds = unity::OrNull(CloudsInstance.Get())) LockClouds(clouds, name == "snow" ? 0.6f : kClouds[kind->second]);
        RainCheckWait.Set(w, kForever);
        if (wet) RainDuration.Set(w, kForever);
        return true;
    }
    bool Lightning(const Args&, const Frame&) {
        Obj* w = unity::OrNull(WeatherInstance.Get());
        if (!w) Fail("the weather is not there");
        TriggerLightning(w);
        return true;
    }

    bool TeleportTo(const Args& a, const Frame& f) {
        if (step_ == 0) {
            const bool ground = Same(a[1], "ground");
            target_ = Ground({Number(a[0]), ground ? 0 : Number(a[1]), Number(a[2])}, ground);
            yaw_ = a.size() > 3 ? Number(a[3]) : cinema::ToAngles(f.cameraRot).yaw;
        }
        return Land(f);
    }
    // Puts the player on target_, and checks that they stay there: far away the
    // ground may appear a moment later than they do.
    bool Land(const Frame& f) {
        if (f.now < retryAt_) return false;
        if (step_ > 0 && f.playerPos.y > target_.y - 3 && Distance(f.playerPos, target_) < 30) return true;
        note_ = "the player does not stay on the ground there";
        if (step_ > 0) target_ = Ground(target_, true);
        ++step_;
        retryAt_ = f.now + 1.5;
        GotoPosition(target_ + Vec3{0, 0.3f, 0});
        // The second argument blocks the mouse for a moment, and for that the
        // game takes over the rotation the player has now: the new one is lost.
        SetLookRotation({0, yaw_}, false, false);
        return false;
    }
    bool Goto(const Args& a, const Frame& f) {
        if (step_ == 0) {
            const auto index = static_cast<size_t>(a.size() > 1 ? std::max(1.0f, Number(a[1])) : 1);
            const float away = a.size() > 2 ? Number(a[2]) : 2;
            const auto list = Nearest(a[0], f.playerPos, index);
            if (list.size() < index) Fail("there are not that many near by");
            const Vec3 at = list[index - 1].position;
            LOGI("autopilot:   %s at %s", list[index - 1].name.c_str(), At(at).c_str());
            target_ = Ground(at + Vec3{0, 0.5f, -away}, false);  // south of it, looking north
            yaw_ = 0;
        }
        return Land(f);
    }
    bool Where(const Args&, const Frame& f) {
        constexpr const char* kSeasons[] = {"spring", "summer", "autumn", "winter"};
        LOGI("autopilot:   player %s; %s, %02d:%02d%s%s, room %d, openness %.2f", At(f.playerPos).c_str(),
             kSeasons[static_cast<int>(f.season)], static_cast<int>(f.hour),
             static_cast<int>(f.hour * 60) % 60, f.night ? ", night" : "", f.inCave ? ", in a cave" : "",
             static_cast<int>(f.room), f.openness);
        LOGI("autopilot:   camera %s", cinema::PoseText(cinema::CurrentPose()).c_str());
        return true;
    }

    bool TakeCamera() {
        std::string why;
        if (camera_.Take(true, &why)) return true;
        note_ = why;
        return false;
    }
    bool Cam(const Args& a, const Frame&) {
        if (Same(a[0], "off")) {
            flying_ = false;
            camera_.Release();
            return true;
        }
        cinema::Pose p = cinema::CurrentPose();
        const bool here = Same(a[0], "here");
        if (here) {
            if (a.size() > 1) p.fov = Number(a[1]);
        } else {
            if (a.size() < 5) Fail("cam X Y Z YAW PITCH [ROLL] [FOV], cam here [FOV], or cam off");
            p.position = {Number(a[0]), Number(a[1]), Number(a[2])};
            p.rotation = cinema::ToQuat({Number(a[3]), Number(a[4]), a.size() > 5 ? Number(a[5]) : 0});
            p.fov = a.size() > 6 ? Number(a[6]) : 60;
        }
        p.fov = std::clamp(p.fov, 5.0f, 130.0f);
        if (!TakeCamera()) return false;
        flying_ = false;
        camera_.Place(p, !here);
        return true;
    }
    bool Path(const Args& a, const Frame&) {
        if (step_ == 0) {
            if (!TakeCamera()) return false;
            const auto text = ReadText(PathIn(a[0]));
            if (!text) Fail("there is no " + a[0]);
            std::string why;
            if (!path_.Parse(*text, &why)) Fail(a[0] + ": " + why);
            bool wait = true;
            for (size_t i = 1; i < a.size(); ++i) {
                if (Same(a[i], "async")) {
                    wait = false;
                } else {
                    path_.SetSeconds(std::max(0.1f, Number(a[i])));
                }
            }
            flown_ = 0;
            flying_ = true;
            step_ = 1;
            camera_.Place(path_.At(0), true);
            LOGI("autopilot:   %.0f m in %.1f s", path_.Metres(), path_.Seconds());
            if (!wait) return true;
        }
        return WaitPath(a, {});
    }
    bool WaitPath(const Args&, const Frame&) {
        limit_ = path_.Seconds() * 10 + 60;  // recording is slower than the clock
        note_ = "the flight has not ended";
        return !flying_;
    }

    bool Hud(const Args& a, const Frame&) {
        if (OnOff(a[0])) {
            hud_.Restore();
        } else {
            hud_.Hide();
        }
        return true;
    }
    bool Hints(const Args& a, const Frame&) {
        SetHintsOff(hintsOff_ = !OnOff(a[0]));
        return true;
    }
    bool Hands(const Args& a, const Frame& f) {
        handsOff_ = !OnOff(a[0]);
        if (handsOff_) {
            hands_.Update(f.now);
        } else {
            hands_.Restore();
        }
        return true;
    }

    Obj* TheConsole() {
        Obj* c = unity::OrNull(ConsoleInstance());
        if (!c) Fail("the game's console is not there");
        return c;
    }
    void GodMode(bool on) { ConsoleGodMode(TheConsole(), Str(on ? "on" : "off")); }
    bool God(const Args& a, const Frame&) {
        const bool on = OnOff(a[0]);
        GodMode(on);
        god_ = on;
        return true;
    }
    bool ConsoleLine(const Args& a, const Frame&) {
        std::string line;
        for (const std::string& w : a) line += (line.empty() ? "" : " ") + w;
        ConsoleInput(TheConsole(), Str(line));
        return true;
    }
    bool Enemies(const Args& a, const Frame&) {
        const bool none = Same(a[0], "none");
        const bool on = !none && OnOff(a[0]);
        noEnemies_ = !on;
        enemiesAt_ = 0;
        if (none != aiOff_) SetAiDisabled(none);  // animals and companions too
        aiOff_ = none;
        return true;
    }

    std::vector<Named> ItemList() {
        std::vector<Named> list;
        for (Obj* item : unity::ListItems(AllItems()))
            if (item) list.push_back({ItemId.Get(item), TextOf(ItemName.Get(item))});
        return list;
    }
    bool Give(const Args& a, const Frame&) {
        const auto list = ItemList();
        const Named& item = Pick(list, a[0], "item");
        const auto n = static_cast<int32_t>(a.size() > 1 ? Number(a[1]) : 1);
        const bool all = AddItem(PlayerInstance.Get(), item.id, n, true);
        LOGI("autopilot:   %s (%d) x %d%s", item.name.c_str(), item.id, n, all ? "" : ", not all of them fit");
        return true;
    }
    bool Equip(const Args& a, const Frame&) {
        const auto list = ItemList();
        const Named& item = Pick(list, a[0], "item");
        LOGI("autopilot:   %s (%d)", item.name.c_str(), item.id);
        ConsoleEquip(TheConsole(), Str(std::to_string(item.id)));
        return true;
    }

    bool Build(const Args& given, const Frame& f) {
        if (IsLogWork(given[0])) return BuildLogs(given, f, Now());
        const bool placed = Same(given[0], "at");
        if (placed && given.size() < 6) Fail("build at X Y|ground Z YAW NAME");
        const Args a(given.begin() + (placed ? 5 : 0), given.end());
        Obj* system = AnyOf(Structures);
        Obj* prefabs = unity::OrNull(PrefabsInstance.Get());
        std::vector<Obj*> objects;
        const std::vector<Named> recipes = RecipeList(system, &objects);
        if (Same(a[0], "list")) {
            for (const Named& r : recipes) LOGI("autopilot:   recipe %d: %s", r.id, r.name.c_str());
            for (Obj* p : unity::ListItems(PrefabList.Get(prefabs)))
                LOGI("autopilot:   prefab %s", TextOf(PrefabId.Get(p)).c_str());
            return true;
        }
        const bool prefab = Same(a[0], "prefab");
        if (prefab && a.size() < 2) Fail("build prefab NAME [METRES]");
        const size_t more = prefab ? 2 : 1;
        const float away = a.size() > more ? Number(a[more]) : 8;
        const Vec3 forward = Normalized({f.cameraForward.x, 0, f.cameraForward.z});
        Vec3 at = Ground(f.playerPos + forward * away, false);
        Quat facing = cinema::LookAt(at, {f.playerPos.x, at.y, f.playerPos.z});
        if (placed) {
            const bool ground = Same(given[2], "ground");
            at = {Number(given[1]), ground ? 0 : Number(given[2]), Number(given[3])};
            if (ground) at = Ground(at, true);
            facing = cinema::ToQuat({Number(given[4]), 0, 0});
        }
        if (prefab) {
            Obj* made = nullptr;
            if (!prefabs || !CreatePrefab(prefabs, Str(a[1]), at, &made)) Fail("there is no prefab " + a[1]);
        } else if (Same(a[0], "fire") || Same(a[0], "tarp")) {
            Obj* builder = AnyOf(Builder);
            if (!builder) Fail("the game's builder is not there");
            if (!(Same(a[0], "fire") ? BuildFire : BuildTarp)(builder, at, facing)) Fail("the game built nothing");
        } else {
            if (!system) Fail("the crafting system is not there");
            const Named& r = Pick(recipes, a[0], "building");
            LOGI("autopilot:   %s (%d)", r.name.c_str(), r.id);
            PlaceStructure(system, objects[static_cast<size_t>(&r - recipes.data())], at, facing, false, nullptr, true,
                           false, nullptr);
        }
        LOGI("autopilot:   at %s", At(at).c_str());
        return true;
    }

    bool FindNear(const Args& a, const Frame& f) {
        const auto most = static_cast<size_t>(a.size() > 1 ? std::max(1.0f, Number(a[1])) : 5);
        for (const Found& o : Nearest(a[0], f.playerPos, most))
            LOGI("autopilot:   %6.1f m  %s  %s", o.distance, At(o.position).c_str(), o.name.c_str());
        return true;
    }

    // ---- The mod itself. Nothing of this reaches the ini.

    Feature& Named_(const std::string& id) {
        Feature* f = Feature::Find(Lower(id));
        if (!f || f == this) Fail("the mod has no feature " + id);
        return *f;
    }
    void SetMode(Feature& f, Mode mode) {
        modes_.try_emplace(&f, settings::StoredMode(f));
        settings::TryMode(f, mode);
    }
    bool SetFeature(const Args& a, const Frame&) {
        Mode mode{};
        if (!settings::ParseMode(a[1], &mode)) Fail("\"" + a[1] + "\" is not on, off, always or preset");
        if (!Same(a[0], "all")) {
            SetMode(Named_(a[0]), mode);
            return true;
        }
        for (Feature* f : Feature::All())
            if (!f->Info().hidden && !f->Info().always) SetMode(*f, mode);
        return true;
    }
    void Set(OptionBase& option, const std::string& value) {
        options_.try_emplace(&option, option.Stored());
        if (!option.Set(value)) Fail("\"" + value + "\" is not one of " + option.Range());
        LOGI("autopilot:   %s=%s", option.Key(), option.Get().c_str());
    }
    bool SetOption(const Args& a, const Frame&) {
        for (OptionBase* o : Named_(a[0]).Options())
            if (Same(o->Key(), a[1])) return Set(*o, a[2]), true;
        Fail(a[0] + " has no option " + a[1]);
    }
    bool Mod(const Args& a, const Frame&) {
        suspended_ = !OnOff(a[0]);
        runner::Suspend(suspended_);
        return true;
    }
    bool Quality(const Args& a, const Frame&) { return Set(settings::Get().quality, a[0]), true; }
    bool State(const Args&, const Frame&) {
        for (const Feature* f : Feature::All()) {
            const runner::Status s = runner::StatusOf(*f);
            LOGI("autopilot:   %-24s %-5s %s%s%s, %.3f ms", f->Id(), settings::ModeText(settings::ModeOf(*f)),
                 runner::StateText(s.state), s.reason.empty() ? "" : ": ", s.reason.c_str(), s.averageMs);
        }
        LOGI("autopilot:   together %.3f ms per frame%s", runner::TotalMs(), runner::Suspended() ? ", suspended" : "");
        return true;
    }

    // ---- Results

    bool Mark(const Args& a, const Frame& f) {
        std::string text;
        for (const std::string& w : a) text += (text.empty() ? "" : " ") + w;
        LOGI("autopilot: MARK %.3f %s", f.now - scriptStart_, text.c_str());
        return true;
    }

    bool Fps(const Args& a, const Frame& f) {
        const float seconds = std::max(1.0f, Number(a[0]));
        if (first_) {
            limit_ = seconds + 30;
            samples_.clear();
            samples_.reserve(static_cast<size_t>(seconds * 240));
            cpu_ = main_ = render_ = gpu_ = 0;
            timed_ = 0;
            timings_.Set(Il2CppApi::Get().NewArray(Timing.Get(), 1));
            return false;
        }
        samples_.push_back(static_cast<float>((f.now - lastNow_) * 1000));
        CaptureTimings();
        if (LatestTimings(1, timings_.Get()) > 0) {
            const FrameTiming t = unity::ArrayItems<FrameTiming>(timings_.Get())[0];
            cpu_ += t.cpu;
            main_ += t.cpuMain;
            render_ += t.cpuRender;
            gpu_ += t.gpu;
            ++timed_;
        }
        if (elapsed_ < seconds) return false;
        timings_.Reset();
        std::string label;
        for (size_t i = 1; i < a.size(); ++i) label += (i > 1 ? " " : "") + a[i];
        const FrameStats s = Summarize(samples_);
        const double n = std::max(timed_, 1);
        LOGI("autopilot:   %s: %.1f fps, 1%% low %.1f, worst %.1f ms; cpu %.2f (main %.2f, render %.2f), gpu %.2f ms; "
             "the mod %.3f ms",
             label.c_str(), s.meanFps, s.lowFps, s.worstMs, cpu_ / n, main_ / n, render_ / n, gpu_ / n,
             runner::TotalMs());
        const std::wstring path = Folder() + L"\\fps.csv";
        const bool fresh = StampOf(path) == 0;
        std::ofstream csv(std::filesystem::path(path), std::ios::app);
        if (fresh)
            csv << "script,label,seconds,frames,fps_mean,fps_low_1pct,ms_mean,ms_worst,cpu_ms,cpu_main_ms,"
                   "cpu_render_ms,gpu_ms,mod_ms,mod_on\n";
        csv << file_ << ',' << label << ',' << Fixed(elapsed_, 2) << ',' << s.frames << ',' << Fixed(s.meanFps, 2)
            << ',' << Fixed(s.lowFps, 2) << ',' << Fixed(s.meanMs, 3) << ',' << Fixed(s.worstMs, 2) << ','
            << Fixed(cpu_ / n, 3) << ',' << Fixed(main_ / n, 3) << ',' << Fixed(render_ / n, 3) << ','
            << Fixed(gpu_ / n, 3) << ',' << Fixed(runner::TotalMs(), 4) << ',' << (runner::Suspended() ? 0 : 1) << '\n';
        if (!csv) Fail("fps.csv cannot be written");
        return true;
    }

    static std::wstring ShotPath(const std::string& name) {
        const std::filesystem::path path = PathIn("shots\\" + name);
        std::error_code ec;
        std::filesystem::create_directories(path.parent_path(), ec);
        return path.wstring();
    }
    bool Screenshot(const Args& a, const Frame& f) {
        if (step_ == 0) {
            step_ = 1;
            shot_ = ShotPath(a[0] + ".png");
            DeleteFileW(shot_.c_str());
            Capture(Str(ToUtf8(shot_)), a.size() > 1 ? static_cast<int32_t>(std::clamp(Number(a[1]), 1.0f, 4.0f)) : 1);
            retryAt_ = f.now + 0.2;
            return false;
        }
        note_ = "the picture was not written";
        if (f.now < retryAt_) return false;
        retryAt_ = f.now + 0.2;
        WIN32_FILE_ATTRIBUTE_DATA d;
        return GetFileAttributesExW(shot_.c_str(), GetFileExInfoStandard, &d) && d.nFileSizeLow > 0;
    }
    bool Record(const Args& a, const Frame&) {
        if (Same(a[0], "off")) {
            if (recordStep_ > 0) LOGI("autopilot:   %d pictures", recorded_);
            recordStep_ = 0;
            Film(0);
            EndFilm();
            return true;
        }
        const float fps = std::clamp(a.size() > 1 ? Number(a[1]) : 60.0f, 10.0f, 240.0f);
        if (HasCanvas()) StartFilm(a[0], fps);
        recordFolder_ = ShotPath(a[0] + "\\x");
        recordFolder_.resize(recordFolder_.size() - 2);
        recorded_ = 0;
        recordStep_ = 1 / fps;
        Film(recordStep_);
        return true;
    }
    // For the game and for the mod's own fades alike.
    static void Film(float step) {
        SetCaptureDelta(step);
        world::SetFilmStep(step);
    }

    bool OnFailure(const Args& a, const Frame&) {
        quitOnFailure_ = Same(a[0], "quit");
        if (!quitOnFailure_ && !Same(a[0], "stay")) Fail("onfail quit or onfail stay");
        return true;
    }
    bool Release(const Args&, const Frame&) {
        PutBack();
        SetRunInBackground(true);
        backgroundSet_ = true;
        return true;
    }
    bool Quit(const Args&, const Frame&) {
        QuitGame();
        next_ = commands_.size();
        return true;
    }

    std::string file_ = "autopilot.txt";
    bool begun_ = false, running_ = false;
    uint64_t stamp_ = 0;
    double clock_ = 0, realNow_ = 0;
    double nextLook_ = 0, nextWatch_ = 0, lastNow_ = 0, scriptStart_ = -1;
    std::vector<Command> commands_;
    size_t next_ = 0;
    int failures_ = 0;
    bool quitOnFailure_ = false;
    std::vector<const Feature*> broken_;  // already so before the script

    // The command that runs.
    bool started_ = false, first_ = false;
    int step_ = 0;
    double commandStart_ = 0, elapsed_ = 0, limit_ = 0, retryAt_ = 0, settledAt_ = 0;
    double clickedAt_ = 0;
    std::string note_;
    Vec3 target_{};
    float yaw_ = 0;
    std::wstring shot_;
    std::vector<float> samples_;
    ManagedRef timings_;
    double cpu_ = 0, main_ = 0, render_ = 0, gpu_ = 0;
    int timed_ = 0;

    // What has been changed, for PutBack.
    cinema::CameraHold camera_;
    cinema::FlightPath path_;
    bool flying_ = false;
    float flown_ = 0;
    cinema::PlayerHide hands_;
    bool handsOff_ = false;
    cinema::HudHide hud_;
    bool hintsOff_ = false;
    bool timeSet_ = false, scaleSet_ = false, seasonSet_ = false, weatherSet_ = false, god_ = false;
    float checkWait_ = 0, rainDuration_ = 0;
    bool noEnemies_ = false, aiOff_ = false;
    double enemiesAt_ = 0;
    bool suspended_ = false;
    std::map<Feature*, Mode> modes_;
    std::map<OptionBase*, std::string> options_;
    bool background_ = false, backgroundSet_ = false;
    float recordStep_ = 0;
    int recorded_ = 0;
    std::wstring recordFolder_;
};

const std::vector<Autopilot::Entry>& Autopilot::Table() {
    using A = Autopilot;
    static auto* table = new std::vector<Entry>{
        {"newgame", 0, 1, 300, false, &A::NewGame, "newgame [normal|hard|hardsurvival|peaceful|creative]"},
        {"wait_world", 0, 0, 900, false, &A::WaitWorld, "wait_world"},
        {"wait", 1, 1, 0, false, &A::Wait, "wait SECONDS"},
        {"time", 1, 1, 10, true, &A::Time, "time H[:M]"},
        {"freeze_time", 1, 1, 10, true, &A::FreezeTime, "freeze_time on|off"},
        {"time_speed", 1, 1, 10, true, &A::TimeSpeed, "time_speed FACTOR"},
        {"timescale", 1, 1, 10, true, &A::TimeScale, "timescale FACTOR"},
        {"season", 1, 1, 10, true, &A::Season, "season spring|summer|autumn|winter"},
        {"weather", 1, 1, 10, true, &A::WeatherIs, "weather clear|cloudy|light|medium|heavy|snow|lightning"},
        {"lightning", 0, 0, 10, true, &A::Lightning, "lightning"},
        {"teleport", 3, 4, 15, true, &A::TeleportTo, "teleport X Y|ground Z [YAW]"},
        {"goto", 1, 3, 15, true, &A::Goto, "goto CLASS [NUMBER] [METRES]"},
        {"where", 0, 0, 10, true, &A::Where, "where"},
        {"cam", 1, 7, 10, true, &A::Cam, "cam X Y Z YAW PITCH [ROLL] [FOV], cam here [FOV], cam off"},
        {"path", 1, 3, 30, true, &A::Path, "path FILE [SECONDS] [async]"},
        {"wait_path", 0, 0, 30, true, &A::WaitPath, "wait_path"},
        {"hud", 1, 1, 10, true, &A::Hud, "hud on|off"},
        {"hints", 1, 1, 10, true, &A::Hints, "hints on|off"},
        {"hands", 1, 1, 10, true, &A::Hands, "hands on|off"},
        {"godmode", 1, 1, 10, true, &A::God, "godmode on|off"},
        {"enemies", 1, 1, 10, true, &A::Enemies, "enemies on|off|none"},
        {"give", 1, 2, 10, true, &A::Give, "give ITEM [AMOUNT]"},
        {"equip", 1, 1, 10, true, &A::Equip, "equip ITEM"},
        {"build", 1, 7, 60, true, &A::Build,
         "build list | fire | tarp | RECIPE | prefab NAME, then [METRES]; build at X Y|ground Z YAW NAME; "
         "build beam|wall X Y|ground Z YAW [LOGS]; build beam|wall here [METRES] [SIDEWAYS] [LOGS]; "
         "build gate X Y|ground Z YAW; build gate here [METRES] [SIDEWAYS]"},
        {"find", 1, 2, 10, true, &A::FindNear, "find CLASS [AMOUNT]"},
        {"console", 1, 12, 10, true, &A::ConsoleLine, "console COMMAND [ARGUMENTS]"},
        {"feature", 2, 2, 10, false, &A::SetFeature, "feature ID|all on|off|always|preset"},
        {"option", 3, 3, 10, false, &A::SetOption, "option FEATURE NAME VALUE"},
        {"mod", 1, 1, 10, false, &A::Mod, "mod on|off"},
        {"quality", 1, 1, 10, false, &A::Quality, "quality auto|low|medium|high|ultra"},
        {"state", 0, 0, 10, false, &A::State, "state"},
        {"mark", 1, 40, 10, false, &A::Mark, "mark TEXT"},
        {"fps", 1, 20, 0, false, &A::Fps, "fps SECONDS [LABEL]"},
        {"screenshot", 1, 2, 15, false, &A::Screenshot, "screenshot NAME [SCALE]"},
        {"record", 1, 2, 10, false, &A::Record, "record NAME [FPS], record off"},
        {"onfail", 1, 1, 10, false, &A::OnFailure, "onfail quit|stay"},
        {"release", 0, 0, 10, false, &A::Release, "release"},
        {"quit", 0, 0, 10, false, &A::Quit, "quit"},
    };
    static const bool more = [] {
        for (const auto& list : {InputCommands(), BuildCommands(), LabCommands(), LifeCommands(), FriendCommands(), FilmCommands()})
            for (const MoreCommand& m : list) table->push_back({m.name, m.least, m.most, m.limit, m.world, &A::More, m.usage});
        return true;
    }();
    (void)more;
    return *table;
}

SC_FEATURE(Autopilot);

}  // namespace

std::wstring Folder() { return G().folder.empty() ? host::ModDir() : G().folder; }
void SetFolderForTest(const std::wstring& folder) { G().folder = folder; }
bool SavingBlocked() { return G().block; }
void ForgetForTest() {
    G().folder.clear();
    G().block = false;
}

}  // namespace autopilot
}  // namespace sc
