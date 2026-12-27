#pragma once
// A flight of the camera: points, and one smooth curve through them that is
// flown at a constant speed. Pure arithmetic, without the game. Used by the
// photo and flight camera (cinema.cpp) and by the autopilot's "path" command.
//
// The file is plain text, one thing per line, '#' starts a comment:
//     seconds 20        how long the whole flight takes, or
//     speed 6           metres per second (the default); the last of the two wins
//     ease 1.5          seconds of speeding up and of slowing down
//     look 10 25 -300   keep looking at this place; without it the camera turns
//                       from the direction of one point to that of the next
//     x y z yaw pitch [roll] [fov]
// yaw is the compass direction in degrees (0 = +z, 90 = +x), pitch is up, roll
// tilts to the left. "where" of the autopilot and the photo camera print
// points in this very form.
#include <string>
#include <vector>

#include "types.h"

namespace sc::cinema {

struct Pose {
    Vec3 position{};
    Quat rotation = kIdentity;
    float fov = 60;
};

struct Angles {
    float yaw = 0, pitch = 0, roll = 0;  // degrees
};
Quat ToQuat(Angles angles);
Angles ToAngles(Quat rotation);
Quat Mul(Quat a, Quat b);  // first b, then a
// Looks from `from` at `at`; roll in degrees.
Quat LookAt(Vec3 from, Vec3 at, float roll = 0);
float AngleBetween(Quat a, Quat b);  // degrees
// Numbers for a line of a path file: "x y z yaw pitch roll fov".
std::string PoseText(const Pose& pose);

class FlightPath {
public:
    // false with the line number and the reason in *error; *this is unchanged then.
    bool Parse(const std::string& text, std::string* error);
    void SetPoints(std::vector<Pose> points);
    const std::vector<Pose>& Points() const { return points_; }
    // 0 = by speed.
    void SetSeconds(float seconds) { fixedSeconds_ = seconds; }
    void SetSpeed(float metresPerSecond);
    void SetEase(float seconds) { ease_ = seconds < 0 ? 0 : seconds; }

    bool Ready() const { return points_.size() >= 2; }
    float Metres() const { return cumulative_.empty() ? 0 : cumulative_.back(); }
    float Seconds() const;
    // Where the camera is after so many seconds; before the start and after the
    // end it stands at the first and the last point.
    Pose At(float seconds) const;

private:
    void Build();
    Pose Curve(float u) const;  // u: the number of the point, with a fraction
    float Travelled(float seconds) const;

    std::vector<Pose> points_;
    std::vector<float> knots_;       // one per point, from the distances between them
    std::vector<float> cumulative_;  // the length up to sample i
    float fixedSeconds_ = 0, speed_ = 6, ease_ = 1.5f;
    bool look_ = false;
    Vec3 lookAt_{};
};

}  // namespace sc::cinema
