// events.h: the rare extra hook.
#include "events.h"

#include "fake_game.h"
#include "test_framework.h"

using namespace sc;
using namespace sc_test;

namespace {

SC_BINDINGS("test: events");
SC_CLASS(Impact, "Test.Things", "Impact");
SC_METHOD(PlayHit, Impact, "System.Int64 PlayHit(System.Int64, System.Single, System.Int64)",
          int64_t(Obj*, int64_t, float, int64_t));
SC_METHOD(Empty, Impact, "System.Void Empty()", void(Obj*));
SC_CLASS(Dlss, "UnityEngine.Rendering.HighDefinition", "DLSSPass");
SC_METHOD(DlssRender, Dlss, "System.Void Render()", void(Obj*));

events::Hook<int64_t(Obj*, int64_t, float, int64_t)> g_hit;
int g_seen = 0;
int64_t OnHit(Obj* self, int64_t a, float b, int64_t c, const void* method) {
    ++g_seen;
    return g_hit.Original()(self, a + 1, b, c, method);
}

}  // namespace

TEST(Events_AHookSeesTheCallAndPassesItOn) {
    FakeGame game;
    REQUIRE(sc_bindings.Resolve(nullptr));
    game.On("Test.Things.Impact::PlayHit", [](Call& c) { c.Return(c.Arg<int64_t>(0) * 10 + c.Arg<int64_t>(2)); });
    Obj* impact = game.New("Test.Things.Impact");
    std::string why;
    REQUIRE(g_hit.Place(PlayHit, &OnHit, "a test", &why));
    CHECK(g_hit.Placed());
    CHECK_EQ(PlayHit(impact, 4, 0.5f, 3), 53);
    CHECK_EQ(g_seen, 1);
    g_hit.Remove();
    CHECK_EQ(PlayHit(impact, 4, 0.5f, 3), 43);
    CHECK_EQ(g_seen, 1);
}

TEST(Events_WhatBelongsToOthersIsRefused) {
    FakeGame game;
    REQUIRE(sc_bindings.Resolve(nullptr));
    events::Hook<void(Obj*)> hook;
    std::string why;
    CHECK(!hook.Place(DlssRender, [](Obj*, const void*) {}, "a test", &why));
    CHECK(why.find("not allowed") != why.npos);
    CHECK(!hook.Placed());
    CHECK(events::Forbidden("GraphicsOptionsGui", "OnPostUpdate") != nullptr);
    CHECK(events::Forbidden("HDRenderPipeline.<>c", "<RenderScreenSpaceOverlayUI>b__1_0") != nullptr);
    CHECK(events::Forbidden("FMOD_StudioSystem", "Update") != nullptr);
    CHECK(events::Forbidden("GraphicsOptionsGui", "Awake") == nullptr);
}

TEST(Events_ASharedEmptyFunctionIsRefused) {
    FakeGame game({"Test.Things.Impact::Empty"});
    static uint8_t* page = static_cast<uint8_t*>(VirtualAlloc(nullptr, 4096, MEM_COMMIT, PAGE_EXECUTE_READWRITE));
    REQUIRE(page != nullptr);
    page[0] = 0xC3;
    Fake()->defineMethod(Fake()->findClass("Test.Things.Impact"), "Empty", "System.Void", "", false, page);
    REQUIRE(sc_bindings.Resolve(nullptr));
    events::Hook<void(Obj*)> hook;
    std::string why;
    CHECK(!hook.Place(Empty, [](Obj*, const void*) {}, "a test", &why));
    CHECK(why.find("too small") != why.npos);
    CHECK_EQ(page[0], 0xC3);
}
