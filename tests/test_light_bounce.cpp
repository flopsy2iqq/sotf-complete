#include "look_world.h"

using namespace sc_test;

namespace {

struct BounceWorld : LampWorld {
    explicit BounceWorld(float factor = 5, std::vector<std::string> omit = {})
        : LampWorld("light_bounce", std::move(omit)) {
        BounceFactor(factor);
        Ground();
        Night();
        game.frame.tier = sc::Tier::kHigh;
    }
    void Night() {
        game.frame.night = true;
        game.frame.hour = 1;
        Sun(-40);
    }
};

}  // namespace

// The one thing that must never happen: a night that gets brighter by itself.
TEST(LightBounce_ANightWithoutALampStaysAsItIs) {
    BounceWorld w;
    Obj* moon = w.NewLight("MoonLight", 2, 1000);
    w.game.Set(moon, "type", int32_t{1});
    w.game.Set(moon, "enabled", true);
    // Lights that are no lamps: one of a cave's designer, a spark, one out of power.
    w.Point("Light", 5000, 8, {2, 2, 0});
    Obj* spark = w.Campfire({3, 1, 0});
    w.game.Field<float>(w.game.Component(spark, LampWorld::kFlicker), "_flickerSpeed") = 20;
    Obj* off = w.Bulb({1, 2, 0});
    w.game.Set(off, "enabled", false);
    w.game.Ticks(100, 0.1f);
    CHECK(w.Runs());
    CHECK(w.Bounces().empty());
}

TEST(LightBounce_TheGroundUnderALampGivesItsLightBack) {
    BounceWorld w;
    w.Bulb({3, 2.4f, 0});
    w.game.Ticks(60, 0.1f);
    const auto bounces = w.Bounces();
    CHECK_EQ(bounces.size(), 1u);
    const sc::Vec3 at = w.Where(bounces[0]);
    CHECK(About(at.x, 3) && About(at.y, 0.3f) && About(at.z, 0));
    // Seen, but well below the light of the lamp itself.
    const float b = w.Brightness(bounces[0], 5);
    CHECK(b > 0.08f && b < 0.35f);
    CHECK(About(w.game.Field<float>(bounces[0], "colorTemperature"), 6570));
}

// The game multiplies with 1 by day and 5 at night; on the screen it is the same.
TEST(LightBounce_TheFactorOfTheGameIsDividedOut) {
    float seen[2];
    for (int i = 0; i < 2; ++i) {
        const float factor = i ? 5.0f : 1.0f;
        BounceWorld w(factor);
        w.Bulb({3, 2.4f, 0});
        w.game.Ticks(60, 0.1f);
        CHECK_EQ(w.Bounces().size(), 1u);
        seen[i] = w.Brightness(w.Bounces()[0], factor);
    }
    CHECK(About(seen[0], seen[1], 0.002f));
}

TEST(LightBounce_ByDayALampIsNothing) {
    BounceWorld w(1);
    w.Campfire({3, 0.3f, 0});
    w.game.Ticks(60, 0.1f);
    CHECK_EQ(w.Bounces().size(), 1u);
    const float night = w.Brightness(w.Bounces()[0], 1);
    w.game.frame.night = false;
    w.game.frame.hour = 12;
    w.Sun(50);
    w.game.Ticks(60, 0.1f);
    CHECK(w.Brightness(w.Bounces()[0], 1) < night * 0.05f);
}

TEST(LightBounce_FollowsTheBeamOfTheFlashlight) {
    BounceWorld w;
    // Down at 45 degrees from eye height: the beam ends 1.7 m ahead.
    const float half = 45 * 0.5f / 57.29578f;
    Obj* light = w.Flashlight({0, 1.7f, 0}, {std::sin(half), 0, 0, std::cos(half)});
    w.game.Ticks(20, 0.1f);
    CHECK_EQ(w.Bounces().size(), 1u);
    CHECK(w.Where(w.Bounces()[0]).z > 1.2f && w.Where(w.Bounces()[0]).z < 1.8f);
    // Up into the sky: nothing there gives light back.
    w.Turn(light, {-std::sin(half), 0, 0, std::cos(half)});
    w.game.Ticks(20, 0.1f);
    CHECK(w.Bounces().empty());
    w.Turn(light, {std::sin(half), 0, 0, std::cos(half)});
    w.game.Ticks(20, 0.1f);
    CHECK_EQ(w.Bounces().size(), 1u);
    w.Option("in_hand", "off");
    w.game.Ticks(20, 0.1f);
    CHECK(w.Bounces().empty());
}

// In the free camera the player stays behind: what they hold must not light up
// what the camera looks at.
TEST(LightBounce_TheFreeCameraHasNoLighterInFrontOfIt) {
    BounceWorld w;
    w.Lighter({0, 1.4f, 0.3f});
    w.game.Ticks(20, 0.1f);
    CHECK_EQ(w.Bounces().size(), 1u);
    const sc::Vec3 before = w.Where(w.Bounces()[0]);
    w.game.frame.cameraPos = {10, 6, 10};
    w.game.frame.cameraForward = {1, 0, 0};
    w.game.frame.cameraRot = {0, std::sin(0.785f), 0, std::cos(0.785f)};
    w.game.Ticks(20, 0.1f);
    CHECK_EQ(w.Bounces().size(), 1u);
    CHECK(sc::Distance(w.Where(w.Bounces()[0]), before) < 0.05f);
}

TEST(LightBounce_AChandelierIsOneLampAndTheNearestCount) {
    BounceWorld w;
    for (int i = 0; i < 9; ++i) w.Bulb({3 + 0.1f * static_cast<float>(i), 2, 0});
    w.game.Ticks(80, 0.1f);
    CHECK_EQ(w.Bounces().size(), 1u);
    for (int i = 0; i < 12; ++i) w.Bulb({-3 - 1.5f * static_cast<float>(i), 2, 0});
    w.game.Ticks(120, 0.1f);
    CHECK_EQ(w.Bounces().size(), 6u);
}

TEST(LightBounce_LampsThatVanish) {
    BounceWorld w;
    Obj* fire = w.Campfire({3, 0.3f, 0});
    Obj* bulb = w.Bulb({-3, 2, 0});
    w.game.Ticks(60, 0.1f);
    CHECK_EQ(w.Bounces().size(), 2u);
    w.game.Kill(sc::unity::GameObjectOf(fire));  // burnt out, or taken down
    w.game.Set(bulb, "enabled", false);          // no power
    w.game.Ticks(1, 0.1f);
    CHECK_EQ(w.Bounces().size(), 2u);  // not at once
    w.game.Ticks(30, 0.1f);
    CHECK(w.Bounces().empty());
    CHECK(w.Runs());
}

TEST(LightBounce_TheSunThroughADoorLightsTheRoom) {
    BounceWorld w(1);
    w.game.frame.night = false;
    w.game.frame.hour = 10;
    w.Sun(40);
    // A floor under a roof with an opening in the south: the sun reaches the floor
    // where z is above 2.
    w.game.ray = [](sc::Vec3 from, sc::Vec3 way, float distance, sc::RaycastHit* hit) {
        *hit = {};
        if (way.y > 0) return from.z < 2;  // towards the sun: the roof is in between
        if (way.y > -0.05f) return false;
        hit->distance = from.y / -way.y;
        hit->point = from + way * hit->distance;
        hit->normal = {0, 1, 0};
        return hit->distance < distance;
    };
    w.game.frame.openness = 1;
    w.game.Ticks(300);
    CHECK(w.Bounces().empty());  // in the open the game's own light will do
    w.game.frame.room = sc::Room::kWalls;
    w.game.frame.openness = 0.3f;
    w.game.Ticks(400);
    CHECK(!w.Bounces().empty());
    CHECK(w.Bounces().size() <= 8u);
    for (Obj* b : w.Bounces()) CHECK(w.Where(b).z > 1.9f && w.Brightness(b, 1) < 0.3f);
    // Dusk: the sun is gone, and so is its light in the room.
    w.Sun(-3);
    w.game.frame.night = true;
    w.game.Ticks(300);
    CHECK(w.Bounces().empty());
}

TEST(LightBounce_NothingWhereTheGameHasSwitchedItOff) {
    LampWorld w("light_bounce");
    w.Look({});
    w.Ground();
    w.game.frame.night = true;
    w.game.frame.tier = sc::Tier::kHigh;
    w.Bulb({3, 2, 0});
    w.game.Ticks(60, 0.1f);
    CHECK(w.Runs());
    CHECK(w.Bounces().empty());
}

TEST(LightBounce_WithoutTheGamesFastLight) {
    LampWorld w("light_bounce", {"UL_FastLight"});
    w.game.Ticks(5, 0.1f);
    CHECK(!w.Runs());
}

TEST(LightBounce_LeavesNothing) {
    BounceWorld w;
    w.Campfire({3, 0.3f, 0});
    w.Bulb({-3, 2, 0});
    w.LeavesNothing();
    CHECK(w.Bounces().empty());
}

TEST(LightBounce_PlaysWithoutSearching) {
    BounceWorld w;
    w.Campfire({3, 0.3f, 0});
    w.Lighter({0, 1.4f, 0.3f});
    w.game.CheckPlaysWithoutSearching();
}
