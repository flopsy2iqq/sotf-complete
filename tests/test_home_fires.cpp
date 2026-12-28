// home_fires: news of a fire the player left burning.
#include "base_life.h"

using namespace sc_test;
using sc::Vec3;

namespace {

SC_BINDINGS("test: home_fires");
SC_CLASS(Flames, "Rendering", "FireParticle");
SC_FIELD(Burning, Flames, "static System.Collections.Generic.List<Rendering.FireParticle> FireParticles", Obj*);
SC_CLASS(Piece, "Construction", "StructureElement");
SC_CLASS(Fuel, "Construction", "CookingFireNew.FuelController");
SC_METHOD(DrainRate, Fuel, "System.Single get_DrainRate()", float(Obj*));
SC_FIELD(Rate, Fuel, "System.Single _drainRate", float);
SC_FIELD(RateInRain, Fuel, "System.Single _drainRateRaining", float);
SC_CLASS(Weather, "TheForest.World", "WeatherSystem");
SC_FIELD(TheWeather, Weather, "static TheForest.World.WeatherSystem Instance", Obj*);
SC_FIELD(Clouds, Weather, "Sons.Atmosphere.CloudState _cloudState", int32_t);

struct Hearth : BaseLife {
    static constexpr const char* kFire = "Construction.CookingFireNew";
    static constexpr const char* kFlames = "Rendering.FireParticle";
    double pace = 30;  // seconds of the game's day in a real one
    std::vector<Obj*> fires, pieces, burning;
    Obj* weather = nullptr;
    Hearth() {
        game.On("UnityEngine.Time::get_deltaTime", [this](Call& c) { c.Return(game.frame.dt); });
        game.On("Sons.Environment.TimeOfDayHolder::GetTimeOfDayDelta", [this](Call& c) { c.Return(pace * game.frame.dt); });
        // Clamp01(FuelDrainRate), and not a rate at all.
        game.On("Construction.CookingFireNew.FuelController::get_DrainRate", [](Call& c) { c.Return(1.0f); });
        weather = game.New("TheForest.World.WeatherSystem");
        game.StaticField<Obj*>("TheForest.World.WeatherSystem", "Instance") = weather;
        Fire({2, 0, 0}, 3000);
        Start("home_fires");
        game.Ticks(100, 0.1f);
    }
    // As the prefabs FireElement and BonFireElement of the game are made: the
    // flames and their light hang in another branch than the script that cooks.
    Obj* Fire(Vec3 at, float fuel, const char* name = "FireElement(Clone)") {
        Obj* piece = game.NewGameObject(name, {"Construction.StructureElement"});
        Move(piece, at);
        Obj* cooking = Under(piece, game.NewGameObject("CookingSystem", {kFire}));
        Move(cooking, at);
        Obj* all = Under(piece, game.NewGameObject("FireAll"));
        Obj* flames = Under(all, game.NewGameObject("FireParticle", {kFlames}));
        (void)Under(flames, game.NewGameObject("FireLight", {"UnityEngine.Light"}));
        pieces.push_back(piece);
        burning.push_back(game.Component(flames, kFlames));
        List();
        Obj* fire = game.Component(cooking, kFire);
        game.Field<Obj*>(fire, "_fuel") = game.New("Construction.CookingFireNew.FuelController");
        game.Field<float>(game.Field<Obj*>(fire, "_fuel"), "_drainRate") = 0.0533f;
        game.Field<float>(game.Field<Obj*>(fire, "_fuel"), "_drainRateRaining") = 0.1778f;
        Obj* state = game.New("Construction.CookingFireNew.FireSaveData");
        game.Field<Obj*>(fire, "_saveData") = state;
        game.Field<bool>(state, "<IsLit>k__BackingField") = true;
        game.Field<float>(state, "<Fuel>k__BackingField") = fuel;
        game.Field<float>(state, "<FuelDrainRate>k__BackingField") = 1;
        fires.push_back(fire);
        return fire;
    }
    void List() { game.StaticField<Obj*>(kFlames, "FireParticles") = game.List(burning); }
    // Burned down, and the game has taken it away (CookingFireNew.DestroyFire).
    void Gone(size_t i = 0) {
        burning.erase(burning.begin() + static_cast<std::ptrdiff_t>(i));
        List();
        game.Kill(fires[i]);
        game.Kill(pieces[i]);
    }
    Obj* State_(size_t i = 0) { return game.Field<Obj*>(fires[i], "_saveData"); }
    void Fuel(float v, size_t i = 0) { game.Field<float>(State_(i), "<Fuel>k__BackingField") = v; }
    void Lit(bool on, size_t i = 0) { game.Field<bool>(State_(i), "<IsLit>k__BackingField") = on; }
    void Go(float x) {
        const float dx = x - game.frame.playerPos.x;
        game.frame.playerPos.x += dx;
        game.frame.cameraPos.x += dx;
        game.Ticks(40, 0.1f);
    }
};

}  // namespace

TEST(HomeFires_OutWhileThePlayerWasAway) {
    Hearth h;
    CHECK(h.told.empty());
    h.Go(100);
    h.Lit(false);
    CHECK(h.told.empty());
    h.Go(3);
    CHECK_EQ(h.told.size(), 1u);
    CHECK_EQ(h.told.back(), "The fire you left has gone out");
    h.Go(100);  // it was out already
    h.Go(3);
    CHECK_EQ(h.told.size(), 1u);
}

TEST(HomeFires_HowLongItStillBurns) {
    Hearth h;
    h.Go(100);
    h.Go(3);  // 3000 of fuel, 1.6 in a second: 31 minutes
    CHECK(h.told.empty());
    h.Go(100);
    h.Fuel(270);
    h.Go(3);
    CHECK_EQ(h.told.size(), 1u);
    CHECK_EQ(h.told.back(), "The fire here burns for about 3 min more");
}

// Rain more than triples it.
TEST(HomeFires_WoodBurnsFasterInRain) {
    Hearth h;
    h.Go(100);
    h.Fuel(900);
    h.Go(3);  // 9 minutes
    CHECK(h.told.empty());
    h.Go(100);
    h.game.Field<int32_t>(h.weather, "_cloudState") = 3;
    h.Go(3);
    CHECK_EQ(h.told.size(), 1u);
    CHECK_EQ(h.told.back(), "The fire here burns for about 3 min more");
}

TEST(HomeFires_BurnedDownAndTakenAwayIsOut) {
    Hearth h;
    h.Go(100);
    h.Gone();
    h.game.Ticks(30, 0.1f);
    CHECK(h.told.empty());
    h.Go(3);
    CHECK_EQ(h.told.size(), 1u);
    CHECK_EQ(h.told.back(), "The fire you left has gone out");
}

// Somebody has put stones around it: another piece in the same place.
TEST(HomeFires_BuiltAnewIsNotOut) {
    Hearth h;
    h.Go(100);
    h.Fire({2, 0, 0}, 3000);
    h.Gone();
    h.game.Ticks(30, 0.1f);
    h.Go(3);
    CHECK(h.told.empty());
}

TEST(HomeFires_ATorchIsNoFire) {
    Hearth h;
    h.Fire({4, 0, 0}, 3000, "StandingFireElement(Clone)");
    h.game.Ticks(30, 0.1f);
    h.Go(100);
    h.Lit(false, 1);
    h.Go(3);
    CHECK(h.told.empty());
}

TEST(HomeFires_AnotherWorldForgetsThem) {
    Hearth h;
    h.Go(100);
    h.Gone();
    ++h.game.frame.world;
    h.Go(3);
    CHECK(h.told.empty());
}

TEST(HomeFires_AFireBesideOneThatIsAboutToGoOut) {
    Hearth h;
    h.Fuel(60);
    h.game.Ticks(40, 0.1f);
    CHECK_EQ(h.told.size(), 1u);
    CHECK_EQ(h.told.back(), "A fire nearby is about to go out");
    h.game.Ticks(100, 0.1f);
    CHECK_EQ(h.told.size(), 1u);  // once
    h.Fuel(600);                  // wood
    h.game.Ticks(10, 0.1f);
    h.Fuel(50);
    h.game.Ticks(40, 0.1f);
    CHECK_EQ(h.told.size(), 2u);
    h.Fuel(600);
    h.game.Ticks(10, 0.1f);
    h.game.frame.cameraForward = sc::Normalized(Vec3{2, -1.7f, 0});  // they look at it
    h.Fuel(50);
    h.game.Ticks(40, 0.1f);
    CHECK_EQ(h.told.size(), 2u);
}

TEST(HomeFires_SeveralAreOneLine) {
    Hearth h;
    h.Fire({4, 0, 0}, 3000);
    h.game.Ticks(150, 0.1f);
    h.Go(100);
    h.Lit(false, 0);
    h.Lit(false, 1);
    h.Go(3);
    CHECK_EQ(h.told.size(), 1u);
    CHECK_EQ(h.told.back(), "2 of the fires you left have gone out");
}

// A camp of others, seen from a hill and passed later.
TEST(HomeFires_StrangeFiresAreNoNews) {
    Hearth h;
    h.Fire({300, 0, 0}, 3000);
    h.Go(230);
    h.game.Ticks(150, 0.1f);
    h.Lit(false, 1);
    h.Go(300);
    CHECK(h.told.empty());
}

TEST(HomeFires_AGuestIsToldOnlyThatItIsOut) {
    Hearth h;
    h.game.frame.role = sc::Role::kClient;
    h.Go(100);
    h.Fuel(50);
    h.Go(3);
    CHECK(h.told.empty());
    h.Go(100);
    h.Lit(false);
    h.Go(3);
    CHECK_EQ(h.told.size(), 1u);
}

TEST(HomeFires_WaitsForAScreenToClose) {
    Hearth h;
    h.Go(100);
    h.Lit(false);
    h.states = {18};
    h.Go(3);
    CHECK(h.told.empty());
    h.states.clear();
    h.game.Ticks(10, 0.1f);
    CHECK_EQ(h.told.size(), 1u);
}

TEST(HomeFires_TakenDownAndOff) {
    Hearth h;
    h.Gone();  // before their eyes
    h.game.Ticks(10, 0.1f);
    h.Go(100);
    h.Go(3);
    CHECK(h.told.empty());
    CHECK(h.State() == sc::runner::State::kRunning);
    h.Switch(false);
    const int handles = Fake()->handles();
    for (int i = 0; i < 10; ++i) {
        h.Switch(true);
        h.game.Ticks(10, 0.1f);
        h.Switch(false);
    }
    CHECK_EQ(Fake()->handles(), handles);
}

TEST(HomeFires_PlaysWithoutSearching) {
    Hearth h;
    h.game.CheckPlaysWithoutSearching();
}
