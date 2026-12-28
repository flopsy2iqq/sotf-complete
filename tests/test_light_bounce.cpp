#include "look_world.h"

using namespace sc_test;

namespace {

using sc::Vec3;

constexpr Vec3 kUp{0, 1, 0};
constexpr float kFlames = 1.2f;  // where the light of a campfire stands with living_fire
constexpr size_t kRing = 3;      // lights around a fire in the open

struct BounceWorld : LampWorld {
    explicit BounceWorld(std::vector<std::string> omit = {}) : LampWorld("light_bounce", std::move(omit)) {
        BounceFactor(5);
        Ground();
        Night();
        Preset(sc::Tier::kHigh);
        game.SetParent("Sons.TerrainDetail.TreeManager", "UnityEngine.MonoBehaviour");
    }
    void Stand(Vec3 feet, Vec3 ahead) {
        game.frame.playerPos = feet;
        game.frame.cameraPos = feet + Vec3{0, 1.7f, 0};
        game.frame.cameraForward = ahead;
    }
    void Night() {
        game.frame.night = true;
        game.frame.hour = 1;
        Sun(-40);
    }
    void Day(float height) {
        game.frame.night = false;
        game.frame.hour = 11;
        Sun(height);
    }
    // The player inside, with a door open.
    void Indoors(float openness = 0.2f) {
        game.frame.room = sc::Room::kWalls;
        game.frame.openness = openness;
    }
    // Under a long roof that is open in front: a sun at 40 degrees over -z reaches
    // the floor only from z = 3.8 on.
    void SunnyRoom() {
        Day(40);
        Indoors(0.3f);
        solid.push_back({{-20, 2.6f, -30}, {20, 2.8f, 0.5f}});
    }
    void Tree(Vec3 foot, float height) {
        Obj* tree = game.New("Sons.TerrainDetail.WorldObjectLocator");
        game.Field<Vec3>(tree, "_position") = foot;
        game.Field<Vec3>(tree, "_scale") = {1, height / 14, 1};
        trees.push_back(tree);
        const std::string cls = "Sons.TerrainDetail.TreeManager";
        Obj* manager = game.Component(game.NewGameObject("trees", {cls}), cls);
        game.StaticField<Obj*>(cls, "_instance") = manager;
        game.Field<Obj*>(manager, "_tempTreeList") = game.List(trees);
        game.On(cls + "::GetTreeCountInSphere", [this](Call& c) { c.Return(static_cast<int32_t>(trees.size())); });
    }
    // Steps by which the picture is made brighter.
    float Steps() { return Overrides("Exposure", "compensation") ? Value("Exposure", "compensation") : 0; }
    std::vector<Obj*> trees;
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

// What the player sees when a fire is lit: ground and trunks around it get two to
// three times the light, which is 1.5 to 2 times as bright on the screen; and
// beyond 12 m the night is the night.
TEST(LightBounce_TheLandAroundACampfire) {
    BounceWorld w;
    Obj* fire = w.Campfire({8, kFlames, 0});
    w.game.Set(fire, "intensity", 16500.0f);
    w.game.Ticks(60, 0.1f);
    CHECK_EQ(w.Bounces().size(), kRing);
    // Every way round, and not much brighter on one side than on the other.
    for (const float away : {3.0f, 4.0f, 5.0f, 6.0f}) {
        float least = 1e9f, most = 0;
        for (int i = 0; i < 12; ++i) {
            const Vec3 way{std::sin(static_cast<float>(i) * 0.5236f), 0, std::cos(static_cast<float>(i) * 0.5236f)};
            const Vec3 ground = Vec3{8, 0, 0} + way * away, trunk = ground + Vec3{0, 1.5f, 0}, back = way * -1.0f;
            const float onGround = 1 + w.Bounced(ground, kUp) / w.Lux(fire, ground, kUp);
            CHECK(onGround > 2 && onGround < 3.6f);
            least = std::min(least, onGround), most = std::max(most, onGround);
            const float onTrunk = 1 + w.Bounced(trunk, back) / w.Lux(fire, trunk, back);
            CHECK(onTrunk > 1.7f && onTrunk < 3.2f);
        }
        CHECK(most < least * 1.35f);
    }
    // At the fire itself, where it is bright anyway, clearly less is added.
    CHECK(w.Bounced({7, 0, 0}, kUp) < w.Lux(fire, {7, 0, 0}, kUp) * 0.8f);
    CHECK_EQ(w.Bounced({-4.6f, 0, 0}, kUp), 0.0f);
    CHECK_EQ(w.Bounced({-4.6f, 1.5f, 0}, {1, 0, 0}), 0.0f);
    CHECK(w.Bounced({-4, 0, 0}, kUp) < w.Lux(fire, {-4, 0, 0}, kUp) * 0.05f);
    // The smoke of the game takes light. In its way, over the flames, it must not
    // get more than the fire itself gives it a metre above them.
    for (float up = 1.5f; up < 4; up += 0.1f) {
        float lux = 0;
        for (Obj* l : w.Bounces()) lux += w.Lux(l, {8, up, 0}, sc::Normalized(w.Where(l) - Vec3{8, up, 0}));
        CHECK(lux < 16500 * 0.6f);
    }
    // It flickers with the fire.
    const float bright = w.Bounced({5, 0, 0}, kUp);
    w.game.Set(fire, "intensity", 8250.0f);
    w.game.Ticks(1, 0.1f);
    CHECK(About(w.Bounced({5, 0, 0}, kUp) / bright, 0.5f));
}

// The game's own bounce lighting is turned down in caves, cellars and bunkers. A
// fire there has to light as much as one outside.
TEST(LightBounce_InACaveItIsAsStrongAsOutside) {
    float seen[2];
    for (int i = 0; i < 2; ++i) {
        BounceWorld w;
        if (i) w.Cave(0.2f);
        w.Campfire({8, kFlames, 0});
        w.game.Ticks(60, 0.1f);
        CHECK_EQ(w.Bounces().size(), kRing);
        seen[i] = w.Bounced({4, 0, 0}, kUp);
    }
    CHECK(seen[0] > 0);
    CHECK(About(seen[1] / seen[0], 1));
}

// A lamp under the ceiling of a room: the ceiling is black in the game.
TEST(LightBounce_ARoomWithALampIsBrightUpToTheCeiling) {
    BounceWorld w;
    w.House({1, 0, -2}, {5, 2.6f, 2});
    Obj* lamp = w.Bulb({3, 2.3f, 0});
    w.game.Ticks(60, 0.1f);
    CHECK_EQ(w.Bounces().size(), 1u);
    CHECK(w.Side(w.Bounces()[0]) > 1.5f);
    CHECK(w.Faces(w.Bounces()[0]).y > 0.99f);
    const float floor = w.Lux(lamp, {3, 0, 0}, kUp);
    const float ceiling = w.Bounced({3, 2.6f, 0}, {0, -1, 0});
    CHECK(ceiling > floor * 0.25f && ceiling < floor * 0.9f);
    CHECK(w.Bounced({1, 1.8f, 0}, {1, 0, 0}) > floor * 0.08f);  // a wall
}

TEST(LightBounce_AFireInARoomGetsItsLightFromTheCeiling) {
    BounceWorld w;
    w.House({1, 0, -2}, {5, 2.6f, 2});
    Obj* fire = w.Campfire({3, 0.7f, 0});
    w.game.Ticks(60, 0.1f);
    CHECK_EQ(w.Bounces().size(), 1u);
    CHECK(w.Faces(w.Bounces()[0]).y < -0.99f);
    // Most of all in the corners, where the light of the fire only grazes the floor.
    const auto more = [&](Vec3 at) { return w.Bounced(at, kUp) / w.Lux(fire, at, kUp); };
    CHECK(more({4, 0, 1}) > 0.33f);
    CHECK(more({4.5f, 0, 0}) > 0.33f);
    CHECK(more({4.5f, 0, 1.5f}) > 0.45f);
}

// The stones of a fireplace stand close on three sides and above the flames.
TEST(LightBounce_AFireplaceLightsTheRoomAndNotItself) {
    BounceWorld w;
    w.House({1, 0, -2}, {6, 2.6f, 2});
    w.solid.push_back({{1, 0, -0.8f}, {1.3f, 2.6f, 0.8f}});
    w.solid.push_back({{1, 0, -0.8f}, {2, 2.6f, -0.5f}});
    w.solid.push_back({{1, 0, 0.5f}, {2, 2.6f, 0.8f}});
    w.solid.push_back({{1, 1.2f, -0.8f}, {2, 2.6f, 0.8f}});
    Obj* fire = w.Campfire({1.6f, 0.5f, 0});
    w.game.Ticks(60, 0.1f);
    CHECK_EQ(w.Bounces().size(), 1u);
    CHECK(w.Where(w.Bounces()[0]).x > 2.5f);
    CHECK(w.Bounced({4, 0, 0}, kUp) > w.Lux(fire, {4, 0, 0}, kUp) * 0.5f);
}

// None of these lights has a shadow, so where they may shine has to be right.
TEST(LightBounce_NothingShinesThroughWallsAndFloors) {
    for (const bool fire : {false, true}) {
        BounceWorld w;
        w.House({1, 0, -2}, {5, 2.6f, 2});
        if (fire) w.Campfire({3, 0.7f, 0});
        else w.Bulb({2, 2.3f, 1});
        w.game.Ticks(60, 0.1f);
        CHECK_EQ(w.Bounces().size(), 1u);
        const float inside = w.Bounced({3, fire ? 0 : 2.6f, 0}, {0, fire ? 1.0f : -1.0f, 0});
        CHECK(inside > 0);
        CHECK(w.Bounced({3, -1.5f, 0}, kUp) < inside * 0.02f);              // the cellar
        CHECK(w.Bounced({3, 4, 0}, {0, -1, 0}) < inside * 0.05f);           // the room above
        CHECK(w.Bounced({-1, 0, 0}, kUp) < inside * 0.02f);                 // the ground outside
        CHECK(w.Bounced({-1, 1.5f, 0}, {1, 0, 0}) < inside * 0.1f);         // a trunk outside
    }
}

// A high hall, a yard with a wall around it: the ball ends at the nearest wall.
TEST(LightBounce_ABallOfLightEndsBehindTheNearestWall) {
    BounceWorld w;
    w.House({1, 0, -3}, {8, 9, 3});
    w.Campfire({3, kFlames, -1});
    w.game.Ticks(60, 0.1f);
    CHECK(!w.Bounces().empty());
    for (Obj* ball : w.Bounces()) {
        CHECK_EQ(w.Side(ball), 0.0f);
        const Vec3 at = w.Where(ball);
        const float wall = std::min({at.x - 1, 8 - at.x, at.z + 3, 3 - at.z});
        CHECK(wall > 0.4f);
        CHECK(w.Range(ball) >= 2 && w.Range(ball) <= wall + 1.3f);
    }
    CHECK_EQ(w.Bounced({3, 0, -4.4f}, kUp), 0.0f);
}

TEST(LightBounce_AFireOutsideDoesNotShineIntoTheHouse) {
    BounceWorld w;
    w.House({-2, 0, -2}, {2, 2.6f, 2});
    w.Campfire({6, kFlames, 0});
    w.game.Ticks(60, 0.1f);
    CHECK(w.Bounced({3, 0, 0}, kUp) > 0);  // seen from the open
    w.Indoors();
    w.game.Ticks(60, 0.1f);
    CHECK_EQ(w.Bounced({1, 0, 0}, kUp), 0.0f);
    w.game.frame.room = sc::Room::kNone;
    w.game.frame.openness = 1;
    w.game.Ticks(60, 0.1f);
    CHECK(w.Bounced({3, 0, 0}, kUp) > 0);
}

TEST(LightBounce_ByDayALampInTheOpenIsNothing) {
    BounceWorld w;
    w.Option("sun_indoors", "off");
    w.Campfire({3, 0.3f, 0});
    w.game.Ticks(60, 0.1f);
    CHECK_EQ(w.Bounces().size(), kRing);
    w.Day(50);
    w.game.Ticks(60, 0.1f);
    CHECK(w.Bounces().empty());
    w.Indoors();  // but in a dark house it is
    w.game.Ticks(60, 0.1f);
    CHECK_EQ(w.Bounces().size(), kRing);
}

TEST(LightBounce_FollowsTheBeamOfTheFlashlight) {
    BounceWorld w;
    // Level, at a wall 5 m ahead.
    w.solid.push_back({{-4, 0, 5}, {4, 3, 5.2f}});
    Obj* light = w.Flashlight({0, 1.7f, 0});
    w.game.Ticks(20, 0.1f);
    CHECK_EQ(w.Bounces().size(), 1u);
    Obj* sheet = w.Bounces()[0];
    CHECK(About(w.Where(sheet).z, 5 - 0.06f, 0.05f));
    CHECK(w.Faces(sheet).z < -0.99f);  // back into the room
    CHECK(w.Bounced({0, 0, 2}, kUp) > w.Lux(light, {0, 1.7f, 5}, {0, 0, -1}) * 0.03f);
    // Up into the sky: nothing there gives light back.
    const float half = 45 * 0.5f / 57.29578f;
    w.Turn(light, {-std::sin(half), 0, 0, std::cos(half)});
    w.game.Ticks(20, 0.1f);
    CHECK(w.Bounces().empty());
    w.Turn(light, sc::kIdentity);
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
    REQUIRE(w.Bounces().size() == 1u);
    const Vec3 before = w.Where(w.Bounces()[0]);
    w.game.frame.cameraPos = {10, 6, 10};
    w.game.frame.cameraForward = {1, 0, 0};
    w.game.frame.cameraRot = {0, std::sin(0.785f), 0, std::cos(0.785f)};
    w.game.Ticks(20, 0.1f);
    REQUIRE(w.Bounces().size() == 1u);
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

// More lamps than places, and the player sways between the last two.
TEST(LightBounce_ALampKeepsItsPlaceUntilAnotherIsClearlyNearer) {
    BounceWorld w;
    for (int i = 0; i < 5; ++i) w.Bulb({0, 2, 2 + 1.5f * static_cast<float>(i)});
    Obj* left = w.Bulb({-9, 2, 0});
    w.Bulb({9.5f, 2, 0});
    w.game.Ticks(60, 0.1f);
    const auto lit = [&] { return w.Bounced(w.Where(left), {0, -1, 0}) > 0; };
    CHECK(lit());
    for (int i = 0; i < 40; ++i) {
        w.game.frame.cameraPos = {i % 2 ? 0.8f : -0.8f, 1.7f, 0};
        w.game.Ticks(8, 0.1f);
        CHECK(lit());
        CHECK_EQ(w.Bounces().size(), 6u);
    }
    w.game.frame.cameraPos = {6, 1.7f, 0};  // now it is
    w.game.Ticks(40, 0.1f);
    CHECK(!lit());
}

// The torch of a friend or of a cannibal: its place comes over the network in
// jumps, and it walks past walls and stones.
TEST(LightBounce_ATorchThatIsCarriedByOthersGlides) {
    BounceWorld w;
    Obj* torch = w.Campfire({6, 1.4f, 0});
    w.game.Ticks(40, 0.1f);
    CHECK_EQ(w.Bounces().size(), kRing);
    Vec3 at = w.Where(w.Bounces()[0]);
    float farthest = 0;
    for (int i = 1; i < 60; ++i) {
        if (i % 6 == 0) w.Place(torch, {6, 1.4f, 0.1f * static_cast<float>(i)});  // 0.6 m every tenth of a second
        w.game.Ticks(1);
        CHECK_EQ(w.Bounces().size(), kRing);
        const Vec3 now = w.Where(w.Bounces()[0]);
        farthest = std::max(farthest, sc::Distance(at, now));
        at = now;
    }
    CHECK(farthest > 0.02f && farthest < 0.2f);
    CHECK(at.z > 5.5f);  // and does not stay behind
}

TEST(LightBounce_LampsThatVanish) {
    BounceWorld w;
    Obj* fire = w.Campfire({3, 0.3f, 0});
    Obj* bulb = w.Bulb({-3, 2, 0});
    w.game.Ticks(60, 0.1f);
    CHECK_EQ(w.Bounces().size(), kRing + 1);
    w.game.Kill(sc::unity::GameObjectOf(fire));  // burnt out, or taken down
    w.game.Set(bulb, "enabled", false);          // no power
    w.game.Ticks(1, 0.1f);
    CHECK_EQ(w.Bounces().size(), kRing + 1);  // not at once
    w.game.Ticks(30, 0.1f);
    CHECK(w.Bounces().empty());
    CHECK(w.Runs());
}

// A house is built around a fire: the ball goes, and the ceiling takes over.
TEST(LightBounce_AHouseAroundAFire) {
    BounceWorld w;
    w.Campfire({3, 0.7f, 0});
    w.game.Ticks(60, 0.1f);
    CHECK_EQ(w.Side(w.Bounces()[0]), 0.0f);
    w.House({1, 0, -2}, {5, 2.6f, 2});
    w.game.Ticks(80, 0.1f);
    CHECK_EQ(w.Bounces().size(), 1u);
    CHECK(w.Side(w.Bounces()[0]) > 0);
}

TEST(LightBounce_TheSunThroughADoorLightsTheRoom) {
    BounceWorld w;
    w.SunnyRoom();
    w.game.frame.room = sc::Room::kNone;
    w.game.frame.openness = 1;
    w.game.Ticks(300);
    CHECK(w.Bounces().empty());  // in the open the game's own light will do
    w.Indoors(0.3f);
    w.game.Ticks(400);
    CHECK(!w.Bounces().empty());
    CHECK(w.Bounces().size() <= 8u);
    for (Obj* b : w.Bounces()) CHECK(w.Where(b).z > 3.5f);
    // As much as a bright window: some hundred lux where the sun does not come.
    const float shade = w.Bounced({0, 2, 1}, {0, 0, 1});
    CHECK(shade > 300 && shade < 20000);
    // Dusk: the sun is gone, and so is its light in the room.
    w.Sun(-3);
    w.game.frame.night = true;
    w.game.Ticks(300);
    CHECK(w.Bounces().empty());
}

// Clouds and leaves stop the sun, but no ray that the mod casts.
TEST(LightBounce_NoSunNoLightOfTheSun) {
    const auto shade = [](BounceWorld& w) {
        w.SunnyRoom();
        w.game.Ticks(500);
        return w.Bounced({0, 2, 1}, {0, 0, 1});
    };
    float clear = 0, storm = 0, behind = 0, beside = 0;
    {
        BounceWorld w;
        w.Sky(w.sun, w.NewLight("MoonLight", 1));
        clear = shade(w);
    }
    {
        BounceWorld w;
        w.game.Field<float>(w.Sky(w.sun, w.NewLight("MoonLight", 1)), "_currentCloudStormFactor") = 0.7f;
        storm = shade(w);
    }
    {   // The sun of this world shines along +z, so it stands over -z.
        BounceWorld w;
        w.Tree({0.5f, 0, -8}, 18);
        w.Tree({-0.5f, 0, -12}, 20);
        behind = shade(w);
    }
    {
        BounceWorld w;
        w.Tree({9, 0, 3}, 18);
        w.Tree({0, 0, -14}, 7);  // too low
        beside = shade(w);
    }
    CHECK(clear > 0);
    CHECK_EQ(storm, 0.0f);
    CHECK(behind < clear * 0.4f);
    CHECK(About(beside / clear, 1, 0.05f));
}

TEST(LightBounce_WithoutLightsThatHaveASize) {
    LampWorld w("light_bounce", {kHd + "HDAdditionalLightData::SetAreaLightSize"});
    w.game.Ticks(5, 0.1f);
    CHECK(!w.Runs());
}

// The eyes of the game follow the average of the picture: light in the dark corners
// of a room would make all the rest of it darker, and nothing would be gained.
TEST(LightBounce_ARoomDoesNotGetDarkerForIt) {
    BounceWorld w;
    w.House({1, 0, -2}, {5, 2.6f, 2});
    w.Campfire({3, 0.7f, 0});
    w.Stand({2, 0, 0}, {1, 0, 0});
    w.Indoors();
    w.game.Ticks(60, 0.1f);
    const float steps = w.Steps();
    CHECK(steps > 0.4f && steps < 1);
    w.Option("strength", "0.5");
    w.game.Ticks(60, 0.1f);
    CHECK(About(w.Steps(), steps / 2, 0.02f));
    w.Indoors(1);  // the player steps out of the door
    w.game.frame.room = sc::Room::kNone;
    w.game.Ticks(3, 0.1f);  // at once: the night there is as dark as it is
    CHECK_EQ(w.Steps(), 0.0f);
}

// Out of the door and through the window the night is the night, too.
TEST(LightBounce_LookingOutOfTheRoomTheNightIsDark) {
    BounceWorld w;
    w.House({1, 0, -2}, {5, 2.6f, 2});
    w.solid.pop_back();  // the wall towards +z
    w.Campfire({3, 0.7f, 0});
    w.Stand({2, 0, 0}, {0, 0, 1});
    w.Indoors();
    w.game.Ticks(60, 0.1f);
    CHECK_EQ(w.Steps(), 0.0f);
    w.Stand({2, 0, 0}, {1, 0, 0});  // back to the fire
    w.game.Ticks(60, 0.1f);
    CHECK(w.Steps() > 0.4f);
    w.solid.push_back({{-20, 0, 9}, {20, 8, 10}});  // a rock behind the door
    w.Stand({2, 0, 0}, {0, 0, 1});
    w.game.Ticks(20, 0.1f);
    CHECK_EQ(w.Steps(), 0.0f);
}

// By day the eyes have no need of it, and a storm has taken a step of its own.
TEST(LightBounce_ByDayAFireplaceChangesNothingForTheEyes) {
    BounceWorld w;
    w.Day(50);
    w.House({1, 0, -2}, {5, 2.6f, 2});
    w.Campfire({3, 0.7f, 0});
    w.Stand({2, 0, 0}, {1, 0, 0});
    w.Indoors();
    w.game.Ticks(60, 0.1f);
    CHECK_EQ(w.Steps(), 0.0f);
}

// Walking up to a camp at night: its light comes little by little.
TEST(LightBounce_AFarFireDoesNotJumpIntoView) {
    BounceWorld w;
    w.Campfire({40, kFlames, 0});
    float last = 0, most = 0, jump = 0;
    for (float x = 0; x < 34; x += 0.25f) {  // 2.5 metres a second
        w.game.frame.cameraPos = {x, 1.7f, 0};
        w.game.Ticks(1, 0.1f);
        const float now = w.Bounced({36, 0, 0}, kUp);
        jump = std::max(jump, now - last), most = std::max(most, now), last = now;
    }
    CHECK(most > 0);
    CHECK(jump < most * 0.08f);
}

TEST(LightBounce_TheNightStaysAsDarkBesideAFireInTheOpen) {
    BounceWorld w;
    w.Campfire({3, kFlames, 0});
    w.game.Ticks(60, 0.1f);
    CHECK(!w.Bounces().empty());
    CHECK_EQ(w.Steps(), 0.0f);
}

// A dark room with a fire in the house next door.
TEST(LightBounce_ADarkRoomStaysDark) {
    BounceWorld w;
    w.House({11, 0, -2}, {15, 2.6f, 2});
    w.Campfire({13, 0.7f, 0});
    w.Indoors();
    w.game.Ticks(60, 0.1f);
    CHECK_EQ(w.Steps(), 0.0f);
}

TEST(LightBounce_LeavesNothing) {
    BounceWorld w;
    w.Campfire({3, 0.3f, 0});
    w.Bulb({-3, 2, 0});
    w.game.Ticks(60, 0.1f);
    CHECK(!w.Bounces().empty());
    w.LeavesNothing();
    CHECK(w.Bounces().empty());
}

TEST(LightBounce_PlaysWithoutSearching) {
    BounceWorld w;
    w.Campfire({3, 0.3f, 0});
    w.Lighter({0, 1.4f, 0.3f});
    w.game.CheckPlaysWithoutSearching();
}
