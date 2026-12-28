// The autopilot's commands that stand in for a person: keys, the view, menus,
// logs and plans.
#include <cmath>

#include "../src/features/autopilot_tools.h"
#include "../src/features/cinema_path.h"
#include "autopilot_pilot.h"

using namespace sc;
using namespace sc_test;

namespace {

const std::string kInput = "UnityEngine.InputSystem.";
const std::string kBuild = "Construction.";

// What the engine is told about a device, as it lies in memory.
struct Change {
    int32_t type;
    uint16_t size, device;
    double time;
    int32_t id, format;
    uint32_t offset;
    uint8_t state;
};
struct Block {
    int32_t format;
    uint32_t byteOffset, bitOffset, sizeInBits;
};

// A pilot with a keyboard and a mouse in front of the game's window.
struct Hands : Pilot {
    std::vector<Change> changes;
    static constexpr uint32_t kBoardAt = 64, kMouseAt = 128;

    Hands() {
        game.SetParent(kInput + "InputDevice", kInput + "InputControl");
        game.SetParent(kInput + "Keyboard", kInput + "InputDevice");
        game.SetParent(kInput + "Mouse", kInput + "InputDevice");
        Obj* board = Device("Keyboard", 1, 'K', kBoardAt);
        const auto& api = Il2CppApi::Get();
        std::string why;
        Il2CppClass* control = api.FindClass("UnityEngine.InputSystem", "InputControl", &why);
        Obj* keys = api.NewArray(control, 110);
        for (uint32_t i = 0; i < 110; ++i)  // key number n is bit n
            reinterpret_cast<Obj**>(api.ArrayData(keys))[i] = Button(kBoardAt, i + 1);
        game.Field<Obj*>(board, "m_Keys") = keys;
        game.SetStatic(kInput + "Keyboard", "current", board);
        Obj* mouse = Device("Mouse", 2, 'M', kMouseAt);
        game.Set(mouse, "leftButton", Button(kMouseAt + 24, 0));
        game.Set(mouse, "rightButton", Button(kMouseAt + 24, 1));
        game.Set(mouse, "middleButton", Button(kMouseAt + 24, 2));
        game.SetStatic(kInput + "Mouse", "current", mouse);
        Focus(true);
        game.On("UnityEngineInternal.Input.NativeInputSystem::QueueInputEvent", [this](Call& c) {
            Change change{};
            std::memcpy(&change, c.Arg<const void*>(0), 29);
            changes.push_back(change);
        });
        EnterWorld();
    }
    Obj* Device(const char* cls, int32_t id, int32_t format, uint32_t at) {
        Obj* device = game.New(kInput + cls);
        game.Field<Block>(device, "m_StateBlock") = {format, at, 0, 256};
        game.Field<int32_t>(device, "m_DeviceId") = id;
        return device;
    }
    Obj* Button(uint32_t at, uint32_t bit) {
        Obj* control = game.New(kInput + "InputControl");
        game.Field<Block>(control, "m_StateBlock") = {0, at + bit / 8, bit % 8, 1};
        return control;
    }
    void Focus(bool on) { game.SetStatic("UnityEngine.Application", "isFocused", on); }
};

// A pilot whose head turns as it is told, but not all the way at once.
struct Eyes : Pilot {
    Vec2 told{};
    float slack = 0;  // degrees of yaw that are always missing

    Eyes() {
        EnterWorld();
        game.On(kPlayer + "::SetLookRotation", [this](Call& c) {
            CHECK(!c.Arg<bool>(1));  // it would keep the old rotation
            told = c.Arg<Vec2>(0);
            Turn({told.y - slack, -told.x, 0});
        });
    }
    void Turn(cinema::Angles a) {
        game.frame.cameraRot = cinema::ToQuat(a);
        game.frame.cameraForward = Forward(game.frame.cameraRot);
    }
    float OffFrom(Vec3 point) {
        const Vec3 way = Normalized(point - game.frame.cameraPos);
        return std::acos(std::min(1.0f, Dot(way, game.frame.cameraForward))) * 57.29578f;
    }
};

// A pilot in a game that builds with logs, 4 m long.
struct Carpenter : Pilot {
    Obj *beams = nullptr, *walls = nullptr, *profile = nullptr;
    std::map<Obj*, std::pair<Obj*, Obj*>> data;  // ModulePlaceData -> target, profile
    std::vector<Vec3> beamAt, beamAxis;
    std::map<Obj*, Vec3> position, axis;
    std::map<Obj*, std::vector<Obj*>> logs;  // structure -> its logs
    std::map<Obj*, int32_t> direction;       // TargetInfo.Structures -> what was set
    size_t wallHolds = 6;
    bool refuse = false;

    Carpenter() {
        game.SetParent(kBuild + "PlaceBeamOnGroundModule", kBuild + "ConstructionModule");
        game.SetParent(kBuild + "PlaceWallStructureModule", kBuild + "ConstructionModule");
        game.SetParent(kBuild + "BeamStructure", kBuild + "Structure");
        EnterWorld();
        beams = game.New(kBuild + "PlaceBeamOnGroundModule");
        walls = game.New(kBuild + "PlaceWallStructureModule");
        profile = game.New(kBuild + "TargetInfo");  // any object
        game.On(kBuild + "ConstructionSystem::GetModule", [this](Call& c) {
            const int32_t i = c.Arg<int32_t>(0);
            if (i > 2) game.Throw("out of range");
            c.Return(i == 0 ? profile : i == 1 ? walls : beams);
        });
        Obj* wood = game.New("Sons.Items.Core.ItemData");
        game.On("Sons.Items.Core.ItemDatabaseManager::ItemById",
                [=](Call& c) { c.Return(c.Arg<int32_t>(0) == 78 ? wood : nullptr); });
        game.On(kBuild + "ConstructionModule::TryGetValidProfile", [=, this](Call& c) {
            const bool fits = c.Arg<Obj*>(0) == wood && c.Arg<int32_t>(1) == 1;
            *c.Arg<Obj**>(2) = fits ? profile : nullptr;
            c.Return(fits);
        });
        game.SetStatic(kBuild + "GridSnapSize", "HalfLength", 2.0f);
        game.On(kBuild + "TargetInfo::.ctor", [this](Call& c) {
            for (const char* f : {"<Editing>k__BackingField", "<Support1>k__BackingField"})
                game.Field<Obj*>(c.self, f) = game.New(kBuild + "TargetInfo.Structures");
        });
        game.On(kBuild + "TargetInfo::SetPlacePosition", [this](Call& c) { position[c.self] = c.Arg<Vec3>(0); });
        game.On(kBuild + "TargetInfo::SetPlaceAxis", [this](Call& c) { axis[c.self] = c.Arg<Vec3>(0); });
        game.On(kBuild + "TargetInfo.Structures::Set", [this](Call& c) {
            const auto value = c.Arg<int32_t>(0);
            if (value == 5) {
                direction[c.self] = value;  // Set(Directions)
            } else {
                game.Field<Obj*>(c.self, "<Structure>k__BackingField") = c.Arg<Obj*>(0);
            }
        });
        game.On(kBuild + "ModulePlaceData::.ctor", [this](Call& c) {
            data[c.self] = {c.Arg<Obj*>(0), c.Arg<Obj*>(1)};
            CHECK_EQ(c.Arg<int32_t>(2), 1);
        });
        game.On(kBuild + "BeamStructure::Construction.IWallSupport.GetAllWallSnapPointsDirs", [](Call& c) {
            const auto& api = Il2CppApi::Get();
            std::string why;
            Obj* list = api.NewArray(api.FindClass("Construction", "BeamStructure", &why), 1);
            *reinterpret_cast<int32_t*>(api.ArrayData(list)) = 5;
            c.Return(list);
        });
        game.On(kBuild + "ConstructionSystem::PlaceAction", [this](Call& c) { Place(c.Arg<Obj*>(0), c.Arg<Obj*>(1)); });
        game.On(kBuild + "Structure::GetLastElement",
                [this](Call& c) { c.Return(logs[c.self].empty() ? nullptr : logs[c.self].back()); });
        game.On(kBuild + "Structure::IsCompleted", [this](Call& c) { c.Return(logs[c.self].size() >= wallHolds); });
        game.SetParent("UnityEngine.MeshRenderer", "UnityEngine.Renderer");
        game.ray = [](Vec3 o, Vec3, float distance, RaycastHit* hit) {
            if (o.y > distance + 5) return false;
            hit->point = {o.x, o.x > 11 ? 5.5f : 5.0f, o.z};  // a step to the east
            return true;
        };
    }
    void Place(Obj* module, Obj* with) {
        const auto [target, given] = data.at(with);
        CHECK(given == profile);
        if (refuse) return;
        Obj* editing = game.Field<Obj*>(target, "<Editing>k__BackingField");
        Obj*& structure = game.Field<Obj*>(editing, "<Structure>k__BackingField");
        if (module == beams) {
            beamAt.push_back(position[target]);
            beamAxis.push_back(axis[target]);
        } else {
            Obj* support = game.Field<Obj*>(target, "<Support1>k__BackingField");
            CHECK(game.Field<Obj*>(support, "<Structure>k__BackingField") != nullptr);
            CHECK_EQ(direction[support], 5);
        }
        if (!structure)
            structure = game.Component(game.NewGameObject("logs", {kBuild + "BeamStructure"}), kBuild + "BeamStructure");
        Obj* log = game.NewGameObject("log", {"UnityEngine.MeshRenderer"});
        game.Set(log, "activeInHierarchy", true);
        Bounds bounds{position[target], {2, 0.2f, 2}};
        bounds.center.y += static_cast<float>(logs[structure].size());
        game.Set(game.Component(log, "UnityEngine.MeshRenderer"), "bounds", bounds);
        logs[structure].push_back(log);
    }
};

}  // namespace

TEST(AutopilotKeys_APressIsTheEventTheEngineWouldMake) {
    Hands p;
    CHECK(p.Play("key c 0.6"));
    REQUIRE(p.changes.size() == 2);
    CHECK_EQ(p.changes[0].type, int32_t{0x444C5441});  // DLTA
    CHECK_EQ(p.changes[0].size, uint16_t{29});
    CHECK_EQ(p.changes[0].device, uint16_t{1});
    CHECK_EQ(p.changes[0].format, int32_t{'K'});
    CHECK_EQ(p.changes[0].offset, 17u / 8);  // C is number 17
    CHECK_EQ(int(p.changes[0].state), 1 << 17 % 8);
    CHECK_EQ(int(p.changes[1].state), 0);
    CHECK(p.Logged("t.txt:1 ok, 0.6"));
}

TEST(AutopilotKeys_MouseButtonsAndKeysOfOneByteTogether) {
    Hands p;
    CHECK(p.Play("key lmb down\nkey rmb 0.1\nkey lmb up\nkey lmb up"));
    REQUIRE(p.changes.size() == 4);
    CHECK_EQ(p.changes[0].device, uint16_t{2});
    CHECK_EQ(p.changes[0].offset, 24u);
    CHECK_EQ(int(p.changes[0].state), 1);
    CHECK_EQ(int(p.changes[1].state), 3);  // the left one stays down
    CHECK_EQ(int(p.changes[2].state), 1);
    CHECK_EQ(int(p.changes[3].state), 0);
}

TEST(AutopilotKeys_OnlyKeysThatStayInTheGame) {
    for (const char* key : {"alt", "win", "lwin", "windows", "altgr", "f13", "f0", "printscreen", "delete"}) {
        Hands p;
        CHECK(!p.Play(std::string("key ") + key + " 1"));
        CHECK(p.Logged("is not a key for scripts"));
        CHECK(p.changes.empty());
    }
}

TEST(AutopilotKeys_NothingIsPressedWhileTheWindowIsBehind) {
    Hands p;
    p.Focus(false);
    CHECK(!p.Play("within 2 key c 0.5"));
    CHECK(p.Logged("window is not in front"));
    CHECK(p.changes.empty());
}

TEST(AutopilotKeys_NoKeyStaysDown) {
    const auto lastIsUp = [](Hands& p) { return p.changes.size() == 2 && p.changes[1].state == 0; };
    {
        Hands p;  // the script ends
        CHECK(p.Play("key w down"));
        CHECK(lastIsUp(p));
    }
    {
        Hands p;  // a command fails
        CHECK(!p.Play("key w down\ngive nothing"));
        CHECK(lastIsUp(p));
    }
    {
        Hands p;  // it is switched off in the middle of a press
        p.Script("key w 30");
        p.game.Ticks(10, 0.05f);
        REQUIRE(p.changes.size() == 1);
        p.feature->Reset();
        CHECK(lastIsUp(p));
    }
    {
        Hands p;  // the window goes to the back
        p.Script("key w 30");
        p.game.Ticks(10, 0.05f);
        p.Focus(false);
        CHECK(!p.Finish(2));
        CHECK(lastIsUp(p));
        CHECK(p.Logged("went to the back"));
    }
}

TEST(AutopilotLook_TurnsUntilTheCrosshairIsThere) {
    Eyes p;
    const Vec3 point = p.game.frame.cameraPos + Vec3{-2, -1.5f, -3};
    CHECK(p.Play("look at " + autopilot::At(point)));
    CHECK(p.OffFrom(point) < 0.25f);
    CHECK(p.told.x > 0);  // the game's pitch is positive downwards

    p.slack = 7;  // on a raft, for example, the body's zero is another one
    CHECK(p.PlayNext("look 170 20"));
    const auto now = cinema::ToAngles(p.game.frame.cameraRot);
    CHECK(std::abs(now.yaw - 170) < 0.25f);
    CHECK(std::abs(now.pitch - 20) < 0.25f);
}

TEST(AutopilotLook_AtTheMiddleOfAnObject) {
    Eyes p;
    p.game.SetParent("UnityEngine.MeshRenderer", "UnityEngine.Renderer");
    Obj* lamp = p.game.NewGameObject("lamp", {"UnityEngine.Light", "UnityEngine.MeshRenderer"});
    p.game.Set(p.game.Component(lamp, "UnityEngine.Transform"), "position", Vec3{10, 5, 25});
    p.game.Set(p.game.Component(lamp, "UnityEngine.MeshRenderer"), "bounds", Bounds{{12, 6, 25}, {}});
    CHECK(p.Play("look at Light"));
    CHECK(p.OffFrom({12, 6, 25}) < 0.25f);
    CHECK(!p.PlayNext("look at Light 2"));
    CHECK(p.Logged("there are not that many near by"));
}

TEST(AutopilotLook_AtTheGroundInFront) {
    Eyes p;
    p.game.ray = [](Vec3 o, Vec3, float, RaycastHit* hit) {
        hit->point = {o.x, 5, o.z};
        return true;
    };
    p.Turn({90, 30, 0});  // looks east and up; ahead is measured level
    CHECK(p.Play("look at here 2 -1"));
    CHECK(p.OffFrom({12, 5, 21}) < 0.25f);
    CHECK(!p.PlayNext("look at here"));
}

TEST(AutopilotLook_SaysWhenTheHeadDoesNotFollow) {
    Pilot p;
    CHECK(!p.Play("within 3 look 90 0"));
    CHECK(p.Logged("the view stays 90.0 degrees off"));
    CHECK(!p.PlayNext("cam 1 2 3 0 0\nlook 90 0"));
    CHECK(p.Logged("the film camera has the view"));
}

TEST(AutopilotMenu_OpensTheOptionsWithTheMenusOwnButtons) {
    Pilot p;
    std::map<std::string, Obj*> shown;
    std::map<Obj*, std::string> names;
    std::vector<std::string> pressed;
    const auto show = [&](const std::string& name) {
        Obj* go = p.game.NewGameObject(name.c_str(), {"UnityEngine.UI.Button"});
        Obj* b = p.game.Component(go, "UnityEngine.UI.Button");
        p.game.Set(b, "enabled", true);
        names[b] = name;
        shown[name] = go;
    };
    const std::string tabs = "OptionsPanel/TitlePanel", back = "OptionsPanel/Panel/LeftAnchor/BackButton";
    show("SettingsButton");
    p.game.On("UnityEngine.GameObject::Find", [&](Call& c) {
        const auto at = shown.find(Il2CppApi::Get().StringText(c.Arg<Obj*>(0)));
        c.Return<Obj*>(at == shown.end() ? nullptr : at->second);
    });
    p.game.On("UnityEngine.UI.Selectable::IsInteractable", [&](Call& c) { c.Return(true); });
    p.game.On("UnityEngine.UI.Button::Press", [&](Call& c) {
        pressed.push_back(names[c.self]);
        if (pressed.size() == 2) {  // the first click is swallowed
            show(tabs);
            show(tabs + "/SotfCompleteTitle");
            show(back);
        }
        if (pressed.back() == back) shown.clear();
    });
    p.Script("menu options\nmenu tab mod\nmenu back\ntry menu back\ntry menu tab nonsense");
    CHECK(p.Finish());
    REQUIRE(pressed.size() == 4);
    CHECK_EQ(pressed[1], std::string("SettingsButton"));
    CHECK_EQ(pressed[2], tabs + "/SotfCompleteTitle");
    CHECK_EQ(pressed[3], back);
    CHECK(p.Logged("no menu is open"));
    CHECK(p.Logged("the tabs are gameplay"));
}

TEST(AutopilotMenu_PausesTheGame) {
    Pilot p;
    p.EnterWorld();
    Obj* menu = p.game.Component(p.game.NewGameObject("pause", {"Sons.Gui.PauseMenu"}), "Sons.Gui.PauseMenu");
    p.game.StaticField<Obj*>("Sons.Gui.PauseMenu", "_instance") = menu;
    const auto open = [&](bool on) { p.game.SetStatic("Sons.Gui.PauseMenu", "IsActive", on); };
    p.game.On("Sons.Gui.PauseMenu::Open", [&](Call&) { open(true); });
    p.game.On("Sons.Gui.PauseMenu::Close", [&](Call&) { open(false); });
    CHECK(p.Play("menu pause\nmenu back"));
    CHECK_EQ(p.game.Calls("Sons.Gui.PauseMenu::Open"), 1);
    CHECK(!p.game.GetStatic<bool>("Sons.Gui.PauseMenu", "IsActive"));
}

TEST(AutopilotBuild_ABeamLiesOnTheHighestGroundUnderIt) {
    Carpenter p;
    CHECK(p.Play("build beam 100 7 200 90\nbuild beam here 1.5 -0.5"));
    REQUIRE(p.beamAt.size() == 2);
    CHECK_EQ(p.beamAt[0].y, 7.0f);  // as it was said
    CHECK(std::abs(p.beamAxis[0].x - 1) < 1e-4f);
    // The player stands at 10 5 20 and looks north; the log lies across, with
    // its eastern end on the step.
    CHECK(std::abs(p.beamAt[1].x - 9.5f) < 1e-3f);
    CHECK(std::abs(p.beamAt[1].z - 21.5f) < 1e-3f);
    CHECK_EQ(p.beamAt[1].y, 5.5f);
    CHECK(std::abs(p.beamAxis[1].x - 1) < 1e-4f);
}

TEST(AutopilotBuild_AWallIsABeamWithLogsOnTop) {
    Carpenter p;
    CHECK(p.Play("build wall here 3 0 2"));
    CHECK_EQ(p.beamAt.size(), size_t{1});
    CHECK_EQ(p.game.Calls(kBuild + "ConstructionSystem::PlaceAction"), 3);
    p.wallHolds = 3;
    p.game.ForgetCalls();
    CHECK(p.PlayNext("build wall 0 5 0 0 8"));
    CHECK_EQ(p.game.Calls(kBuild + "ConstructionSystem::PlaceAction"), 4);
    CHECK(p.Logged("as high as it gets; 5 logs less"));
}

// Five logs side by side, as thick as they are, and what makes a gate of them.
TEST(AutopilotBuild_AGateIsAPalisadeWithABar) {
    Carpenter p;
    for (const char* m : {"PlacePilarOnGroundModule", "PlaceDefensiveWallStructureModule", "PlaceDefensiveWallGateStructureModule"})
        p.game.SetParent(kBuild + m, kBuild + "ConstructionModule");
    p.game.SetParent(kBuild + "StructureElement", "UnityEngine.MonoBehaviour");
    Obj* modules[] = {p.game.New(kBuild + "PlacePilarOnGroundModule"),
                      p.game.New(kBuild + "PlaceDefensiveWallStructureModule"),
                      p.game.New(kBuild + "PlaceDefensiveWallGateStructureModule")};
    p.game.On(kBuild + "ConstructionSystem::GetModule", [&](Call& c) {
        if (c.Arg<int32_t>(0) > 2) p.game.Throw("out of range");
        c.Return(modules[c.Arg<int32_t>(0)]);
    });
    // A post is a log placed the other way, the bar is a stick.
    Obj *log = p.game.New("Sons.Items.Core.ItemData"), *stick = p.game.New("Sons.Items.Core.ItemData");
    p.game.On("Sons.Items.Core.ItemDatabaseManager::ItemById", [&](Call& c) {
        c.Return(c.Arg<int32_t>(0) == 78 ? log : c.Arg<int32_t>(0) == 392 ? stick : nullptr);
    });
    p.game.On(kBuild + "ConstructionModule::TryGetValidProfile", [&](Call& c) {
        const bool fits = c.self == modules[2] ? c.Arg<Obj*>(0) == stick && c.Arg<int32_t>(1) == 1
                                               : c.Arg<Obj*>(0) == log && c.Arg<int32_t>(1) == 2;
        *c.Arg<Obj**>(2) = fits ? p.profile : nullptr;
        c.Return(fits);
    });
    p.game.On(kBuild + "ModulePlaceData::.ctor", [&](Call& c) { p.data[c.self] = {c.Arg<Obj*>(0), c.Arg<Obj*>(1)}; });
    p.game.On(kBuild + "TargetInfo::.ctor", [&](Call& c) {
        for (const char* f : {"<Editing>k__BackingField", "<Support1>k__BackingField", "<Support2>k__BackingField"})
            p.game.Field<Obj*>(c.self, f) = p.game.New(kBuild + "TargetInfo.Structures");
    });
    p.game.On(kBuild + "TargetInfo.Structures::Set", [&](Call& c) { p.direction[c.self] = c.Arg<int32_t>(0); });
    p.game.On(kBuild + "StructureElement::get_Size", [](Call& c) { c.Return(Vec3{0.4f, 0.4f, 4}); });
    p.wallHolds = 5;
    std::vector<Obj*> placed;
    std::vector<Vec3> at;
    p.game.On(kBuild + "ConstructionSystem::PlaceAction", [&](Call& c) {
        Obj* target = p.data.at(c.Arg<Obj*>(1)).first;
        Obj* editing = p.game.Field<Obj*>(target, "<Editing>k__BackingField");
        Obj*& structure = p.game.Field<Obj*>(editing, "<Structure>k__BackingField");
        placed.push_back(c.Arg<Obj*>(0));
        at.push_back(p.position[target]);
        if (c.Arg<Obj*>(0) == modules[2]) {
            CHECK_EQ(p.direction[editing], 0);
            CHECK_EQ(p.direction[p.game.Field<Obj*>(target, "<Support1>k__BackingField")], 2);
            CHECK_EQ(p.direction[p.game.Field<Obj*>(target, "<Support2>k__BackingField")], 2);
        }
        if (!structure)
            structure = p.game.Component(p.game.NewGameObject("logs", {kBuild + "BeamStructure"}), kBuild + "BeamStructure");
        p.logs[structure].push_back(
            p.game.Component(p.game.NewGameObject("log", {kBuild + "StructureElement"}), kBuild + "StructureElement"));
    });
    CHECK(p.Play("build gate here 3"));
    REQUIRE(placed.size() == 6);
    CHECK(placed[0] == modules[0] && placed[1] == modules[1] && placed[4] == modules[1] && placed[5] == modules[2]);
    for (int i = 1; i < 5; ++i) CHECK(std::abs(at[i].x - at[i - 1].x - 0.4f) < 1e-3f && at[i].y == at[0].y);
    CHECK(p.Logged("a gate at"));
    p.wallHolds = 9;  // another version of the game
    CHECK(!p.PlayNext("build gate here 3"));
    CHECK(p.Logged("not whole after five logs"));
}

TEST(AutopilotBuild_ARefusedLogIsAFailure) {
    {
        Carpenter p;
        p.refuse = true;
        CHECK(!p.Play("build beam here"));
        CHECK(p.Logged("the game refused the log"));
    }
    Pilot p;  // no building system
    CHECK(!p.Play("build beam here"));
    CHECK(p.Logged("the game's building system is not there"));
}

TEST(AutopilotBuild_LooksAtWhatItBuilt) {
    Carpenter p;
    float yaw = 0, pitch = 0;
    p.game.On(kPlayer + "::SetLookRotation", [&](Call& c) {
        pitch = -c.Arg<Vec2>(0).x;
        yaw = c.Arg<Vec2>(0).y;
        p.game.frame.cameraRot = cinema::ToQuat({yaw, pitch, 0});
    });
    CHECK(p.Play("build beam 10 5 24 90\nbuild beam 14 5 20 0\nlook at built 1"));
    CHECK(std::abs(yaw - 90) < 0.3f);
    CHECK(p.PlayNext("look at built 2"));
    CHECK(std::abs(yaw) < 0.3f);
    CHECK(pitch < 0);
    const float level = pitch;
    CHECK(p.PlayNext("look at built 2 0.5"));  // that much above the middle of its side
    CHECK(pitch > level + 3);
    CHECK(!p.PlayNext("look at built 3"));
}

TEST(AutopilotBuild_AimsAtTheSideOfALogUnderAnother) {
    Carpenter p;
    Vec2 told{};
    p.game.On(kPlayer + "::SetLookRotation", [&](Call& c) {
        told = c.Arg<Vec2>(0);
        p.game.frame.cameraRot = cinema::ToQuat({told.y, -told.x, 0});
    });
    CHECK(p.Play("build wall 10 5 22 90 1\nlook at built 2"));
    const Vec3 eyes = p.game.frame.cameraPos;
    const float down = std::atan2(eyes.y - 5, 22 - 0.2f - eyes.z) * 57.29578f;
    CHECK(std::abs(told.x - down) < 0.3f);
}

TEST(AutopilotBuild_ExpectsWhatTheScriptSays) {
    Carpenter p;
    CHECK(p.Play("build wall here 2 0 1\nexpect logs 2\nexpect plan off"));
    const auto ray = p.game.ray;
    p.game.ray = [](Vec3 o, Vec3, float distance, RaycastHit* hit) {  // open and flat
        hit->point = {o.x, 5, o.z};
        return distance > 100;
    };
    p.game.On("TheForest.Utils.PlayerTeleportUtil::GotoPosition", [&](Call& c) { p.game.frame.playerPos = c.Arg<Vec3>(0); });
    CHECK(p.PlayNext("clearing\nexpect logs 0"));  // a new site
    p.game.ray = ray;
    p.logs.clear();
    CHECK(p.PlayNext("build wall here 2 0 1\nexpect logs 2"));
    p.game.Set(p.logs.begin()->second[0], "activeInHierarchy", false);  // one was taken away
    CHECK(p.PlayNext("expect logs 1"));
    CHECK(!p.PlayNext("expect logs 2"));
    CHECK(p.Logged("not done after 3 s: 1 of the logs stand, not 2"));
    CHECK(!p.PlayNext("expect plan on"));
    CHECK(p.Logged("no plan is in the hand"));
}

TEST(AutopilotBuild_ExpectsSomethingToUse) {
    Carpenter p;
    Obj* offered = nullptr;
    p.game.On("Sons.Gameplay.Grabber.Grabber::get_FocusedItemGO", [&](Call& c) { c.Return(offered); });
    CHECK(p.Play("expect usable nothing"));
    offered = p.game.NewGameObject("StickPickup(Clone)");
    CHECK(p.PlayNext("expect usable stick"));
    CHECK(!p.PlayNext("expect usable log"));
    CHECK(p.Logged("the key E would take StickPickup(Clone)"));
    CHECK(!p.PlayNext("expect usable nothing"));
    offered = nullptr;
    CHECK(!p.PlayNext("expect usable stick"));
    CHECK(p.Logged("there is nothing for the key E"));
}

TEST(AutopilotBuild_FindsAClearing) {
    Pilot p;
    p.EnterWorld();  // at 10 5 20
    // A slope that ends 30 m to the east; a stump stands on the first flat place.
    const auto height = [](float x) { return x < 40 ? 5 + (40 - x) * 0.5f : 5.0f; };
    Vec3 stump{1e6f, 0, 0};
    p.game.ray = [&](Vec3 o, Vec3, float distance, RaycastHit* hit) {
        const float top = SqrDistance({o.x, 0, o.z}, {stump.x, 0, stump.z}) < 4 ? height(o.x) + 1 : height(o.x);
        const float y = distance > 100 ? height(o.x) : top;  // the long rays are for the ground
        if (distance <= 100 && top == height(o.x)) return false;
        if (o.y - y > distance) return false;
        hit->point = {o.x, y, o.z};
        return true;
    };
    std::vector<Vec3> to;
    p.game.On("TheForest.Utils.PlayerTeleportUtil::GotoPosition", [&](Call& c) {
        to.push_back(c.Arg<Vec3>(0));
        p.game.frame.playerPos = to.back();
        if (to.size() == 1) stump = to.back() + Vec3{2.5f, 0, 0};  // appears with the player
    });
    CHECK(p.Play("clearing"));
    REQUIRE(to.size() >= 2);
    CHECK(to.back().x >= 44);  // five metres of flat ground around it, almost
    CHECK(Distance(to.back(), stump) > 4);
    CHECK(p.Logged("a clearing at"));
}

TEST(AutopilotBuild_APlaceForAWholeBuilding) {
    Pilot p;
    p.EnterWorld();
    const std::string structures = "Sons.Crafting.Structures.StructureCraftingSystem";
    Obj* system = p.game.Component(p.game.NewGameObject("structures", {structures}), structures);
    Obj* database = p.game.New("Sons.Crafting.Structures.StructureRecipeDatabase");
    Obj* cabin = p.game.New("Sons.Crafting.Structures.StructureRecipe");
    p.game.Field<Obj*>(cabin, "_displayName") = p.game.String("Small Log Cabin");
    p.game.Field<Obj*>(database, "_recipes") = p.game.List({cabin});
    p.game.Field<Obj*>(system, "_recipeDatabase") = database;
    Vec3 at{};
    Quat facing{};
    p.game.On(structures + "::PlaceStructureNode", [&](Call& c) {
        at = c.Arg<Vec3>(1);
        facing = c.Arg<Quat>(2);
    });
    CHECK(p.Play("build at 100 20 300 90 \"log cabin\"\ntry build at 1 2 3"));
    CHECK_EQ(at.x, 100.0f);
    CHECK_EQ(at.y, 20.0f);
    CHECK(std::abs(cinema::ToAngles(facing).yaw - 90) < 0.01f);
    CHECK(p.Logged("build at X Y|ground Z YAW NAME"));

    // The same building as a plan in the hand, taken as the book does it.
    const std::string action = "TheForest.Player.Actions.PlayerStructurePlaceAction";
    Obj* actions = p.game.NewGameObject("SpecialActions", {action});
    p.game.SetStatic(kPlayer, "SpecialActions", actions);
    Obj* place = p.game.Component(actions, action);
    p.game.Field<Obj*>(place, "_structureCraftingSystem") = system;
    Obj* taken = nullptr;
    p.game.On(action + "::EnterPlacementMode", [&](Call& c) {
        taken = c.Arg<Obj*>(0);
        CHECK(!c.Arg<bool>(1));
        p.game.Set(place, "InPlacementMode", true);
    });
    p.game.On(action + "::ExitPlacementMode", [&](Call&) { p.game.Set(place, "InPlacementMode", false); });
    CHECK(p.PlayNext("plan \"log cabin\""));
    CHECK(taken == cabin);
    CHECK(p.game.Get<bool>(place, "InPlacementMode"));  // it stays for the next script
    p.feature->Reset();
    CHECK(!p.game.Get<bool>(place, "InPlacementMode"));
}

// The scripts in tools/autopilot: every line is a command there is, with the
// right number of words. That is looked at before the first one runs.
TEST(AutopilotScripts_AllLinesAreCommands) {
    Pilot p;
    const auto folder = std::filesystem::path(SC_SOURCE_DIR) / L"tools" / L"autopilot";
    std::vector<std::string> names;
    for (const auto& file : std::filesystem::directory_iterator(folder)) {
        std::filesystem::copy_file(file.path(), p.dir.Path() / file.path().filename());
        names.push_back(file.path().filename().string());
    }
    CHECK(names.size() >= 4);
    for (const std::string& name : names) {
        LogOpen(p.dir.Str() + L"\\log.txt", LogLevel::Info);
        CHECK(p.feature->SetFromText(name));
        p.game.Ticks(3, 0.05f);
        CHECK(p.Logged(("==== " + name).c_str()));  // else the log has the line and what is wrong with it
    }
}
