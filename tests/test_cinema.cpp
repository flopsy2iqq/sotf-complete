// cinema.cpp: the camera leaves the head, flies, and everything is as before
// when it is back.
#include "../src/features/cinema.h"

#include <fstream>
#include <set>
#include <sstream>

#include "../src/features/cinema_path.h"
#include "fake_game.h"
#include "runner.h"
#include "temp_dir.h"
#include "test_framework.h"

using namespace sc;
using namespace sc_test;

namespace {

const std::string kPlayer = "TheForest.Utils.LocalPlayer";
constexpr int kF8 = 289, kF9 = 290, kEsc = 27, kReturn = 13, kBack = 8, kShift = 304;

struct Photo {
    TempDir dir{L"cinema"};
    FakeGame game;
    Feature* feature = nullptr;
    std::set<int> held, down, up;
    float mouseX = 0, mouseY = 0, wheel = 0;
    Obj* head = nullptr;
    Obj* rotator = nullptr;

    Photo() {
        cinema::SetFolderForTest(dir.Str());
        feature = &game.Only("cinema");
        game.EnterWorld({10, 5, 20});
        game.SetStatic(kPlayer, "GameObject", unity::GameObjectOf(game.frame.player));
        game.SetStatic(kPlayer, "FpCharacter",
                       game.Component(game.NewGameObject("body", {"FirstPersonCharacter"}), "FirstPersonCharacter"));
        rotator = game.Component(game.NewGameObject("rotator", {"SimpleMouseRotator"}), "SimpleMouseRotator");
        game.Set(rotator, "enabled", true);
        game.SetStatic(kPlayer, "CamRotator", rotator);
        head = game.Component(game.NewGameObject("head"), "UnityEngine.Transform");
        game.Set(camera(), "parent", head);
        const auto keys = [this](const char* name, const std::set<int>& set) {
            game.On(std::string("UnityEngine.Input::") + name, [&set](Call& c) { c.Return(set.count(c.Arg<int32_t>(0)) > 0); });
        };
        keys("GetKey", held);
        keys("GetKeyDown", down);
        keys("GetKeyUp", up);
        game.On("UnityEngine.Input::GetAxisRaw", [this](Call& c) {
            c.Return(Il2CppApi::Get().StringText(c.Arg<Obj*>(0)) == "Mouse X" ? mouseX : mouseY);
        });
        game.On("UnityEngine.Input::get_mouseScrollDelta", [this](Call& c) { c.Return(Vec2{0, wheel}); });
    }
    ~Photo() {
        settings::SetMode(*feature, Mode::kOff);
        runner::SettingsChanged();
        game.Ticks(1);
        cinema::SetFolderForTest({});
    }
    void Press(int key) {
        down = {key};
        game.Ticks(1);
        down.clear();
    }
    void Release(int key) {
        up = {key};
        game.Ticks(1);
        up.clear();
    }
    void Hold(int key, int ticks, float dt = 0.016f) {
        held.insert(key);
        game.Ticks(ticks, dt);
        held.erase(key);
    }
    Obj* camera() { return game.frame.cameraTransform; }
    Vec3 Position() { return game.Get<Vec3>(camera(), "position"); }
    bool Out() { return game.Get<Obj*>(camera(), "parent") != head; }
    std::string Points() {
        std::ifstream f(dir.Path() / L"camera.txt", std::ios::binary);
        std::ostringstream all;
        all << f.rdbuf();
        return all.str();
    }
};

}  // namespace

TEST(CinemaKeys_NamesOfKeys) {
    CHECK_EQ(cinema::ParseKey("F9")->code, 290);
    CHECK_EQ(cinema::ParseKey("k")->code, 107);
    CHECK_EQ(cinema::ParseKey("Num3")->code, 259);
    CHECK_EQ(cinema::ParseKey("PageDown")->code, 281);
    const auto combined = cinema::ParseKey("Ctrl + Shift + 5");
    REQUIRE(combined.has_value());
    CHECK(combined->ctrl && combined->shift && !combined->alt);
    CHECK_EQ(combined->code, 53);
    CHECK_EQ(cinema::ParseKey("none")->code, 0);
    CHECK(!cinema::ParseKey("F16"));
    CHECK(!cinema::ParseKey("Foo+K"));
    CHECK(!cinema::ParseKey("Banana"));
}

// The camera hangs on an object of the scale 0.4, and the engine keeps its size
// in the world when it leaves. 0.1.0 brought it back 0.4 times as large each
// time, and with it the trigger that finds what "E" can use: the prompt showed
// only right beside a thing.
TEST(Cinema_TheCameraComesBackInItsOwnSize) {
    Photo p;
    const Vec3 head{0.4f, 0.4f, 0.4f};
    p.game.Set(p.head, "localScale", head);
    p.game.On("UnityEngine.Transform::SetParent", [&](Call& c) {
        Obj* before = p.game.Get<Obj*>(c.self, "parent");
        const Vec3 own = p.game.Get<Vec3>(c.self, "localScale");
        const float from = before == p.head ? head.x : 1, to = c.Arg<Obj*>(0) == p.head ? head.x : 1;
        if (c.Arg<bool>(1)) p.game.Set(c.self, "localScale", own * (from / to));
        p.game.Set(c.self, "parent", c.Arg<Obj*>(0));
    });
    for (int round = 0; round < 3; ++round) {
        p.Press(kF9);
        CHECK(p.Out());
        p.Press(kF9);
        CHECK(!p.Out());
        CHECK_EQ(p.game.Get<Vec3>(p.camera(), "localScale").x, 1.0f);
    }
}

// With a gun or the lighter in the hand the game writes the camera's height in its
// parent on every frame. A camera without a parent went to the height of zero in
// the world with that, under the ground.
TEST(Cinema_AThingInTheHandDoesNotPullItUnderTheGround) {
    Photo p;
    const auto thing = [&] {
        Obj* parent = p.game.Get<Obj*>(p.camera(), "parent");
        const float ground = parent ? p.game.Get<Vec3>(parent, "position").y : 0;
        Vec3 at = p.Position();
        at.y = ground + 0.02f;
        p.game.Set(p.camera(), "position", at);
    };
    p.game.Set(p.head, "position", p.Position());
    const float before = p.Position().y;
    p.Press(kF9);
    for (int i = 0; i < 20; ++i) {
        thing();
        CHECK(std::fabs(p.Position().y - before) < 0.05f);
        p.game.Ticks(1);
    }
    p.Hold('e', 60);
    const float high = p.Position().y;
    CHECK(high > before + 1);
    thing();
    CHECK(std::fabs(p.Position().y - high) < 0.05f);
}

TEST(Cinema_TheCameraLeavesTheHeadFliesAndComesBack) {
    Photo p;
    p.game.Ticks(5);
    CHECK(!p.Out());
    p.Press(kF9);
    CHECK(p.Out());
    CHECK(!p.game.Get<bool>(p.rotator, "enabled"));
    CHECK_EQ(p.game.Calls("Sons.Input.InputSystem::SetState"), 1);
    p.game.Ticks(1);
    CHECK_EQ(p.game.Calls("Sons.Gui.UiManager::SetShowAllOffUserOverride"), 1);
    const Vec3 start = p.Position();
    p.Hold('w', 120);
    const Vec3 flown = p.Position();
    CHECK(flown.z - start.z > 6 && flown.z - start.z < 12);  // two seconds at 6 m/s, with a soft start
    CHECK(std::fabs(flown.x - start.x) < 0.01f);
    p.Hold('e', 60);
    CHECK(p.Position().y > flown.y + 1);
    p.Release(kEsc);
    CHECK(p.game.Get<Obj*>(p.camera(), "parent") == p.head);
    CHECK(p.game.Get<bool>(p.rotator, "enabled"));
    CHECK_EQ(p.game.Calls("Sons.Input.InputSystem::SetState"), 2);
    CHECK_EQ(p.game.Calls("Sons.Gui.UiManager::SetShowAllOffUserOverride"), 2);
    CHECK_EQ(p.game.Calls("FirstPersonCharacter::UnLockView"), 1);
}

TEST(Cinema_TheMouseTurnsItAndTheFastKeySpeedsItUp) {
    Photo p;
    p.Press(kF9);
    p.mouseX = 10;
    p.game.Ticks(75);  // 75 x 10 x 0.12 = 90 degrees
    p.mouseX = 0;
    p.game.Ticks(100);
    const Vec3 east = Forward(p.game.Get<Quat>(p.camera(), "rotation"));
    CHECK(east.x > 0.99f);
    const Vec3 a = p.Position();
    p.Hold('w', 60);
    const float slow = p.Position().x - a.x;
    p.game.Ticks(200);
    const Vec3 b = p.Position();
    p.held.insert(kShift);
    p.Hold('w', 60);
    p.held.clear();
    CHECK(p.Position().x - b.x > slow * 4);
}

TEST(Cinema_BeforeAndAfterKeepsTheCameraWhereItIs) {
    Photo p;
    p.Press(kF8);
    CHECK(!runner::Suspended());  // only with the camera out: nobody switches the mod off by accident
    p.Press(kF9);
    p.game.Ticks(3);
    const Vec3 at = p.Position();
    p.Press(kF8);
    CHECK(runner::Suspended());
    p.game.Ticks(10);
    CHECK(p.Out());
    CHECK(Distance(p.Position(), at) < 0.001f);
    p.Press(kF8);
    CHECK(!runner::Suspended());
    p.Press(kF8);
    p.Press(kF9);  // leaving switches the mod on again
    CHECK(!runner::Suspended());
    CHECK(!p.Out());
}

TEST(Cinema_PointsAreKeptInAFileAndFlown) {
    Photo p;
    p.Press(kF9);
    p.Press('k');
    p.Hold('w', 200);
    p.game.Ticks(300);
    p.Press('k');
    p.Hold('d', 50);
    p.Press('k');
    p.Press(kBack);  // the third one was a mistake
    cinema::FlightPath path;
    std::string why;
    CHECK(path.Parse(p.Points(), &why));
    REQUIRE(path.Points().size() == 2);
    const Vec3 first = path.Points()[0].position, last = path.Points()[1].position;
    p.Press(kReturn);
    CHECK(Distance(p.Position(), first) < 0.1f);
    p.game.Ticks(static_cast<int>(path.Seconds() / 0.016f) + 60);
    CHECK(Distance(p.Position(), last) < 0.05f);
    p.Press(kReturn);
    p.game.Ticks(30);
    p.Hold('s', 1);  // any key of the flight takes it over
    const float z = p.Position().z;
    p.game.Ticks(200);
    CHECK(p.Position().z < z + 1);
}

TEST(Cinema_InAGameWithOthersItStaysNearAndTouchesNothingShared) {
    Photo p;
    p.game.frame.role = Role::kClient;
    p.Press(kF9);
    CHECK(p.Out());
    CHECK_EQ(p.game.Calls("FirstPersonCharacter::SetIsInMidAction"), 0);  // the game would send that on
    p.held.insert(kShift);
    p.Hold('w', 600, 0.05f);
    CHECK(Distance(p.Position(), p.game.frame.playerPos) < 60.1f);
    p.Press('t');
    CHECK_EQ(p.game.GetStatic<float>("UnityEngine.Time", "timeScale"), 1.0f);
}

TEST(Cinema_TimeStopsAloneAndGoesOnWhenItIsBack) {
    Photo p;
    p.Press(kF9);
    p.Press('t');
    CHECK_EQ(p.game.GetStatic<float>("UnityEngine.Time", "timeScale"), 0.0f);
    p.Press(kF9);
    CHECK_EQ(p.game.GetStatic<float>("UnityEngine.Time", "timeScale"), 1.0f);
}

TEST(Cinema_NotWhileThePlayerIsBusy) {
    Photo p;
    p.game.SetStatic<int32_t>(kPlayer, "CurrentView", 3);
    p.Press(kF9);
    CHECK(!p.Out());
    p.game.SetStatic<int32_t>(kPlayer, "CurrentView", 2);
    p.game.frame.paused = true;
    p.Press(kF9);
    CHECK(!p.Out());
    CHECK_EQ(p.game.Calls("Sons.Input.InputSystem::SetState"), 0);
}

// An enemy may knock the player out meanwhile. The game shows that through the
// player's eyes, and what it sets for its scene is not the camera's to undo.
TEST(Cinema_ComesBackWhenThePlayerIsKnockedOut) {
    Photo p;
    Obj* stats = p.game.New("PlayerStats");
    p.game.SetStatic(kPlayer, "Stats", stats);
    p.Press(kF9);
    p.game.Ticks(3);
    REQUIRE(p.Out());
    const int cleared = p.game.Calls("FirstPersonCharacter::SetIsInMidAction");
    const int unlocked = p.game.Calls("FirstPersonCharacter::UnLockView");
    p.game.On("PlayerStats::IsDying", [](Call& c) { c.Return(true); });
    p.game.Ticks(1);
    CHECK(!p.Out());
    CHECK_EQ(p.game.Calls("FirstPersonCharacter::SetIsInMidAction"), cleared);
    CHECK_EQ(p.game.Calls("FirstPersonCharacter::UnLockView"), unlocked);
    p.Press(kF9);  // and not out again as long as it lasts
    CHECK(!p.Out());
}

TEST(Cinema_ComesBackWhenTheGameShowsSomethingElse) {
    Photo p;
    p.Press(kF9);
    p.game.Ticks(3);
    REQUIRE(p.Out());
    p.game.SetStatic<int32_t>(kPlayer, "CurrentView", 7);
    p.game.Ticks(1);
    CHECK(!p.Out());
}

TEST(Cinema_TheWorldMayEndWhileItIsOut) {
    Photo p;
    p.Press(kF9);
    p.game.Ticks(5);
    p.game.LeaveWorld();
    p.game.Ticks(5);
    CHECK(runner::StatusOf(*p.feature).state == runner::State::kWaiting);
    CHECK_EQ(p.game.Calls("Sons.Input.InputSystem::SetState"), 2);
}

TEST(Cinema_OnAndOffTenTimesLeavesNothingBehind) {
    Photo p;
    const auto toggle = [&](Mode mode) {
        settings::SetMode(*p.feature, mode);
        runner::SettingsChanged();
        p.game.Ticks(3);
    };
    p.Press(kF9);
    toggle(Mode::kOff);
    const int handles = Fake()->handles();
    for (int i = 0; i < 10; ++i) {
        toggle(Mode::kOn);
        p.Press(kF9);
        p.Hold('w', 5);
        CHECK(p.Out());
        toggle(Mode::kOff);
        CHECK(!p.Out());
        CHECK_EQ(p.game.Get<float>(p.game.frame.camera, "fieldOfView"), 60.0f);
    }
    CHECK_EQ(Fake()->handles(), handles);
}

TEST(Cinema_IsOffWhenANameIsMissing) {
    FakeGame game({"FirstPersonCharacter::LockView"});
    Feature& f = game.Only("cinema");
    game.EnterWorld();
    game.Ticks(3);
    CHECK(runner::StatusOf(f).state == runner::State::kUnavailable);
}
