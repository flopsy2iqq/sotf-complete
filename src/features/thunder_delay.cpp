// Thunder arrives after the lightning, one second for every 340 metres.
//
// WeatherSystem.PlayNearThunderRumbles starts the thunder and the lightning in
// the same step and keeps the thunder's instance in a field. This runs just
// before the game hands its sound commands to FMOD, so an instance that is new
// in that field has not been heard yet: it is paused here, and goes on when the
// sound would have arrived. No hook.
//
// The game also plays that thunder at the origin of the world, wherever the bolt
// is. It is moved to the foot of the bolt; the thunder that PlayLightningStrike
// starts already has a place of its own and keeps it. Distant rumbles have no
// lightning and are left alone.
#include <algorithm>

#include "feature.h"
#include "fmod.h"
#include "sound_space.h"

namespace sc {
namespace {

SC_BINDINGS("thunder_delay");
SC_CLASS(WeatherSystem, "TheForest.World", "WeatherSystem");
SC_FIELD(Weather, WeatherSystem, "static TheForest.World.WeatherSystem Instance", Obj*);
SC_FIELD(NearThunder, WeatherSystem, "FMOD.Studio.EventInstance _nearThunderEventInstance", sound::GameInstance);
SC_CLASS(LightningTargeter, "", "LightningTargeter");
SC_FIELD(Targeter, LightningTargeter, "static LightningTargeter _instance", Obj*);
SC_METHOD(StrikeEnd, LightningTargeter, "UnityEngine.Vector3 GetLightningStrikeEndPosition()", Vec3(Obj*));

constexpr float kSpeedOfSound = 340;

class ThunderDelay final : public Feature {
public:
    ThunderDelay()
        : Feature({.id = "thunder_delay",
                   .section = "sound",
                   .title = {"Thunder after lightning", "Гром после молнии"},
                   .help = {"You see the lightning first and hear the thunder seconds later, the farther the later. "
                            "It comes from where the bolt was.",
                            "Сначала видна молния, а гром приходит через несколько секунд: чем дальше, тем позже. "
                            "Звук идёт оттуда, где была молния."},
                   .bindings = &sc_bindings,
                   .needs = {fmod::Ready}}) {}

    Option<float> longest{this, "longest_s", 6, 1, 15,
                          {"The longest wait, seconds", "Самая долгая задержка, секунды"}, 0.5f};

    void Tick(const Frame& frame) override {
        Obj* weather = Weather.Get();
        if (!unity::Alive(weather)) return;
        const fmod::Instance thunder{NearThunder.Get(weather).handle};
        if (thunder != last_) {
            LetGo();
            last_ = thunder;
            // What was already playing when the feature started has been heard.
            if (seen_ && thunder.Valid()) Hold(thunder, weather, frame);
        }
        seen_ = true;
        if (!held_) return;
        if (!frame.paused) wait_ -= frame.dt;
        if (wait_ <= 0) LetGo();
    }

    void Reset() override {
        LetGo();
        last_ = {};
        seen_ = false;
    }

private:
    void Hold(const fmod::Instance& thunder, Obj* weather, const Frame& frame) {
        Vec3 at = thunder.Position();
        const bool nowhere = Distance(at, unity::Position(unity::TransformOf(weather))) < 1;
        if (Obj* targeter = Targeter.Get(); nowhere && unity::Alive(targeter)) {
            at = StrikeEnd(targeter);
            thunder.SetPosition(at);
        }
        const float distance = Distance(at, frame.cameraPos);
        wait_ = std::min(distance / kSpeedOfSound, static_cast<float>(longest));
        if (wait_ < 0.05f || !thunder.SetPaused(true)) return;
        held_ = thunder;
        if (!told_) {
            told_ = true;
            LOGI("thunder_delay: lightning %.0f m away, the thunder follows in %.1f s", distance, wait_);
        }
    }
    void LetGo() {
        if (held_) held_.SetPaused(false);  // does nothing when it has ended
        held_ = {};
    }

    fmod::Instance last_, held_;
    float wait_ = 0;
    bool seen_ = false, told_ = false;
};

SC_FEATURE(ThunderDelay);

}  // namespace
}  // namespace sc
