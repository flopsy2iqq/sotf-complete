// thunder_delay on the game's own thunder: silent until the sound has had the
// time to arrive, then as loud as ever, and never left paused.
#include "../src/features/sound_space.h"

#include "sound_bench.h"

using namespace sc;
using namespace sc_test;

namespace {

constexpr const char* kThunder = "event:/SotF Events/Ambient/Thunder/thunder_close";

struct Storm : SoundWorld {
    Obj* weather = nullptr;
    Obj* targeter = nullptr;
    fmod::OwnEvent thunder;
    Vec3 bolt{0, 600, 800};  // 1000 m away: 2.9 s

    bool Start() {
        if (!Open()) return false;
        weather = game.Component(game.NewGameObject("Weather", {"TheForest.World.WeatherSystem"}),
                                 "TheForest.World.WeatherSystem");
        targeter = game.Component(game.NewGameObject("Lightning", {"LightningTargeter"}), "LightningTargeter");
        game.StaticField<Obj*>("TheForest.World.WeatherSystem", "Instance") = weather;
        game.StaticField<Obj*>("LightningTargeter", "_instance") = targeter;
        game.On("LightningTargeter::GetLightningStrikeEndPosition", [this](Call& c) { c.Return(bolt); });
        game.frame.cameraPos = {0, 0, 0};
        game.Only("thunder_delay");
        Run(0.2f);
        return true;
    }
    // What PlayNearThunderRumbles does.
    void Strike() {
        REQUIRE(thunder.Start(fmod::Find(kThunder), {0, 0, 0}));
        game.Field<sound::GameInstance>(weather, "_nearThunderEventInstance") = {thunder.Get().handle};
    }
};

}  // namespace

TEST(ThunderDelay_TheSoundTakesItsTime) {
    Storm s;
    if (!s.Start()) return;
    s.Strike();
    s.game.Ticks(1);  // before the start goes out
    s.Settle();
    const Levels lightning = s.Listen(2.5f);
    lightning.Print("the first 2.5 s after the lightning");
    s.Run(0.4f);
    const Levels after = s.Listen(3);
    after.Print("from 2.9 s on");
    CHECK(lightning.all < -100);
    CHECK(after.all > -40);
    CHECK_EQ(s.thunder.Get().Position().y, 600.0f);  // moved to the bolt
}

TEST(ThunderDelay_KeepsAPlaceTheGameGave) {
    Storm s;
    if (!s.Start()) return;
    s.Strike();
    s.thunder.Get().SetPosition({300, 0, 0});  // PlayLightningStrike
    s.game.Ticks(1);
    s.Settle();
    CHECK(s.Listen(0.5f).all < -100);  // 300 m: 0.9 s
    CHECK_EQ(s.thunder.Get().Position().x, 300.0f);
    s.Run(0.5f);
    CHECK(s.Listen(2).all > -40);
}

TEST(ThunderDelay_NothingStaysPaused) {
    Storm s;
    if (!s.Start()) return;
    s.bolt = {0, 0, 9000};  // no longer than the option allows
    s.Strike();
    s.game.Ticks(1);
    s.Settle();
    CHECK(s.Listen(0.5f).all < -100);
    settings::SetMode(*Feature::Find("thunder_delay"), Mode::kOff);  // switched off while it waits
    runner::SettingsChanged();
    s.Run(0.2f);
    s.thunder.Get().SetPosition({0, 0, 500});
    CHECK(s.Listen(2).all > -40);
    // A thunder that is already rolling when the feature starts is left alone.
    s.game.Only("thunder_delay");
    CHECK(s.Listen(1).all > -60);
    // Leaving the world while one waits.
    s.Strike();
    s.game.Ticks(1);
    s.Settle();
    CHECK(s.Listen(0.3f).all < -100);
    s.game.LeaveWorld();
    s.Run(0.1f);
    s.thunder.Get().SetPosition({0, 0, 500});
    CHECK(s.Listen(2).all > -40);
}

TEST(ThunderDelay_WaitsWhileTheGameIsPaused) {
    Storm s;
    if (!s.Start()) return;
    s.Strike();
    s.game.Ticks(1);
    s.game.frame.paused = true;
    s.Settle();
    CHECK(s.Listen(4).all < -100);
    s.game.frame.paused = false;
    s.Run(3);
    CHECK(s.Listen(2).all > -40);
    // The game destroys its weather: no fault.
    s.game.Kill(unity::GameObjectOf(s.weather));
    s.Run(0.2f);
    CHECK(runner::StatusOf(*Feature::Find("thunder_delay")).state == runner::State::kRunning);
}
