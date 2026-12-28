// The helpers the features of the sky share (src/features/sky_fx.h).
#include "../src/features/sky_fx.h"

#include "sky_world.h"

using namespace sc_test;
using namespace sc;

namespace {
float Angle(Vec3 a, Vec3 b) { return std::acos(std::clamp(Dot(Normalized(a), Normalized(b)), -1.0f, 1.0f)) * 57.29578f; }
Color Half(float u, float) { return {u, u, u, 1}; }
}  // namespace

TEST(SkyFx_ARotationFromTwoDirections) {
    for (const Vec3 forward : {Vec3{0, 0, 1}, Vec3{0, 0, -1}, Vec3{1, 0, 0}, Vec3{-0.3f, 0.8f, 0.2f}, Vec3{0, 1, 0},
                               Vec3{0.5f, -0.7f, -0.6f}})
        for (const Vec3 right : {Vec3{1, 0, 0}, Vec3{-1, 0, 0}, Vec3{0.2f, 1, -0.4f}, Vec3{0, 0, 1}, Vec3{0, -1, 0}}) {
            const Quat q = sky::Facing(forward, right);
            CHECK(std::fabs(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w - 1) < 1e-3f);
            CHECK(Angle(Forward(q), forward) < 0.2f);
            CHECK(std::fabs(Dot(Right(q), Forward(q))) < 1e-3f);
            if (Angle(forward, right) > 1 && Angle(forward, right) < 179) CHECK(Dot(Right(q), right) > 0);
        }
}

TEST(SkyFx_RingsLieAtTheirAngleAndDistance) {
    const sky::Shape s = sky::Rings({{36, 43}, {50, 54}}, {100, 700}, 48);
    CHECK_EQ(s.points.size(), size_t{2 * 2 * 49 * 2});
    CHECK_EQ(s.places.size(), s.points.size());
    CHECK_EQ(s.triangles.size(), size_t{2 * 2 * 48 * 6});
    for (size_t i = 0; i < s.points.size(); ++i) {
        const float distance = Length(s.points[i]);
        CHECK(std::fabs(distance - 100) < 0.1f || std::fabs(distance - 700) < 0.5f);
        CHECK(std::fabs(Angle(s.points[i], {0, 0, 1}) - (36 + 18 * s.places[i].x)) < 0.1f);
    }
    for (const int32_t corner : s.triangles) CHECK(corner >= 0 && corner < static_cast<int32_t>(s.points.size()));
}

TEST(SkyFx_ADirectionOfTheCompass) {
    CHECK(Angle(sky::Direction(0, 0), {0, 0, 1}) < 0.1f);
    CHECK(Angle(sky::Direction(90, 0), {1, 0, 0}) < 0.1f);
    CHECK(Angle(sky::Direction(17, 90), {0, 1, 0}) < 0.1f);
    CHECK(std::fabs(sky::Direction(200, 30).y - 0.5f) < 1e-3f);
}

TEST(SkyFx_APictureAddsItsLightAndGoesAwayWhole) {
    FakeGame game;
    game.EnterWorld();
    FakeSky fake(game);
    std::string why;
    REQUIRE(sky::Ready(&why));
    const int objects = game.Living("UnityEngine.Object"), handles = Fake()->handles();
    sky::Picture picture;
    CHECK(picture.Make("test picture", sky::Quad(), 8, 4, Half, 10));
    CHECK(!fake.Shown("test picture"));
    Obj* renderer = fake.Picture("test picture");
    REQUIRE(renderer);
    CHECK_EQ(unity::Layer(renderer), 13);  // or the camera leaves it out beyond a distance
    Obj* material = unity::SharedMaterial(renderer);
    for (const char* blend : {"_SrcBlend", "_DstBlend", "_SurfaceType", "_BlendMode"})
        CHECK_EQ(unity::GetFloat(material, unity::PropertyId(blend)), 1.0f);
    CHECK_EQ(unity::GetFloat(material, unity::PropertyId("_ZWrite")), 0.0f);
    CHECK(unity::RenderQueue(material) > 3000);  // after the sea, which writes its depth
    const auto& image = fake.Image("test picture");
    REQUIRE(image.size() == size_t{32});
    CHECK(image[0].r < image[7].r && image[8].r == image[0].r);

    picture.Show({1, 2, 3}, kIdentity, {4, 5, 6}, {0.5f, 0, 0, 1});
    CHECK(fake.Shown("test picture"));
    CHECK(std::fabs(fake.Light("test picture").r - 0.5f) < 1e-4f);
    // The engine takes the number for sRGB: 0.5 as it stands would be 0.21 of light.
    CHECK(unity::GetColor(material, unity::PropertyId("_UnlitColor")).r > 0.73f);
    picture.Show({1, 2, 3}, kIdentity, {4, 5, 6}, {7, 0.001f, 0, 1});  // above white too
    CHECK(std::fabs(fake.Light("test picture").r - 7) < 1e-3f && std::fabs(fake.Light("test picture").g - 0.001f) < 1e-5f);
    CHECK_EQ(unity::Position(unity::TransformOf(renderer)).z, 3.0f);
    picture.Hide();
    CHECK(!fake.Shown("test picture"));
    CHECK_EQ(fake.Made(), 2);
    picture.Destroy();
    picture.Destroy();
    CHECK_EQ(fake.Made(), 0);
    CHECK_EQ(game.Living("UnityEngine.Object"), objects + 1);  // the shader: the game's, and there already
    CHECK_EQ(Fake()->handles(), handles);
}

TEST(SkyFx_AsksAgainForAShaderThatIsNotThere) {
    FakeGame game;
    game.EnterWorld();
    FakeSky fake(game);
    std::string why;
    REQUIRE(sky::Ready(&why));
    bool there = false;
    game.On("UnityEngine.Shader::Find", [&](Call& c) { c.Return(there ? game.New("UnityEngine.Shader") : nullptr); });
    sky::Picture picture;
    CHECK(!picture.Make("test picture", sky::Quad(), 4, 4, Half, 10));
    there = true;
    CHECK(!picture.Make("test picture", sky::Quad(), 4, 4, Half, 11));
    CHECK(picture.Make("test picture", sky::Quad(), 4, 4, Half, 16));
    picture.Destroy();
}

TEST(SkyFx_NoSkyWhileAWorldIsStillBeingBuilt) {
    FakeGame game;
    game.EnterWorld();
    FakeSky fake(game);
    std::string why;
    REQUIRE(sky::Ready(&why));
    fake.Sun(30);
    fake.Storm(0.25f);
    const sky::State s = sky::Look();
    CHECK(s.known);
    CHECK(std::fabs(s.sunHeight - 30) < 0.1f);
    CHECK(std::fabs(s.toSun.y - 0.5f) < 1e-3f);
    CHECK_EQ(s.storm, 0.25f);
    game.Kill(unity::GameObjectOf(fake.moon));
    CHECK(!sky::Look().known);
    game.Kill(unity::GameObjectOf(fake.clouds));
    CHECK(!sky::Look().known);
}
