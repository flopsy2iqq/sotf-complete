// Less film grain, darkness in the corners and colour fringes.
//
// The game's menu can only switch grain and fringes on and off, and the
// vignette not at all. Here each keeps a share of its strength. What the player
// switched off in the menu stays off: the menu switches the component of the
// base volume off, and then nothing is overridden. The red vignette at low
// health and the one while drowning lie on a higher priority and are not
// touched. At night the corners stay as dark as in the game: there they are a
// part of the darkness.
//
// One more thing lives here, the camera's "Stop NaNs". The game leaves it off.
// Now and then a shader divides by zero in a single pixel, and the picture is
// made from the one before, so that pixel spreads until the whole screen is
// black but for the sun. With it such a pixel is taken out at once.
#include "feature.h"
#include "light_look.h"

namespace sc {
namespace {

SC_BINDINGS("clean_picture");
SC_CLASS(Grain, "UnityEngine.Rendering.HighDefinition", "FilmGrain");
SC_FIELD(GrainIntensity, Grain, "UnityEngine.Rendering.ClampedFloatParameter intensity", Obj*);
SC_CLASS(Vignette, "UnityEngine.Rendering.HighDefinition", "Vignette");
SC_FIELD(VignetteIntensity, Vignette, "UnityEngine.Rendering.ClampedFloatParameter intensity", Obj*);
SC_CLASS(Fringes, "UnityEngine.Rendering.HighDefinition", "ChromaticAberration");
SC_FIELD(FringesIntensity, Fringes, "UnityEngine.Rendering.ClampedFloatParameter intensity", Obj*);
SC_CLASS(CameraData, "UnityEngine.Rendering.HighDefinition", "HDAdditionalCameraData");
SC_FIELD(StopNans, CameraData, "System.Boolean stopNaNs", bool);

class CleanPicture final : public Feature {
public:
    CleanPicture()
        : Feature({.id = "clean_picture",
                   .section = "light",
                   .title = {"Cleaner picture", "Чище картинка"},
                   .help = {"Less film grain, lighter corners by day, no colour fringes. What you switched off in the game's "
                            "menu stays off.",
                            "Меньше зерна, днём светлее углы, без цветной каймы. Выключенное в меню игры остаётся "
                            "выключенным."},
                   .interval = 0.5f,
                   .bindings = &sc_bindings,
                   .needs = {light::LookReady}}) {}

    Option<float> grain{this, "grain", 0.5f, 0, 1, {"Film grain left", "Сколько оставить зерна"}, 0.05f};
    Option<float> corners{this, "corners", 0.7f, 0, 1, {"Dark corners left", "Сколько оставить затемнения углов"}, 0.05f};
    Option<bool> broken{this, "stop_black_screen", true, {"A broken pixel cannot turn the screen black", "Битый пиксель не зачернит экран"}};
    Option<float> fringes{this, "fringes", 0, 0, 1, {"Colour fringes left", "Сколько оставить цветной каймы"}, 0.05f};

    void Tick(const Frame& frame) override {
        Guard(frame);
        // Above the colour grades, below the effects of low health and drowning.
        if (!volume_) {
            if (!volume_.Create("sotf-complete clean picture", 0.6f, frame.camera)) return;
            own_[0].Set(volume_.Add(Grain));
            own_[1].Set(volume_.Add(Vignette));
            own_[2].Set(volume_.Add(Fringes));
            volume_.SetWeight(1);
            night_ = frame.night ? 1.0f : 0.0f;
        }
        night_ = MoveTowards(night_, frame.night ? 1.0f : 0.0f, frame.dt / 20);
        const float was[] = {Reduce(0, Grain, GrainIntensity, grain), Reduce(1, Vignette, VignetteIntensity, Lerp(corners, 1, night_)),
                             Reduce(2, Fringes, FringesIntensity, fringes)};
        if (!told_) {
            told_ = true;
            LOGI("clean_picture: the game has grain %.2f, corners %.2f, fringes %.2f; left are %.0f, %.0f and %.0f %%",
                 was[0], was[1], was[2], 100 * grain, 100 * corners, 100 * fringes);
        }
    }

    void Reset() override {
        volume_.Destroy();
        for (ManagedRef& o : own_) o.Reset();
        if (Obj* data = guarded_.Get(); unity::Alive(data)) StopNans.Set(data, false);
        guarded_.Reset();
    }

private:
    void Guard(const Frame& frame) {
        Obj* data = unity::GetComponent(frame.camera, CameraData);
        if (!unity::Alive(data)) return;
        if (broken && !StopNans.Get(data)) {
            StopNans.Set(data, true);
            guarded_.Set(data);
        } else if (!broken && data == guarded_.Get()) {
            StopNans.Set(data, false);
            guarded_.Reset();
        }
    }

    // Returns the game's own strength; 0 when it is off.
    float Reduce(int which, const ClassRef& cls, const Field<Obj*, false>& intensity, float share) {
        // Some grades of the menu bring their own.
        Obj* game = nullptr;
        for (Obj* volume : {light::GradeVolume(), light::BaseVolume()}) {
            Obj* c = light::ActiveComponent(volume, cls);
            if (c && hdrp::Overridden(intensity.Get(c))) {
                game = intensity.Get(c);
                break;
            }
        }
        Obj* own = intensity.Get(own_[which].Get());
        const float strength = hdrp::Value<float>(game);
        if (game && strength > 0) hdrp::Override(own, strength * share);
        else hdrp::ClearOverride(own);
        return strength;
    }

    hdrp::OwnVolume volume_;
    ManagedRef own_[3];
    ManagedRef guarded_;  // the camera's data, when the switch is ours
    float night_ = 0;
    bool told_ = false;
};
SC_FEATURE(CleanPicture);

}  // namespace
}  // namespace sc
