// The bodies of the animals and what draws them (life_creatures.h, life_wings.h,
// life_flight.h, life_places.h).
#include "../src/features/life_wings.h"

#include "../src/features/life_flight.h"
#include "../src/features/life_places.h"
#include "wings_world.h"

using namespace sc;
using namespace sc_test;

namespace {

constexpr life::Paint kPaint{.name = "test animals", .most = 40};
const std::pair<const char*, const life::BirdLook*> kBirds[] = {
    {"crow", &life::kCrow}, {"goose", &life::kGoose}, {"small bird", &life::kSmallBird}, {"hawk", &life::kHawk}};

// How far an animal reaches from its place, and that every triangle faces the eye.
float Reach(const life::Canvas& canvas, Vec3 at) {
    float most = 0;
    for (const life::Canvas::Face& f : canvas.Faces()) {
        const Vec3 normal = Cross(f.at[1] - f.at[0], f.at[2] - f.at[0]);
        CHECK(Dot(normal, canvas.Eye() - f.at[0]) >= -1e-5f);
        for (int i = 0; i < 3; ++i) {
            most = std::max(most, Distance(f.at[i], at));
            CHECK(f.color[i].r >= 0 && f.color[i].r < 1 && f.color[i].a <= 1);
        }
    }
    return most;
}

}  // namespace

TEST(LifeWings_AnimalsAreAsLargeAsTheySayAndFaceTheEye) {
    const Vec3 at{3, 8, -2};
    life::Canvas canvas;
    for (int step = 0; step < 24; ++step) {
        const float beat = static_cast<float>(step) * 0.2618f;
        const Vec3 way = Normalized(Vec3{std::sin(beat), 0.3f, std::cos(beat)});
        for (const auto& [name, look] : kBirds)
            for (const bool simple : {false, true}) {
                canvas.Begin({0, 1, 0});
                life::DrawBird(canvas, life::Facing(at, way, 0.4f, look->half), *look, beat, 1, 0.7f, simple);
                CHECK_EQ(canvas.Faces().size(), size_t{simple ? 8u : 29u});
                const float reach = Reach(canvas, at);
                CHECK(reach < look->half * 1.1f && reach > look->half * 0.55f);
            }
        canvas.Begin({0, 1, 0});
        life::DrawBat(canvas, life::Facing(at, way, 0, 0.17f), beat, 1);
        CHECK(Reach(canvas, at) < 0.19f);
        CHECK(canvas.Faces().size() <= 20);
        canvas.Begin({0, 1, 0});
        life::DrawButterfly(canvas, life::Facing(at, way, 0, 0.03f), life::kButterflies[static_cast<size_t>(step) % 5], beat, 1);
        CHECK(Reach(canvas, at) < 0.036f);
        CHECK(canvas.Faces().size() <= 14);
        canvas.Begin({0, 1, 0});
        life::DrawDragonfly(canvas, life::Facing(at, way, 0, 0.07f), life::kDragonflies[static_cast<size_t>(step) % 4], beat, 1);
        CHECK(Reach(canvas, at) < 0.06f);
        CHECK(canvas.Faces().size() <= 20);
        canvas.Begin({0, 1, 0});
        life::DrawFish(canvas, life::Facing(at, way, beat, 0.2f), std::sin(beat), 1);
        CHECK(Reach(canvas, at) < 0.29f);
        CHECK(canvas.Faces().size() <= 60);
    }
}

TEST(LifeWings_TheWingsBeatAndStandStillInAGlide) {
    const auto tips = [](float beat, float power) {
        life::Canvas canvas;
        canvas.Begin({0, -50, 0});
        life::DrawBird(canvas, life::Facing({0, 0, 0}, {0, 0, 1}, 0, 1), life::kCrow, beat, power, 1, false);
        float high = -9, low = 9;
        for (const auto& f : canvas.Faces())
            for (const Vec3& p : f.at)
                if (std::fabs(p.x) > 0.6f) {
                    high = std::max(high, p.y);
                    low = std::min(low, p.y);
                }
        return (high + low) / 2;
    };
    float most = -9, least = 9;
    for (float beat = 0; beat < 6.28f; beat += 0.1f) {
        most = std::max(most, tips(beat, 1));
        least = std::min(least, tips(beat, 1));
        CHECK(std::fabs(tips(beat, 0) - tips(0, 0)) < 1e-4f);
    }
    CHECK(most - least > 0.8f);
}

TEST(LifeWings_FarthestFirst) {
    life::Canvas canvas;
    canvas.Begin({0, 0, 0});
    for (const float z : {5.0f, 9.0f, 1.0f, 7.0f}) canvas.Triangle({0, 0, z}, {0, 1, z}, {1, 0, z}, {1, 1, 1, 1});
    canvas.Sort();
    float last = 100;
    for (const auto& f : canvas.Faces()) {
        CHECK(f.at[0].z < last);
        last = f.at[0].z;
    }
}

TEST(LifeWings_AMeshIsMadeOnceShownAndGoesAwayWhole) {
    WingsWorld w("sky_birds");
    w.Switch(false);
    std::string why;
    REQUIRE(life::WingsReady(&why));
    const int handles = Fake()->handles(), materials = w.game.Living("UnityEngine.Material");
    life::Painter painter;
    CHECK(painter.Make(kPaint, 10) && painter.Make(kPaint, 10));
    CHECK_EQ(w.sky.Made(), 2);  // a mesh and a texture
    CHECK(w.Show("test animals").empty());
    life::Canvas canvas;
    canvas.Begin({100, 20, -300});
    for (int i = 0; i < 60; ++i) canvas.Triangle({100, 21, -290}, {101, 21, -290}, {100, 22, -290}, {0.1f, 0.2f, 0.3f, 1});
    painter.Show(canvas);
    auto shown = w.Show("test animals");
    CHECK_EQ(shown.size(), size_t{40});  // no more than there is room for
    CHECK(Distance(shown[0].at[0], {100, 21, -290}) < 1e-3f);
    Obj* renderer = w.sky.Picture("test animals");
    CHECK_EQ(unity::Layer(renderer), 13);
    Obj* material = unity::SharedMaterial(renderer);
    CHECK(unity::RenderQueue(material) > 3000);
    CHECK_EQ(unity::GetFloat(material, unity::PropertyId("_CullModeForward")), 0.0f);
    // Fewer the next time: nothing of the old ones stays.
    canvas.Begin({100, 20, -300});
    canvas.Triangle({100, 21, -290}, {101, 21, -290}, {100, 22, -290}, {0.1f, 0.2f, 0.3f, 1});
    painter.Show(canvas);
    CHECK_EQ(w.Show("test animals").size(), size_t{1});
    canvas.Begin({0, 0, 0});
    painter.Show(canvas);
    CHECK(!painter.Shown());
    painter.Destroy();
    painter.Destroy();
    CHECK_EQ(w.sky.Made(), 0);
    CHECK_EQ(w.game.Living("UnityEngine.Material"), materials);
    CHECK_EQ(Fake()->handles(), handles);
}

// What the upscalers and the haze would leave of a dark bird against the sky.
TEST(LifeWings_KeepsOutOfTheHistoryAndOutOfTheFog) {
    WingsWorld w("sky_birds");
    w.Switch(false);
    std::string why;
    REQUIRE(life::WingsReady(&why));
    for (const bool dark : {true, false}) {
        life::Paint paint = kPaint;
        paint.fog = !dark;
        paint.shine = dark ? 0.0f : 0.2f;
        paint.lean = dark ? 0.0f : 1.0f;
        life::Painter painter;
        REQUIRE(painter.Make(paint, 10));
        Obj* renderer = w.sky.Picture("test animals");
        Obj* material = unity::SharedMaterial(renderer);
        CHECK_EQ(unity::GetFloat(material, unity::PropertyId("_StencilRef")), 2.0f);
        CHECK_EQ(unity::GetFloat(material, unity::PropertyId("_EnableFogOnTransparent")), dark ? 0.0f : 1.0f);
        CHECK_EQ(unity::GetColor(material, unity::PropertyId("_Specular")).r, paint.shine);
        life::Canvas canvas;
        canvas.Begin({0, 20, 0});
        canvas.Triangle({0, 20, 5}, {0, 21, 5}, {1, 20, 5}, {1, 1, 1, 1});
        painter.Show(canvas);
        Obj* mesh = w.game.Get<Obj*>(w.game.Component(unity::GameObjectOf(renderer), "UnityEngine.MeshFilter"), "sharedMesh");
        const Vec3 normal = unity::ArrayItems<Vec3>(w.game.Get<Obj*>(mesh, "normals"))[3];
        if (dark) CHECK(normal.z < -0.99f);
        else CHECK(normal.y > 0.85f);  // lit as the meadow is
        painter.Destroy();
    }
}

TEST(LifeWings_MoreRoomWhenItIsNeeded) {
    WingsWorld w("sky_birds");
    w.Switch(false);
    std::string why;
    REQUIRE(life::WingsReady(&why));
    const int handles = Fake()->handles();
    life::Paint paint = kPaint;
    paint.usual = 5;
    life::Painter painter;
    REQUIRE(painter.Make(paint, 10));
    CHECK_EQ(painter.Room(), size_t{5});
    life::Canvas canvas;
    canvas.Begin({0, 20, 0});
    for (int i = 0; i < 4; ++i) canvas.Triangle({0, 20, 5}, {0, 21, 5}, {1, 20, 5}, {1, 1, 1, 1});
    painter.Show(canvas);
    CHECK_EQ(painter.Room(), size_t{5});
    for (int i = 0; i < 8; ++i) canvas.Triangle({0, 20, 5}, {0, 21, 5}, {1, 20, 5}, {1, 1, 1, 1});
    painter.Show(canvas);
    CHECK_EQ(painter.Room(), size_t{40});
    CHECK_EQ(w.Show("test animals").size(), size_t{12});
    CHECK_EQ(w.sky.Made(), 2);
    painter.Destroy();
    CHECK_EQ(w.sky.Made(), 0);
    CHECK_EQ(Fake()->handles(), handles);
}

TEST(LifeWings_WaitsForTheMaterialAndForAnObjectThatWentAway) {
    WingsWorld w("sky_birds");
    w.Switch(false);
    std::string why;
    REQUIRE(life::WingsReady(&why));
    life::Painter painter;
    w.game.StaticField<Obj*>("Sons.Weapon.ImpactEffectManager", "_instance") = nullptr;
    CHECK(!painter.Make(kPaint, 1));
    w.game.StaticField<Obj*>("Sons.Weapon.ImpactEffectManager", "_instance") = w.manager;
    CHECK(!painter.Make(kPaint, 2));  // not on every tick
    CHECK(painter.Make(kPaint, 7));
    w.game.Kill(unity::GameObjectOf(w.sky.Picture("test animals")));
    life::Canvas canvas;
    canvas.Begin({0, 0, 0});
    canvas.Triangle({0, 0, 5}, {0, 1, 5}, {1, 0, 5}, {1, 1, 1, 1});
    painter.Show(canvas);  // nothing happens
    CHECK(painter.Make(kPaint, 8));
    CHECK_EQ(w.sky.Made(), 2);
    painter.Show(canvas);
    CHECK_EQ(w.Show("test animals").size(), size_t{1});
    painter.Destroy();
}

TEST(LifeWings_EveryAnimalIsMadeBehindTheBlackScreen) {
    for (const auto& [id, name] : {std::pair{"sky_birds", "sotf-complete birds"}, std::pair{"fish_jump", "sotf-complete fish"},
                                   std::pair{"dusk_bats", "sotf-complete bats"},
                                   std::pair{"butterflies", "sotf-complete butterflies"},
                                   std::pair{"dragonflies", "sotf-complete dragonflies"}}) {
        WingsWorld w(id);
        w.game.Ticks(2, 0.1f);
        REQUIRE(w.game.frame.unseen);
        REQUIRE(w.sky.Picture(name));
        CHECK(w.sky.Shown(name));       // the graphics card has to see it once
        CHECK(w.Show(name).empty());  // nobody else does
        const int made = w.game.Living("UnityEngine.Material");
        w.game.Ticks(25, 0.1f);
        CHECK(!w.game.frame.unseen);
        CHECK(!w.sky.Shown(name));
        CHECK_EQ(w.game.Living("UnityEngine.Material"), made);
        w.Switch(false);
        CHECK(!w.sky.Picture(name));
    }
}

TEST(LifeWings_AFlyerLeansIntoItsTurnAndFindsItsCircle) {
    life::Flyer f;
    f.at = {150, 0, 20};
    f.velocity = {-9, 0, 0};
    const float dt = 1.0f / 60;
    for (int i = 0; i < 60 * 40; ++i) f.Steer(life::Orbit(f.at, {0, 0, 0}, 20, 1, 9), 1.6f, dt);
    for (int i = 0; i < 600; ++i) {
        const Vec3 before = f.velocity;
        f.Steer(life::Orbit(f.at, {0, 0, 0}, 20, 1, 9), 1.6f, dt);
        CHECK(Length(f.at) > 15 && Length(f.at) < 27);
        // Clockwise from above is to the right, and so is the bank.
        CHECK(Cross(before, f.velocity).y > 0);
        CHECK(f.bank > 0.15f && f.bank < 0.7f);
    }
    const life::Body body = f.Pose(1);
    CHECK(body.Place(1, 0, 0).y < body.at.y);  // the right wing is the lower one
}

TEST(LifeWings_ABirdStopsBeatingAndGoesOn) {
    life::Flyer f;
    life::Dice dice;
    f.velocity = {5, 0, 0};
    int still = 0, beating = 0;
    for (int i = 0; i < 60 * 60; ++i) {
        f.Beat({1, 2, 1, 2}, 4, dice, 1.0f / 60);
        still += f.power <= 0;
        beating += f.power >= 1;
    }
    CHECK(still > 900 && beating > 900);
    f.velocity = {0, 4, 0};  // nobody climbs without
    for (int i = 0; i < 300; ++i) f.Beat({1, 2, 1, 2}, 4, dice, 1.0f / 60);
    CHECK_EQ(f.power, 1.0f);
}

TEST(LifePlaces_WaterLandTreesAndCaves) {
    WingsWorld w("sky_birds");
    std::string why;
    REQUIRE(life::PlacesReady(&why));
    w.lakes.push_back({10, 30, -10, 10, 19.5f});
    life::Water water;
    CHECK(life::LakeAt({20, 21, 0}, &water));
    CHECK(std::fabs(water.height - 19.5f) < 1e-3f && std::fabs(water.depth - 2.5f) < 1e-3f);
    CHECK(!life::LakeAt({0, 21, 0}, &water));
    w.lakes[0].height = 14;  // the sea
    CHECK(!life::WaterAt({20, 21, 0}, &water));
    CHECK(life::LandNear({0, 20, 0}));
    w.land = false;
    CHECK(!life::LandNear({0, 20, 0}));

    std::vector<life::Treetop> tops;
    life::Treetops({0, 20, 0}, 30, 50, &tops);
    CHECK(tops.empty());
    w.Tree(5, 5);
    w.Tree(6, 5, 1);  // cleared
    w.Tree(7, 5, 3);  // gone
    w.Tree(8, 5, 2);  // damaged, but it stands
    w.Tree(60, 5);
    life::Treetops({0, 20, 0}, 30, 50, &tops);
    REQUIRE(tops.size() == 2);
    CHECK(tops[0].at.y > 30);
    life::Treetops({0, 20, 0}, 30, 1, &tops);
    CHECK_EQ(tops.size(), size_t{1});
    w.game.Kill(unity::GameObjectOf(w.trees));
    life::Treetops({0, 20, 0}, 30, 50, &tops);
    CHECK(tops.empty());

    w.land = true;
    Vec3 mouth, out;
    CHECK(!life::CaveMouth({0, 20, 0}, 50, &mouth, &out));
    w.Cave({20, 21, 5});
    CHECK(!life::CaveMouth({0, 20, 0}, 10, &mouth, &out));
    CHECK(life::CaveMouth({0, 20, 0}, 50, &mouth, &out));
    CHECK_EQ(mouth.x, 20.0f);
    CHECK(std::fabs(Length(out) - 1) < 1e-3f);
}
