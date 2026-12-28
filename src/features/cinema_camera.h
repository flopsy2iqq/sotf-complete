#pragma once
// Taking the game's main camera out of the player's head and putting it back.
// Shared by the photo and flight camera (cinema.cpp) and the autopilot.
//
// It stays the game's own main camera, on purpose. The game has one point that
// everything follows, Endnight.Utilities.ActiveWorldLocation, and that is tied
// to the transform of the main camera: which trees, rocks and creatures exist
// near by, their levels of detail, culling, rain and snow around the viewer,
// and the place of the listener. A second camera would have to be registered
// there and would miss the game's image effects, DLSS and frame generation. So
// the camera is moved the way the game's own console command "freecamera" does
// it: the player's view is locked, the camera is taken off the head, and
// nothing else of the game writes to it.
//
// The camera's movement gives right motion vectors by itself, because the
// render pipeline remembers the last frame's matrices. After a jump they would
// describe a flight at kilometres per second; Place with cut = true tells the
// pipeline to forget its history, as after a change of scene.
#include <string>
#include <vector>

#include "cinema_path.h"
#include "unity.h"

namespace sc::cinema {

bool CameraReady(std::string* error);  // for FeatureInfo::needs

// Only one holder at a time; Take is refused while another one has the camera.
class CameraHold {
public:
    // false with the reason when it is not the moment: no world, the inventory
    // is open, a cutscene runs. alone: nobody else is in this game; the body is
    // then also marked as busy, which the game would tell other players.
    bool Take(bool alone, std::string* why);
    // The camera is out, and both it and the player are still there.
    bool Held() const;
    void Place(const Pose& pose, bool cut);
    // The game shows a scene through the player's eyes: knocked out, dead,
    // asleep. Or the player opened something that is not the world.
    static bool NeededByTheGame();
    // Back into the head. Works from any state, also when the world is gone.
    // forAScene: how the player stands is the scene's business from now on.
    void Release(bool forAScene = false);
    ~CameraHold() = default;

private:
    bool taken_ = false;
    ManagedRef camera_, transform_, parent_, player_, rotator_, fov_;
    // What the camera hangs on while it is out. The game goes on writing its height
    // in its parent for whatever is in the hands: without a parent that is the
    // height in the world, and the camera went under the ground.
    unity::OwnObject hook_;
    Vec3 localPosition_{};
    Quat localRotation_ = kIdentity;
    Vec3 localScale_{1, 1, 1};
    float fieldOfView_ = 60;
    bool rotatorOn_ = false, fovOn_ = false, busy_ = false;
    bool placed_ = false;
    Vec3 last_{};
};

// The main camera as it is now, whoever moves it.
Pose CurrentPose();
// Tells the render pipeline that the next frame has nothing to do with the last.
void ForgetHistory(Obj* camera);

// The player's body, hands and everything they hold and wear: not drawn while
// hidden. What they pick up meanwhile is found within a tenth of a second.
class PlayerHide {
public:
    void Update(double now);  // every tick while they are to stay hidden
    void Restore();
    bool Active() const { return active_; }
    size_t Count() const { return hidden_.size(); }

private:
    bool active_ = false;
    double next_ = 0;
    std::vector<int32_t> hidden_;  // renderers, by instance id
};

// Everything of the interface, by the game's own switch.
class HudHide {
public:
    void Hide();
    void Restore();
    bool Active() const { return active_; }

private:
    bool active_ = false;
};

}  // namespace sc::cinema
