// cinema_path.h: the curve, the speed and the file of a flight.
#include "../src/features/cinema_path.h"

#include "test_framework.h"

using namespace sc;
using namespace sc::cinema;

namespace {

bool Near(float a, float b, float by = 0.02f) { return std::fabs(a - b) <= by; }

FlightPath Path(const std::string& text) {
    FlightPath p;
    std::string why;
    CHECK(p.Parse(text, &why));
    return p;
}

}  // namespace

TEST(CinemaPath_AnglesAreACompassAndComeBackTheSame) {
    const Vec3 east = Forward(ToQuat({90, 0, 0}));
    CHECK(Near(east.x, 1) && Near(east.z, 0));
    const Vec3 up = Forward(ToQuat({0, 30, 0}));
    CHECK(Near(up.y, 0.5f));
    for (const Angles a : {Angles{0, 0, 0}, Angles{170, 60, -20}, Angles{-95, -80, 45}, Angles{30, 5, 170}}) {
        const Angles b = ToAngles(ToQuat(a));
        CHECK(Near(a.yaw, b.yaw) && Near(a.pitch, b.pitch) && Near(a.roll, b.roll));
    }
    const Vec3 at = Forward(LookAt({1, 2, 3}, {1, 12, 13}));
    CHECK(Near(at.y, 0.707f) && Near(at.z, 0.707f));
}

TEST(CinemaPath_GoesThroughEveryPointAtAConstantSpeed) {
    // Uneven distances: 10 m, 80 m, 20 m, with corners.
    const FlightPath p = Path("speed 10\nease 1\n0 0 0 0 0\n10 0 0 40 0\n10 0 80 90 0\n30 0 80 120 -10 0 30\n");
    const float total = p.Seconds();
    CHECK(Near(total, p.Metres() / 10 + 1, 0.05f));
    CHECK(Near(p.At(0).position.x, 0) && Near(p.At(total).position.x, 30) && Near(p.At(total).fov, 30));
    std::vector<float> nearest(4, 1e9f);
    const Vec3 points[] = {{0, 0, 0}, {10, 0, 0}, {10, 0, 80}, {30, 0, 80}};
    Vec3 before = p.At(1).position;
    constexpr float kStep = 0.02f;
    float least = 1e9f, most = 0, sharpest = 0;
    Quat looked = p.At(1).rotation;
    for (float t = 0; t <= total; t += kStep) {
        const Pose at = p.At(t);
        for (size_t i = 0; i < 4; ++i) nearest[i] = std::min(nearest[i], Distance(at.position, points[i]));
        if (t < 1 + kStep || t > total - 1) {
            before = at.position;
            looked = at.rotation;
            continue;
        }
        const float speed = Distance(at.position, before) / kStep;
        least = std::min(least, speed);
        most = std::max(most, speed);
        sharpest = std::max(sharpest, AngleBetween(looked, at.rotation));
        before = at.position;
        looked = at.rotation;
    }
    for (const float d : nearest) CHECK(d < 0.15f);
    CHECK(least > 9.5f);
    CHECK(most < 10.5f);
    CHECK(sharpest < 2);  // degrees in one frame: no jerk
}

TEST(CinemaPath_StartsAndEndsSoftly) {
    const FlightPath p = Path("seconds 10\nease 2\n0 0 0 0 0\n0 0 80 0 0");
    CHECK_EQ(p.Seconds(), 10.0f);
    CHECK(Near(p.At(5).position.z, 40, 0.1f));
    CHECK(p.At(0.1f).position.z < 0.01f);
    CHECK(80 - p.At(9.9f).position.z < 0.01f);
    CHECK(Near(p.At(6).position.z - p.At(5).position.z, 10, 0.05f));  // 80 m in 10 - 2 s
    CHECK(Near(p.At(-3).position.z, 0) && Near(p.At(99).position.z, 80));
}

TEST(CinemaPath_TurnsTheShortWayAndOnTheSpot) {
    const FlightPath p = Path("seconds 4\nease 0\n0 5 0 170 0\n0 5 0 -170 0");
    CHECK(p.Metres() > 0);
    const float yaw = ToAngles(p.At(2).rotation).yaw;
    CHECK(Near(std::fabs(yaw), 180, 0.5f));
    CHECK(Near(p.At(2).position.y, 5));
}

TEST(CinemaPath_KeepsLookingAtOnePlace) {
    const FlightPath p = Path("look 0 0 0\nseconds 5\n10 0 0 0 0\n0 0 10 0 0 15\n-10 0 0 0 0");
    for (float t = 0; t <= 5; t += 0.5f) {
        const Pose at = p.At(t);
        CHECK(Dot(Forward(at.rotation), Normalized(at.position * -1.0f)) > 0.9999f);
    }
}

TEST(CinemaPath_SaysWhatIsWrongInTheFile) {
    const auto error = [](const char* text) {
        FlightPath p;
        std::string why;
        CHECK(!p.Parse(text, &why));
        CHECK(!p.Ready());
        return why;
    };
    CHECK_EQ(error("1 2 3 4 5"), std::string("a flight needs two points, this has 1"));
    CHECK_EQ(error("1 2 3 4 5\n1 2 x 4 5"), std::string("line 2: \"x\" is not a number"));
    CHECK(error("1 2 3").find("line 1: a point is") == 0);
    CHECK(error("seconds 0\n").find("line 1: expected") == 0);
    CHECK(error("nan 1 2 3 4").find("line 1") == 0);
    const FlightPath p = Path("\xEF\xBB\xBF# a comment\r\n\r\n0 0 0 0 0 # start\r\n1 0 0 0 0\r\n");
    CHECK_EQ(p.Points().size(), size_t{2});
    CHECK_EQ(p.Points()[0].fov, 60.0f);
}

TEST(CinemaPath_APointWrittenDownIsTheSamePoint) {
    const Pose a{{-120.25f, 14.5f, 300}, ToQuat({45, -5, 3}), 50};
    const FlightPath p = Path(PoseText(a) + "\n" + PoseText(a) + "\n");
    CHECK(Distance(p.Points()[1].position, a.position) < 0.01f);
    CHECK(AngleBetween(p.Points()[1].rotation, a.rotation) < 0.1f);
    CHECK_EQ(p.Points()[1].fov, 50.0f);
}
