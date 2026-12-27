#include "life_world.h"

using namespace sc_test;

namespace {

struct Building : LifeWorld {
    explicit Building(const std::vector<std::string>& omit = {}) : LifeWorld("hit_dust", omit) {}
    // A log of the given half sizes, already in its final place.
    Obj* Log(Vec3 at, Vec3 half = {0.2f, 0.2f, 2.2f}) {
        Obj* mesh = game.New("UnityEngine.Mesh");
        game.Set(mesh, "bounds", sc::Bounds{{0, 0, 0}, half});
        Obj* go = game.NewGameObject("log", {"UnityEngine.MeshFilter", "Construction.StructureElement"});
        game.Set(game.Component(go, "UnityEngine.MeshFilter"), "sharedMesh", mesh);
        profile = game.New("Construction.ElementProfile");
        game.Field<Obj*>(game.Component(go, "Construction.StructureElement"), "_profile") = profile;
        Obj* transform = game.Component(go, "UnityEngine.Transform");
        game.Set(transform, "position", at);
        return transform;
    }
    void Animating(const std::vector<Obj*>& transforms) {
        game.StaticField<Obj*>("Construction.ElementPlaceAnimationClip", "AnimatingRenderersTr") = game.List(transforms);
    }
    void Place(Obj* transform) {
        Animating({transform});
        game.Ticks(20, 0.02f);
        Animating({});
        game.Ticks(1, 0.02f);
    }
    Obj* profile = nullptr;
};

}  // namespace

TEST(HitDust_WhenThePieceLandsAndNotBefore) {
    Building w;
    Obj* log = w.Log({0, 1, 3});
    w.Animating({log});
    w.game.Ticks(3, 0.016f);
    CHECK(w.emitted.empty());  // still in the air
    w.game.Ticks(2, 0.016f);
    CHECK(w.emitted.size() > 5 && w.emitted.size() < 60);
    for (const Emitted& e : w.emitted) {
        CHECK(e.position.y > 0.7f && e.position.y < 0.95f);  // its underside is at 0.8
        CHECK(std::fabs(e.position.z - 3) < 2.3f);
        CHECK(std::fabs(e.position.x) < 0.3f);
    }
    const size_t once = w.emitted.size();
    w.game.Ticks(20, 0.02f);  // the bounce
    w.Animating({});
    w.game.Ticks(20, 0.02f);
    CHECK_EQ(w.emitted.size(), once);
}

TEST(HitDust_LessForSmallThingsAndNoneFarAway) {
    Building w;
    w.Place(w.Log({0, 1, 3}));
    const size_t log = w.emitted.size();
    w.emitted.clear();
    w.Place(w.Log({0, 1, 3}, {0.1f, 0.1f, 0.5f}));
    CHECK(w.emitted.size() < log / 2);
    w.emitted.clear();
    w.Place(w.Log({0, 1, 3}, {0.01f, 0.01f, 0.3f}));
    CHECK(w.emitted.empty());
    w.Place(w.Log({0, 1, 40}));
    CHECK(w.emitted.empty());
}

TEST(HitDust_StoneHasNoSplinters) {
    Building w;
    Obj* stone = w.Log({0, 1, 3}, {0.4f, 0.4f, 0.4f});
    w.game.Field<bool>(w.profile, "_isRockStructure") = true;
    w.Place(stone);
    REQUIRE(!w.emitted.empty());
    for (const Emitted& e : w.emitted) CHECK_EQ(e.system, w.emitted[0].system);
}

TEST(HitDust_APieceTakenAwayOnItsWayRaisesNothing) {
    Building w;
    Obj* log = w.Log({0, 1, 3});
    w.Animating({log});
    w.game.Ticks(1, 0.02f);
    w.game.Kill(sc::unity::GameObjectOf(log));
    w.game.Ticks(5, 0.02f);  // still in the list, but dead
    w.Animating({});
    w.game.Ticks(5, 0.02f);
    CHECK(w.emitted.empty());
    CHECK(w.Status().state == sc::runner::State::kRunning);
}

TEST(HitDust_AWholeBuildingAtOnceIsNoLanding) {
    Building w;
    std::vector<Obj*> all;
    for (int i = 0; i < 40; ++i) all.push_back(w.Log({0, 1, 3}));
    w.Animating(all);
    w.game.Ticks(10, 0.02f);
    w.Animating({all[0], all[1]});  // the last of them
    w.game.Ticks(10, 0.02f);
    CHECK(w.emitted.empty());
}

TEST(HitDust_WorksForAGuest) {
    Building w;
    w.game.frame.role = sc::Role::kClient;
    w.Place(w.Log({0, 1, 3}));
    CHECK(!w.emitted.empty());
}

TEST(HitDust_LeavesNothingBehind) {
    Building w;
    Obj* log = w.Log({0, 1, 3});
    w.CheckLeavesNothing([&] { w.Place(log); });
}

TEST(HitDust_StaysOffWithoutTheList) {
    Building w({"Construction.ElementPlaceAnimationClip::AnimatingRenderersTr"});
    w.game.Ticks(3);
    CHECK(w.Status().state == sc::runner::State::kUnavailable);
}
