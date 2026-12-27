// The logo before the main menu stays for a second and a half, not for five.
//
// The first scene of the game shows the maker's logo and a LoadScene that waits
// for 5 s of its field _delay before it loads the menu. Nothing uses the time:
// what the scene starts (Steam, the sound, the languages) is started in its
// first frames. The sound has to have its banks before the menu asks for music,
// so that is waited for.
#include "feature.h"

namespace sc {
namespace {

SC_BINDINGS("quick_start");
SC_CLASS(LoadScene, "Sons.Loading", "LoadScene");
SC_FIELD(OfAWorld, LoadScene, "System.Boolean _isMainSceneLoad", bool);
SC_FIELD(Started, LoadScene, "System.Boolean _startLoadSequence", bool);
SC_FIELD(Delay, LoadScene, "System.Single _delay", float);
SC_CLASS(StudioSystem, "", "FMOD_StudioSystem");
SC_METHOD(HasBanks, StudioSystem, "static System.Boolean get_HasBanksLoaded()", bool());

constexpr float kLong = 2;         // a wait worth ending; every other loader has 0.2 s at most
constexpr double kLogo = 1.5;      // seconds it stays: time to read it, and for the languages to load
constexpr double kNoLogo = 10;     // no such loader so long after the start: it was missed

class QuickStart final : public Feature {
public:
    QuickStart()
        : Feature({.id = "quick_start",
                   .section = "speed",
                   .kind = Kind::kLocal,
                   .title = {"Short logo at the start", "Короткая заставка"},
                   .help = {"The logo before the main menu stays for a second and a half and not for five",
                            "Логотип перед главным меню держится полторы секунды, а не пять"},
                   .inMenu = true,
                   .bindings = &sc_bindings}) {}

    void Tick(const Frame& frame) override {
        if (over_) return;
        if (since_ < 0) since_ = frame.now;
        if (frame.place != Place::kMenu || frame.now - since_ > kNoLogo) {
            over_ = true;
            return;
        }
        if (!loader_) {
            for (Obj* o : search_.List())
                if (unity::Alive(o) && Started.Get(o) && !OfAWorld.Get(o) && Delay.Get(o) > kLong) loader_.Set(o);
            return;
        }
        Obj* loader = loader_.Get();
        if (!unity::Alive(loader)) {
            over_ = true;
            return;
        }
        if (frame.now - since_ < kLogo || !HasBanks()) return;
        LOGI("quick_start: the logo ends after %.1f s instead of %.0f", frame.now - since_, Delay.Get(loader));
        Delay.Set(loader, 0);
        over_ = true;
    }

    // There is one start: nothing to put back. Switched on again later it finds
    // no such loader and is done.
    void Reset() override {
        loader_.Reset();
        since_ = -1;
        over_ = false;
    }

private:
    unity::ScriptSearch search_{LoadScene};
    ManagedRef loader_;
    double since_ = -1;
    bool over_ = false;
};
SC_FEATURE(QuickStart);

}  // namespace
}  // namespace sc
