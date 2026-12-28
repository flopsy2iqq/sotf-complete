#pragma once
// A feature of the mod: one file in src/features, one class, one static
// object. docs/DEVELOPING.md walks through a whole one; in short:
//
//     class IndoorMuffle final : public Feature {
//     public:
//         IndoorMuffle() : Feature({.id = "indoor_muffle",
//                                   .section = "sound",
//                                   .title = {"Muffled outdoors", "Глухая улица в доме"},
//                                   .help = {"...", "..."},
//                                   .bindings = &sc_bindings,
//                                   .needs = {fmod::Ready},
//                                   .yields = {compat::kSoundPhysics}}) {}
//         Option<float> cutoff{this, "cutoff_hz", 900, 200, 5000, {"...", "..."}};
//         void Tick(const Frame& frame) override;
//         void Reset() override;
//     };
//     SC_FEATURE(IndoorMuffle);
//
// The rules, which the runner (runner.h) relies on:
//  - Tick and Reset run on the game's main thread and nowhere else.
//  - Reset puts back every value the feature changed and destroys every object
//    it made. It is called when the feature is switched off, when the player
//    leaves the world, and after a fault; it must work from any state, also
//    when the game's objects are already gone, and more than once.
//  - No allocation of managed memory per tick, no search of the scene per tick,
//    and never a search for scripts while somebody looks (unity.h, "Finding
//    objects"): it takes 40 ms or more.
//  - The whole mod has 0.30 ms per frame. A feature that takes more than
//    0.15 ms on average is run less often.
//  - A C# exception ends the stage, resets the feature and tries again after a
//    few seconds, three times; an access violation switches it off at once.
#include <string>
#include <vector>

#include "bind.h"
#include "borrow.h"
#include "compat.h"
#include "frame.h"
#include "log.h"
#include "options.h"
#include "unity.h"

namespace sc {

enum class Kind {
    kLocal,  // only what this player sees and hears
    kHost,   // changes the shared world: runs alone or on the host only
    kSelf,   // changes this player's own body, which the game already syncs
};

enum class Mode {
    kOff,
    kOn,      // but it gives way to a mod in `yields`
    kAlways,  // it does not; only the ini knows this one
    kPreset,  // on with the quality presets between `from` and `upTo`
};

struct FeatureInfo {
    const char* id = "";        // lower_case; the ini key and the name in the log
    const char* section = "";   // sound, light, particles, world, building, interface, speed, cinema
    Kind kind = Kind::kLocal;
    Mode mode = Mode::kOn;      // the default
    // Something that only suits some of the quality presets says here which. The
    // player's own on or off wins, whatever the preset.
    Tier from = Tier::kLow, upTo = Tier::kUltra;
    Text title{};               // a few words, for the settings page
    Text help{};                // one or two sentences: what changes in the game
    float interval = 0;         // seconds between ticks; 0 = every frame
    bool inMenu = false;        // also ticks outside a world
    // Goes on while the others are suspended (runner::Suspend), and is never run
    // less often to save time: it moves the camera, where a skipped frame shows.
    bool always = false;
    // Never run less often to save time either: it reads keys, and a key counts
    // as pressed in one frame only.
    bool everyFrame = false;
    bool hidden = false;        // for developers: not in the shipped ini, not on the settings page
    bool tool = false;          // for developers: its time is not the mod's, and nobody gives way to it
    bool fixed = false;         // no switch and no key: runs whenever the whole mod is on
    bool evenWhenOff = false;   // runs also while the whole mod is off: the page that turns it on again
    BindTable* bindings = nullptr;                    // &sc_bindings of the file
    std::vector<bool (*)(std::string* error)> needs;  // hdrp::Ready, fmod::Ready, ...
    std::vector<const char*> yields;                  // compat.h: mods that do the same

    bool GoesByPreset() const { return from != Tier::kLow || upTo != Tier::kUltra; }
};

class Feature : public OptionOwner {
public:
    explicit Feature(FeatureInfo info);
    virtual ~Feature() = default;

    // Once, after the bindings and needs were found. false with a reason in
    // *error leaves the feature off.
    virtual bool Resolve(std::string* error) {
        (void)error;
        return true;
    }
    virtual void Tick(const Frame& frame) = 0;
    virtual void Reset() = 0;
    // The ini gives this feature something else than on or off. True when
    // the feature takes it; it is on then. For a developer's switch whose value
    // is a file name.
    virtual bool SetFromText(std::string_view text) {
        (void)text;
        return false;
    }

    const FeatureInfo& Info() const { return info_; }
    const char* Id() const { return info_.id; }

    // Every feature of the program, ordered by section and id.
    static const std::vector<Feature*>& All();
    static Feature* Find(std::string_view id);

private:
    FeatureInfo info_;
};

// Never destroyed: when the destructors of a DLL run, the other threads and the
// game's runtime are gone. A std::future would wait for ever, and the game
// would stay in memory without a window.
#define SC_FEATURE(Class) [[maybe_unused]] static Class& sc_feature_##Class = *new Class

}  // namespace sc
