// unity.h, hdrp.h and particles.h against the fake game.
#include <cstring>
#include <stdexcept>

#include "fake_game.h"
#include "hdrp.h"
#include "particles.h"
#include "test_framework.h"

using namespace sc;
using namespace sc_test;

namespace {

SC_BINDINGS("test: unity");
SC_CLASS(Light, "UnityEngine", "Light");
SC_CLASS(Fog, "UnityEngine.Rendering.HighDefinition", "Fog");
SC_FIELD(FogDistance, Fog, "UnityEngine.Rendering.MinFloatParameter meanFreePath", Obj*);
SC_FIELD(FogOn, Fog, "UnityEngine.Rendering.BoolParameter enabled", Obj*);
SC_FIELD(FogTint, Fog, "UnityEngine.Rendering.ColorParameter tint", Obj*);
SC_CLASS(Script, "Sons.Lighting", "LightFlicker");

}  // namespace

TEST(Unity_AliveNeedsTheNativePart) {
    FakeGame game;
    Obj* go = game.NewGameObject("a");
    CHECK(unity::Alive(go));
    CHECK(!unity::Alive(nullptr));
    game.Kill(go);
    CHECK(!unity::Alive(go));
    CHECK(unity::GetComponent(go, Light) == nullptr);  // a dead object does nothing
    CHECK_EQ(unity::Position(go).x, 0.0f);
}

TEST(Unity_ComponentsAreFoundFromTheObjectAndFromAnotherComponent) {
    FakeGame game;
    REQUIRE(sc_bindings.Resolve(nullptr));
    Obj* parent = game.NewGameObject("parent", {"UnityEngine.Light"});
    Obj* child = game.NewGameObject("child");
    unity::SetParent(unity::TransformOf(child), unity::TransformOf(parent));
    Obj* light = game.Component(parent, "UnityEngine.Light");
    CHECK(unity::GetComponent(parent, Light) == light);
    CHECK(unity::GetComponent(unity::TransformOf(parent), Light) == light);
    CHECK(unity::GetComponent(child, Light) == nullptr);
    CHECK(unity::GetComponentInParent(child, Light) == light);
    Obj* made = unity::AddComponent(child, Light);
    CHECK(unity::GetComponentsInChildren(parent, Light).size() == 2);
    CHECK(unity::GameObjectOf(made) == child);
    CHECK(unity::FindChild(unity::TransformOf(parent), "child") == unity::TransformOf(child));
}

TEST(Unity_ScanVisitsAFewPerTickAndWaitsForTheNextPass) {
    FakeGame game;
    REQUIRE(sc_bindings.Resolve(nullptr));
    for (int i = 0; i < 5; ++i) game.NewGameObject("lamp", {"UnityEngine.Light"});
    unity::Scan scan{Light, 10};
    int seen = 0;
    const auto visit = [&](Obj*) { ++seen; };
    CHECK(!scan.Step(0, 2, visit));
    CHECK_EQ(seen, 2);
    CHECK(!scan.Step(0.1, 2, visit));
    CHECK(scan.Step(0.2, 2, visit));
    CHECK_EQ(seen, 5);
    CHECK(!scan.Step(5, 2, visit));  // not yet time for the next
    CHECK_EQ(seen, 5);
    CHECK_EQ(game.Calls("UnityEngine.Object::FindObjectsByType"), 1);
    scan.Step(10.5, 2, visit);
    CHECK_EQ(seen, 7);
    scan.Restart();
}

TEST(Unity_OwnObjectsLeaveNothingBehind) {
    FakeGame game;
    const int objects = game.Living("UnityEngine.Object"), handles = Fake()->handles();
    unity::OwnObject own;
    Obj* go = own.Create("mine");
    CHECK(own && own.Get() == go);
    CHECK_EQ(game.Get<int32_t>(go, "hideFlags"), 61);
    CHECK_EQ(game.Calls("UnityEngine.Object::DontDestroyOnLoad"), 1);
    // One that holds an object of the game goes with the world of that object.
    unity::EndWithItsScene(go);
    CHECK_EQ(game.Get<int32_t>(go, "hideFlags"), 0);
    own.Destroy();
    CHECK(!own && own.Get() == nullptr);
    CHECK_EQ(game.Living("UnityEngine.Object"), objects);
    CHECK_EQ(Fake()->handles(), handles + 0);
    own.Destroy();  // twice is fine
}

TEST(Unity_ListsAndArraysAreReadInPlace) {
    FakeGame game;
    Obj *a = game.NewGameObject("a"), *b = game.NewGameObject("b");
    Obj* list = game.List({a, b});
    const auto items = unity::ListItems(list);
    REQUIRE(items.size() == 2);
    CHECK(items[0] == a && items[1] == b);
    CHECK(unity::ListItems(nullptr).empty());
    CHECK(unity::ListItems(game.List({})).empty());
}

TEST(Unity_RaycastPassesItsArgumentsAndTheHitBack) {
    FakeGame game;
    Obj* wall = game.NewGameObject("wall", {"UnityEngine.Collider"});
    Obj* collider = game.Component(wall, "UnityEngine.Collider");
    const int32_t id = unity::InstanceId(collider);
    game.ray = [&](Vec3 o, Vec3 d, float distance, RaycastHit* hit) {
        hit->point = o + d * 2;
        hit->distance = 2;
        hit->collider = id;
        return distance >= 2;
    };
    RaycastHit hit{};
    CHECK(unity::Raycast({0, 1, 0}, {1, 0, 0}, 5, 1, &hit));
    CHECK_EQ(hit.point.x, 2.0f);
    CHECK(unity::HitCollider(hit) == collider);
    CHECK(!unity::Raycast({0, 1, 0}, {1, 0, 0}, 1, 1));
    CHECK_EQ(unity::LayerMaskOf({"Terrain", "Default"}), (1 << 26) | 1);
    bool threw = false;
    try {
        unity::LayerMaskOf({"NoSuchLayer"});
    } catch (const std::exception&) {
        threw = true;
    }
    CHECK(threw);
}

TEST(Unity_MaterialsAreCopiedAndKept) {
    FakeGame game;
    Obj* shader = unity::FindShader("HDRP/Unlit");
    Obj* m = unity::NewMaterial(shader);
    REQUIRE(m != nullptr);
    CHECK_EQ(game.Get<int32_t>(m, "hideFlags"), 61);
    const int32_t id = unity::PropertyId("_Size");
    CHECK_EQ(unity::PropertyId("_Size"), id);
    unity::SetFloat(m, id, 3);
    CHECK_EQ(unity::GetFloat(m, id), 3.0f);
    unity::SetColor(m, unity::PropertyId("_Tint"), {1, 0, 0, 1});
    CHECK_EQ(unity::GetColor(m, unity::PropertyId("_Tint")).r, 1.0f);
}

TEST(Hdrp_AVolumeOverridesWhatIsAskedAndGoesAway) {
    FakeGame game;
    game.EnterWorld();
    std::string why;
    REQUIRE(hdrp::Ready(&why) && sc_bindings.Resolve(&why));
    Obj* data = game.Component(game.frame.camera, "UnityEngine.Rendering.HighDefinition.HDAdditionalCameraData");
    game.Field<int32_t>(data, "volumeLayerMask") = 1 << 9;
    const int before = game.Living("UnityEngine.Object");
    hdrp::OwnVolume volume;
    REQUIRE(volume.Create("fog", 50, game.frame.camera));
    Obj* fog = volume.Add(Fog);
    REQUIRE(fog != nullptr);
    CHECK(!hdrp::Overridden(FogDistance.Get(fog)));
    hdrp::Override(FogDistance.Get(fog), 120.0f);
    hdrp::Override(FogOn.Get(fog), true);
    hdrp::Override(FogTint.Get(fog), Color{1, 0.5f, 0, 1});
    CHECK(hdrp::Overridden(FogDistance.Get(fog)));
    CHECK_EQ(hdrp::Value<float>(FogDistance.Get(fog)), 120.0f);
    CHECK_EQ(hdrp::Value<Color>(FogTint.Get(fog)).g, 0.5f);
    volume.SetWeight(3);
    Obj* made = nullptr;
    for (Obj* v : unity::SlowFindAll(Fog)) made = v;
    CHECK(made == fog);
    CHECK_EQ(game.Calls("UnityEngine.GameObject::set_layer"), 1);
    volume.Destroy();
    CHECK(!volume);
    game.Kill(fog);  // the profile's component goes with the profile
    CHECK_EQ(game.Living("UnityEngine.Object"), before);
}

TEST(Hdrp_AnOverrideOfAnotherTypeIsRefused) {
    FakeGame game;
    game.EnterWorld();
    REQUIRE(hdrp::Ready(nullptr) && sc_bindings.Resolve(nullptr));
    Obj* data = game.Component(game.frame.camera, "UnityEngine.Rendering.HighDefinition.HDAdditionalCameraData");
    game.Field<int32_t>(data, "volumeLayerMask") = 1;
    hdrp::OwnVolume volume;
    REQUIRE(volume.Create("fog", 50, game.frame.camera));
    Obj* fog = volume.Add(Fog);
    int refused = 0;
    const auto attempt = [&](auto&& f) {
        try {
            f();
        } catch (const std::exception&) {
            ++refused;
        }
    };
    attempt([&] { hdrp::Override(FogDistance.Get(fog), true); });
    attempt([&] { hdrp::Override(FogDistance.Get(fog), 5); });  // an int into a float
    attempt([&] { hdrp::Override(FogOn.Get(fog), 1.0f); });
    CHECK_EQ(refused, 3);
    CHECK(!hdrp::Overridden(FogDistance.Get(fog)));
    hdrp::Override(static_cast<Obj*>(nullptr), 1.0f);  // ignored
    volume.Destroy();
}

TEST(Particles_ASystemIsMadeWithItsLookAndGoesAway) {
    FakeGame game;
    std::string why;
    if (!particles::Ready(&why)) std::printf("  %s\n", why.c_str());
    REQUIRE(particles::Ready(&why));
    const int before = game.Living("UnityEngine.Object");
    particles::OwnParticles dust;
    CHECK(!dust.Create({}));  // no material
    Obj* material = game.New("UnityEngine.Material");
    particles::Look look;
    look.material = material;
    look.maxParticles = 120;
    look.gravity = -0.1f;
    look.turbulence = 0.4f;
    look.stretch = 2;
    REQUIRE(dust.Create(look));
    Obj* ps = dust.System();
    CHECK_EQ(game.Get<int32_t>(ps, "maxParticles"), 120);
    CHECK_EQ(game.Get<float>(ps, "gravityModifier"), -0.1f);
    Obj* renderer = game.Component(ps, "UnityEngine.ParticleSystemRenderer");
    CHECK(game.Get<Obj*>(renderer, "sharedMaterial") == material);
    CHECK_EQ(game.Get<float>(renderer, "lengthScale"), 2.0f);
    CHECK_EQ(game.Calls("UnityEngine.ParticleSystem::Play"), 1);
    dust.SetRate(5);
    dust.Destroy();
    CHECK(!dust && dust.System() == nullptr);
    CHECK_EQ(game.Living("UnityEngine.Object"), before + 1);  // the material is the game's
}

TEST(Unity_ScansOfOneClassShareTheirLists) {
    FakeGame game;
    REQUIRE(sc_bindings.Resolve(nullptr));
    for (int i = 0; i < 3; ++i) game.NewGameObject("lamp", {"UnityEngine.Light"});
    unity::Scan often{Light, 3}, rarely{Light, 10};
    int seen = 0;
    const auto visit = [&](Obj*) { ++seen; };
    const auto searches = [&] { return game.Calls("UnityEngine.Object::FindObjectsByType"); };
    CHECK(often.Step(100, 9, visit));
    CHECK(rarely.Step(101, 9, visit));
    CHECK_EQ(seen, 6);
    CHECK_EQ(searches(), 1);
    game.NewGameObject("lamp", {"UnityEngine.Light"});
    CHECK(often.Step(103, 9, visit));  // too old for this one
    CHECK_EQ(seen, 10);
    CHECK_EQ(searches(), 2);
    often.Restart();
    CHECK(often.Step(103.1, 9, visit));  // wants to see what is there now
    CHECK_EQ(searches(), 3);
    often.Restart(), rarely.Restart();
}

TEST(Unity_ScriptsAreFoundOnlyWhileNobodyLooksAndOneSearchPerFrame) {
    FakeGame game;
    REQUIRE(sc_bindings.Resolve(nullptr));
    Obj* script = game.Component(game.NewGameObject("fire", {"Sons.Lighting.LightFlicker"}), "Sons.Lighting.LightFlicker");
    bool refused = false;
    try {
        unity::FindAll(Script);
    } catch (const std::logic_error&) {
        refused = true;
    }
    CHECK(refused);
    CHECK_EQ(unity::SlowFindAll(Script).size(), size_t{1});
    game.ForgetCalls();
    const auto searches = [&] { return game.Calls("UnityEngine.Object::FindObjectsByType"); };
    unity::ScriptSearch a{Script}, b{Script};
    unity::SearchMoment(7, false);
    CHECK(a.First() == nullptr);
    CHECK_EQ(searches(), 0);
    unity::SearchMoment(7, true);
    CHECK(a.First() == script);
    CHECK(b.First() == nullptr);  // its turn is in the next frame, whether it asks then or not
    unity::SearchMoment(7, true);
    CHECK_EQ(searches(), 2);
    unity::SearchMoment(7, false);
    CHECK(a.First() == script && b.First() == script);
    CHECK_EQ(searches(), 2);
    unity::SearchMoment(8, false);  // another world: the old objects are gone with theirs
    CHECK(a.First() == nullptr);
    unity::SearchMoment(8, true);
    CHECK(a.First() == script);
    CHECK_EQ(searches(), 3);
}

TEST(Unity_ASetIsReadInPlace) {
    FakeGame game;
    Obj *a = game.NewGameObject("a"), *b = game.NewGameObject("b");
    std::vector<Obj*> found;
    for (const unity::SetSlot& slot : unity::SetSlots(game.HashSet({a, nullptr, b})))
        if (slot.item) found.push_back(slot.item);
    CHECK((found == std::vector<Obj*>{a, b}));
    CHECK(unity::SetSlots(nullptr).empty());
}

// Every feature there is, in an empty world; each has its own test with the
// things it looks for.
TEST(Unity_NoFeatureSearchesForScriptsDuringPlay) {
    for (const Feature* f : Feature::All()) {
        if (!std::strcmp(f->Id(), "autopilot")) continue;  // a tool of developers
        FakeGame game;
        game.EnterWorld();
        game.Only(f->Id());
        game.Ticks(40, 0.1f);
        const int before = game.scriptSearches;
        game.Ticks(400, 0.2f);
        CHECK_EQ(game.scriptSearches, before);
    }
}
