#pragma once
// What the light features share: the look the game itself sets, and two tools
// for places that are too dark to see.
//
// How the game builds its picture (main scene, volumes by priority):
//   -10        the base: exposure, fog, bloom, grain, vignette
//   -9, -8     dusk, night, sunrise, weighted by the height of the sun
//   0          the colour grade the player chose in the menu
//   0 .. 2     caves, cellars, bunkers; low health 1, drowning 2, brightness 2
//   10, 100    pause menu; fades to black
// A volume of the mod sits between those, so that the game's own effects for
// low health, drowning, cutscenes and menus stay on top.
//
// Exposure is the mode "curve mapping": the metered brightness goes through a
// curve, and the result is held between two more curves, limitMinCurveMap and
// limitMaxCurveMap. The base volume holds the lower one at EV 4 everywhere,
// which is why everything below a certain light is black: the eyes of the game
// stop adapting there. That is the case in caves. Under the moon the curve gives
// EV 5 to 6, so the limit does nothing, and what counts is the compensation. The
// game's shader takes it off before it applies the limits:
//   EV = clamp(adapt(curve(metered) - compensation), limitMin, limitMax)
// The metering is an average of logarithms: a little light in all the dark
// places makes the rest of the picture darker.
#include <string>
#include <vector>

#include "frame.h"
#include "hdrp.h"
#include "unity.h"

namespace sc::light {

bool LookReady(std::string* error);  // for FeatureInfo::needs

// The volume with the game's base look, and the one of the colour grade that
// is chosen in the menu. The menu's "Default" is no grade: the game knows eleven
// others by name, and with "Default" none of them is active. The scene has a
// volume called "Default" as well, but nothing ever switches it on. So nullptr
// here is the normal case.
Obj* BaseVolume();
Obj* GradeVolume();

// The component of this class in a volume's profile: nullptr when the profile
// has none, or when it is switched off there. The menu's switches (film grain,
// chromatic aberration, bloom...) switch the component of the base volume off.
Obj* ActiveComponent(Obj* volume, const ClassRef& component);

// The height of the sun above the horizon in degrees, negative below it; the
// moon's when the game has switched to it.
float LightElevation();
float Elevation(Obj* light);  // of one light

// What the game's volumes make of a parameter together: the base, dusk, night
// and sunrise by their weights, and the chosen colour grade. A volume of the mod
// that wants "a little more than the game" has to know it, because a volume
// replaces what is below it. The blended result of the camera is no help there:
// it contains the mod's own volumes.
class GameLook {
public:
    void Update(double now);  // reads the weights; now and then before questions, not every frame
    // Counts volumes below this priority. T is float, Vec4 or int32_t (which
    // HDRP does not mix); none is the answer when no volume sets the parameter.
    // parameter is a field of the component, or anything with such a Get.
    template <class T, class P>
    T Below(float priority, const ClassRef& component, const P& parameter, T none) const {
        for (const Layer& l : layers_) {
            if (l.weight <= 0 || l.priority >= priority) continue;
            Obj* c = ActiveComponent(l.volume.Get(), component);
            Obj* p = c ? parameter.Get(c) : nullptr;
            if (hdrp::Overridden(p)) none = Mix(none, hdrp::Value<T>(p), l.weight);
        }
        return none;
    }
    void Reset();

private:
    struct Layer {
        ManagedRef volume;
        float priority = 0, weight = 0;
    };
    static float Mix(float a, float b, float t) { return Lerp(a, b, t); }
    static int32_t Mix(int32_t, int32_t b, float) { return b; }  // asked only when t > 0
    static Vec4 Mix(Vec4 a, Vec4 b, float t) {
        return {Lerp(a.x, b.x, t), Lerp(a.y, b.y, t), Lerp(a.z, b.z, t), Lerp(a.w, b.w, t)};
    }

    std::vector<Layer> layers_;  // by priority, the lowest first
    int32_t base_ = 0;
    double again_ = 0;
};

// The hour has made a leap: the player slept, loaded a save or used a console.
// What follows the hour slowly must not creep after it then.
class Leap {
public:
    bool Happened(const Frame& frame);  // and for a second after it, until sun and weather have followed

private:
    float hour_ = -1;
    double until_ = 0;
};

// How dark it may get before the picture stops getting brighter: overrides the
// lower limit of the exposure, and the compensation when one is given.
class ExposureFloor {
public:
    bool Create(const char* name, float priority, Obj* camera);
    explicit operator bool() const { return static_cast<bool>(volume_); }
    float GameFloor() const { return game_; }  // the game's own limit, in EV
    // Off when the limit is the game's own and there is no compensation. A
    // compensation above 0 makes the picture that many steps brighter.
    void Set(float ev, float compensation = 0);
    void Destroy();

private:
    hdrp::OwnVolume volume_;
    ManagedRef curve_, compensation_;
    float game_ = 4, ev_ = -100, steps_ = 0;
};

// A faint light that belongs to the eyes and not to the world: it shows shapes
// around the player where the game has no light at all. It stands behind and
// above the head, so that a wall right ahead is not much brighter than one a
// few steps away. No shadows, no reflections, no effect on fog.
class EyeLight {
public:
    void Follow(const Frame& frame, float candela, Color color);  // every frame; 0 is off
    void Destroy();

private:
    unity::OwnObject object_;
    ManagedRef data_;
    float candela_ = -1;
    bool on_ = true;
};

}  // namespace sc::light
