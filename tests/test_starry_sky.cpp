#include "light_world.h"

#include <set>

using namespace sc_test;

namespace {

struct SkyWorld : LightWorld {
    std::set<int> faces;
    bool takes = true;
    Obj* picture = nullptr;
    explicit SkyWorld(std::vector<std::string> omit = {}) : LightWorld("starry_sky", std::move(omit)) {
        game.SetParent("UnityEngine.Texture", "UnityEngine.Object");
        game.SetParent("UnityEngine.Cubemap", "UnityEngine.Texture");
        game.On("UnityEngine.Cubemap::.ctor", [this](Call& c) {
            static char native;
            game.Field<void*>(c.self, "m_CachedPtr") = &native;
        });
        game.On("UnityEngine.Cubemap::SetPixelDataImpl", [this](Call& c) {
            const auto* pixels = c.Arg<const uint32_t*>(0);
            const int size = c.Arg<int32_t>(4);
            if (pixels && pixels[0] != pixels[size - 1]) faces.insert(c.Arg<int32_t>(2));
            picture = c.self;
            c.Return(takes);
        });
        game.frame.tier = sc::Tier::kLow;  // the small picture
        game.frame.hour = 23;
    }
    // The numbers come from a thread of their own.
    void UntilDrawn() {
        game.Ticks(1);  // switched on by the first
        for (int i = 0; i < 1000 && Runs() && Weight("sotf-complete stars") < 0; ++i) {
            game.Ticks(1);
            Sleep(10);
        }
        if (!Runs()) std::printf("  stopped: %s %s\n", sc::runner::StateText(State()), sc::runner::StatusOf(feature).reason.c_str());
    }
};

}  // namespace

TEST(StarrySky_ShowsAPictureOfSpaceAtNight) {
    SkyWorld w;
    w.UntilDrawn();
    CHECK_EQ(w.faces.size(), size_t{6});
    CHECK_EQ(w.Weight("sotf-complete stars"), 1.0f);
    CHECK(w.Value<Obj*>("PhysicallyBasedSky", "spaceEmissionTexture") != nullptr);
    CHECK(w.Overrides("PhysicallyBasedSky", "spaceEmissionTexture"));
    CHECK(w.Value("PhysicallyBasedSky", "spaceEmissionMultiplier") > 0);
    const float before = w.Value<sc::Vec3>("PhysicallyBasedSky", "spaceRotation").z;
    w.game.frame.hour = 0;
    w.game.Ticks(1);
    CHECK(About(before - w.Value<sc::Vec3>("PhysicallyBasedSky", "spaceRotation").z, 23 * 15.0f, 0.1f));
    w.game.frame.hour = 12;
    w.game.Ticks(1);
    CHECK_EQ(w.Weight("sotf-complete stars"), 0.0f);
}

// Switched off while the picture is being made: 25 MB each time.
TEST(StarrySky_AnUnfinishedPictureIsThrownAway) {
    SkyWorld w;
    w.game.Ticks(1);
    for (int i = 0; i < 1000 && w.faces.empty(); ++i) {
        w.game.Ticks(1);
        Sleep(10);
    }
    REQUIRE(!w.faces.empty() && w.faces.size() < 6);
    REQUIRE(w.game.Alive(w.picture));
    sc::settings::SetMode(w.feature, sc::Mode::kOff);
    sc::runner::SettingsChanged();
    w.game.Ticks(1);
    CHECK(!w.game.Alive(w.picture));
}

// Handing the picture over takes 9 ms: once, and not while the player looks.
TEST(StarrySky_IsDrawnWhileTheWorldLoadsAndKeptForTheNext) {
    SkyWorld w;
    w.game.LeaveWorld();
    w.game.frame.tier = sc::Tier::kLow;
    w.game.Ticks(5);
    Sleep(100);
    w.game.Ticks(5);
    CHECK(w.faces.empty());  // not in the menu, where nobody may want a world
    const auto loading = [&] {  // a tick on the loading screen, as the host has it
        w.game.frame.now += 0.016;
        ++w.game.frame.number;
        w.game.frame.unseen = true;
        sc::runner::Tick(w.game.frame);
    };
    const auto applied = [&] { return w.game.Calls("UnityEngine.Cubemap::ApplyImpl"); };
    for (int i = 0; i < 1000 && applied() == 0; ++i) {
        loading();
        Sleep(10);
    }
    CHECK_EQ(applied(), 1);
    for (int world = 0; world < 2; ++world) {
        w.game.EnterWorld();
        Obj* camera = w.game.Component(w.game.frame.camera, kHd + "HDAdditionalCameraData");
        w.game.Field<sc::LayerMask>(camera, "volumeLayerMask") = {1};
        w.game.frame.tier = sc::Tier::kLow;
        w.game.frame.hour = 23;
        w.game.Ticks(3);
        CHECK_EQ(w.Weight("sotf-complete stars"), 1.0f);
        w.game.LeaveWorld();
        w.game.Ticks(3);
        CHECK_EQ(w.Weight("sotf-complete stars"), -1.0f);
    }
    CHECK_EQ(applied(), 1);
}

TEST(StarrySky_StopsWhenTheGameRefusesThePicture) {
    SkyWorld w;
    w.takes = false;
    w.game.Ticks(1);
    REQUIRE(w.Runs());
    for (int i = 0; i < 1000 && w.Runs(); ++i) {
        w.game.Ticks(1);
        Sleep(10);
    }
    CHECK(!w.Runs());
    CHECK_EQ(w.Weight("sotf-complete stars"), -1.0f);
}
