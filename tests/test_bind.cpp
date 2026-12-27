// bind.h and il2cpp_api.h on the fake runtime: names are found with their
// exact types or refused with a reason, and calls and fields reach the game.
#include "bind.h"
#include "fake_game.h"
#include "guard.h"
#include "test_framework.h"

using namespace sc;
using namespace sc_test;

// ---- What the compiler checks

static_assert(detail::MethodFits<bool()>::Check("static System.Boolean get_IsInCaves()"));
static_assert(!detail::MethodFits<int32_t()>::Check("static System.Boolean get_IsInCaves()"));
static_assert(!detail::MethodFits<bool()>::Check("System.Boolean get_IsInCaves()"), "the object is missing");
static_assert(!detail::MethodFits<bool(Obj*)>::Check("static System.Boolean get_IsInCaves()"));
static_assert(detail::MethodFits<Vec3(Obj*)>::Check("UnityEngine.Vector3 get_position()"));
static_assert(!detail::MethodFits<Quat(Obj*)>::Check("UnityEngine.Vector3 get_position()"));
static_assert(detail::MethodFits<void(Obj*, int32_t, float)>::Check("System.Void Set(Game.Mode, System.Single)"));
static_assert(!detail::MethodFits<void(Obj*, float, float)>::Check("System.Void Set(Game.Mode, System.Single)"));
static_assert(!detail::MethodFits<void(Obj*, int32_t)>::Check("System.Void Set(Game.Mode, System.Single)"));
static_assert(!detail::MethodFits<void(Obj*, int32_t)>::Check("System.Void Set(System.Single)"));
static_assert(!detail::MethodFits<void(Obj*, uint32_t)>::Check("System.Void Set(System.Int32)"));
static_assert(!detail::MethodFits<void(Obj*, Obj*)>::Check("System.Void Set(UnityEngine.Color)"));
static_assert(detail::MethodFits<bool(Vec3, RaycastHit*)>::Check(
    "static System.Boolean Cast(UnityEngine.Vector3, UnityEngine.RaycastHit&)"));
static_assert(detail::FieldFits<float>("System.Single _wind"));
static_assert(!detail::FieldFits<int32_t>("System.Single _wind"));
static_assert(!detail::FieldFits<float>("System.Single get_wind()"));
static_assert(detail::FieldFits<Obj*>("static System.Collections.Generic.Dictionary<System.Int32, Game.X> _all"));

TEST(Bind_ASignatureIsTakenApart) {
    const Signature s = ParseSignature(
        "static System.Collections.Generic.Dictionary<System.Int32, Game.X> Find(System.Func<Game.X, "
        "System.Boolean>, UnityEngine.Vector3&)");
    CHECK(s.isStatic);
    CHECK(s.type == "System.Collections.Generic.Dictionary<System.Int32, Game.X>");
    CHECK(s.name == "Find");
    CHECK_EQ(s.count, 2);
    CHECK(s.params[0] == "System.Func<Game.X, System.Boolean>");
    CHECK(s.params[1] == "UnityEngine.Vector3&");
    const Signature f = ParseSignature("UnityEngine.Bounds <AABBBounds>k__BackingField");
    CHECK(f.name == "<AABBBounds>k__BackingField" && f.count == -1 && !f.isStatic);
    CHECK_EQ(ParseSignature("System.Void Run()").count, 0);
}

// ---- At run time

namespace {

SC_BINDINGS("test: lamp");
SC_CLASS(Lamp, "Test.Things", "Lamp");
SC_METHOD(Glow, Lamp, "System.Single Glow(System.Single, UnityEngine.Vector3)", float(Obj*, float, Vec3));
SC_METHOD(Count, Lamp, "static System.Int32 Count()", int32_t());
SC_VIRTUAL(Describe, Lamp, "System.Int32 Describe()", int32_t(Obj*));
SC_FIELD(Power, Lamp, "System.Single _power", float);
SC_FIELD(Spot, Lamp, "UnityEngine.Vector3 _place", Vec3);
SC_FIELD(Owner, Lamp, "UnityEngine.GameObject _owner", Obj*);
SC_FIELD(Newest, Lamp, "static Test.Things.Lamp _newest", Obj*);
SC_FIELD(Total, Lamp, "static System.Int32 _total", int32_t);
SC_CLASS(Shade, "Test.Things", "Lamp.Shade");
SC_FIELD(Colour, Shade, "UnityEngine.Color _colour", Color);
SC_OPTIONAL_METHOD(Newer, Lamp, "System.Void OnlyInNewerVersions()", void(Obj*));

const std::string kLamp = "Test.Things.Lamp";

}  // namespace

TEST(Bind_MethodsAndFieldsReachTheGame) {
    FakeGame game;
    std::string why;
    REQUIRE(sc_bindings.Resolve(&why));
    game.On(kLamp + "::Glow", [](Call& c) { c.Return(c.Arg<float>(0) * c.Arg<Vec3>(1).y); });
    game.On(kLamp + "::Count", [](Call& c) { c.Return(7); });
    Obj* lamp = game.New(kLamp);
    CHECK_EQ(Glow(lamp, 2, Vec3{1, 3, 5}), 6.0f);
    CHECK_EQ(Count(), 7);

    Power.Set(lamp, 0.5f);
    CHECK_EQ(game.Field<float>(lamp, "_power"), 0.5f);
    Spot.Set(lamp, {1, 2, 3});
    CHECK_EQ(Spot.Get(lamp).z, 3.0f);
    Total.Set(12);
    CHECK_EQ(game.StaticField<int32_t>(kLamp, "_total"), 12);
    CHECK_EQ(Total.Get(), 12);
}

TEST(Bind_ReferencesAreStoredWithTheWriteBarrier) {
    FakeGame game;
    REQUIRE(sc_bindings.Resolve(nullptr));
    const auto* fake = Fake();
    Obj* lamp = game.New(kLamp);
    Obj* go = game.NewGameObject("owner");
    const int before = fake->barriers();
    Owner.Set(lamp, go);
    Newest.Set(lamp);
    CHECK_EQ(fake->barriers(), before + 2);
    CHECK(Owner.Get(lamp) == go);
    CHECK(Newest.Get() == lamp);
}

TEST(Bind_TheClassInitialiserRunsBeforeTheFirstStaticAccess) {
    FakeGame game;
    REQUIRE(sc_bindings.Resolve(nullptr));
    const auto* fake = Fake();
    FakeClass* cls = fake->findClass(kLamp.c_str());
    CHECK_EQ(fake->inits(cls), 0);  // finding names runs no code of the game
    Total.Get();
    CHECK_EQ(fake->inits(cls), 1);
    Total.Get();
    CHECK_EQ(fake->inits(cls), 1);
    Count();
    Count();
    CHECK_EQ(fake->inits(cls), 2);  // once for the fields, once per method
}

TEST(Bind_ANullObjectReadsAsZeroAndTakesNoWrites) {
    FakeGame game;
    REQUIRE(sc_bindings.Resolve(nullptr));
    CHECK_EQ(Power.Get(nullptr), 0.0f);
    CHECK(Owner.Get(nullptr) == nullptr);
    Power.Set(nullptr, 1);
    Owner.Set(nullptr, nullptr);
}

TEST(Bind_AVirtualMethodCallsTheOverride) {
    FakeGame game;
    REQUIRE(sc_bindings.Resolve(nullptr));
    game.On(kLamp + "::Describe", [](Call& c) { c.Return(1); });
    CHECK_EQ(Describe(game.New(kLamp)), 1);
    const auto* fake = Fake();
    FakeClass* torch = fake->defineClass("Test.Things", "Torch", kLamp.c_str(), -1);
    fake->defineMethod(torch, "Describe", "System.Int32", "", false,
                       reinterpret_cast<void*>(+[](Obj*, const void*) -> int32_t { return 2; }));
    CHECK_EQ(Describe(game.New("Test.Things.Torch")), 2);
}

TEST(Bind_AMissingNameIsReportedWithAllOthers) {
    FakeGame game({kLamp + "::Glow", kLamp + "::_total"});
    std::string why;
    CHECK(!sc_bindings.Resolve(&why));
    CHECK(why.find("Glow") != why.npos);
    CHECK(why.find("_total") != why.npos);
    CHECK(why.find("Count") == why.npos);
    std::string again;
    CHECK(!sc_bindings.Resolve(&again));
    CHECK(again == why);
}

TEST(Bind_AMissingClassIsNamedOnce) {
    FakeGame game({kLamp});
    std::string why;
    CHECK(!sc_bindings.Resolve(&why));
    CHECK(why.find("Test.Things.Lamp not found") != why.npos);
    CHECK(why.find("Glow") == why.npos);  // follows from it
}

TEST(Bind_AnOptionalNameMayBeMissing) {
    FakeGame game({kLamp + "::OnlyInNewerVersions"});
    CHECK(sc_bindings.Resolve(nullptr));
    CHECK(!Newer);
    CHECK(static_cast<bool>(Glow));
    bool threw = false;
    try {
        Newer(game.New(kLamp));
    } catch (const std::exception&) {
        threw = true;
    }
    CHECK(threw);
}

TEST(Bind_AnotherTypeIsRefusedAndTheRealOneNamed) {
    FakeGame game({kLamp + "::Glow", kLamp + "::_power"});
    const auto* fake = Fake();
    FakeClass* cls = fake->findClass(kLamp.c_str());
    fake->defineMethod(cls, "Glow", "System.Single", "System.Double;UnityEngine.Vector3", false,
                       reinterpret_cast<void*>(+[] {}));
    fake->defineField(cls, "_power", "System.Int32", false, -1, 4);
    std::string why;
    CHECK(!sc_bindings.Resolve(&why));
    CHECK(why.find("System.Single Glow(System.Double, UnityEngine.Vector3)") != why.npos);
    CHECK(why.find("_power is a System.Int32") != why.npos);
}

TEST(Bind_StaticAndInstanceAreNotMixedUp) {
    FakeGame game({kLamp + "::Count", kLamp + "::_total"});
    const auto* fake = Fake();
    FakeClass* cls = fake->findClass(kLamp.c_str());
    fake->defineMethod(cls, "Count", "System.Int32", "", false, reinterpret_cast<void*>(+[] {}));
    fake->defineField(cls, "_total", "System.Int32", false, -1, 4);
    std::string why;
    CHECK(!sc_bindings.Resolve(&why));
    CHECK(why.find("Count") != why.npos && why.find("_total is not static") != why.npos);
}

TEST(Il2Cpp_TypeNamesAreNormalised) {
    CHECK(NormalizeTypeName("A.B+C/D") == "A.B.C.D");
    CHECK(NormalizeTypeName("System.Collections.Generic.List`1<A.B>") == "System.Collections.Generic.List<A.B>");
    CHECK(NormalizeTypeName("X<A, B>") == "X<A,B>");
}

TEST(Il2Cpp_NotReadyBeforeTheRuntimeIsUp) {
    FakeGame game;
    CHECK(Il2CppApi::Get().RuntimeReady());
    Fake()->setReady(false);
    CHECK(!Il2CppApi::Get().RuntimeReady());
}

// ---- The guard

TEST(Guard_CatchesEveryKindOfFault) {
    FakeGame game;
    CHECK(static_cast<bool>(Guarded([] {})));
    const GuardResult managed = Guarded([&] { game.Throw("NullReferenceException: x"); });
    CHECK(managed.fault == Fault::kException);
    CHECK(managed.what == "NullReferenceException: x");
    const GuardResult ours = Guarded([] { throw std::runtime_error("ours"); });
    CHECK(ours.fault == Fault::kException && ours.what == "ours");
    const GuardResult crash = Guarded([] { *reinterpret_cast<volatile int*>(0x18) = 1; });
    CHECK(crash.fault == Fault::kCrash);
    CHECK(crash.what.find("access violation at sc_tests.exe+0x") == 0);
    CHECK(crash.what.find("writing 0x18") != crash.what.npos);
}

TEST(Guard_AManagedExceptionOutOfABindingIsCaught) {
    FakeGame game;
    REQUIRE(sc_bindings.Resolve(nullptr));
    game.On(kLamp + "::Glow", [&](Call&) { game.Throw("broken lamp"); });
    Obj* lamp = game.New(kLamp);
    const GuardResult r = Guarded([&] { Glow(lamp, 1, {}); });
    CHECK(r.fault == Fault::kException && r.what == "broken lamp");
}
