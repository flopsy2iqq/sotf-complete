// Textures that stay sharp where the ground runs away from you.
//
// The game ships with anisotropic filtering switched off: "Anisotropic quality"
// in its menu is OFF by default, and OFF means off for every texture, also for
// the terrain, whose own setting says 4. Paths, floors and walls seen at a flat
// angle turn to mush a few metres away. This forces a level: 4 on a medium
// computer, 8 on a fast one. A slow one keeps the game's setting.
//
// The level costs time in the graphics card, no memory. The other half of sharp
// textures, their resolution, needs nothing: the game raises its streaming
// budget by itself to what the scene asks for.
#include "feature.h"

namespace sc {
namespace {

SC_BINDINGS("texture_detail");
SC_CLASS(Quality, "UnityEngine", "QualitySettings");
SC_METHOD(SetFiltering, Quality, "static System.Void set_anisotropicFiltering(UnityEngine.AnisotropicFiltering)",
          void(int32_t));
SC_ENGINE_ICALL(GetFiltering, "static UnityEngine.AnisotropicFiltering "
                              "UnityEngine.QualitySettings::get_anisotropicFiltering()", int32_t());
SC_CLASS(Texture, "UnityEngine", "Texture");
SC_METHOD(SetLimits, Texture, "static System.Void SetGlobalAnisotropicFilteringLimits(System.Int32, System.Int32)",
          void(int32_t, int32_t));
SC_ENUM(kForce, "UnityEngine.AnisotropicFiltering.ForceEnable", 2);

class TextureDetail final : public Feature {
public:
    TextureDetail()
        : Feature({.id = "texture_detail",
                   .section = "light",
                   .title = {"Sharper ground and walls", "Чётче земля и стены"},
                   .help = {"Textures stay sharp at a flat angle and further away.",
                            "Текстуры остаются чёткими под острым углом и вдалеке."},
                   .interval = 1,
                   .inMenu = true,
                   .bindings = &sc_bindings}) {}

    Choice level{this, "level", 0, {"auto", "2", "4", "8", "16"},
                 {"Level; auto is 4, or 8 on a fast computer", "Уровень; auto — 4, на быстром компьютере 8"}};

    void Tick(const Frame& frame) override {
        const int32_t wanted = level > 0             ? 1 << level
                               : frame.tier == Tier::kLow  ? 0
                               : frame.tier == Tier::kHigh ? 8
                                                           : 4;
        if (wanted == 0) {
            Reset();
            return;
        }
        if (wanted != applied_) {
            // The engine goes through all textures when one of these changes.
            SetLimits(wanted, 16);
            applied_ = wanted;
            LOGI("texture_detail: anisotropic filtering %d (the game's setting is %s)", wanted,
                 GetFiltering() == 0 ? "off" : "on");
        }
        filtering_.Update(GetFiltering(), [](int32_t) { return kForce; }, [](int32_t v) { SetFiltering(v); });
    }

    void Reset() override {
        if (applied_ == 0) return;
        applied_ = 0;
        filtering_.Restore(GetFiltering(), [](int32_t v) { SetFiltering(v); });
        SetLimits(-1, -1);  // the engine's own: 9 and 16
    }

private:
    Borrowed<int32_t> filtering_;
    int32_t applied_ = 0;
};
SC_FEATURE(TextureDetail);

}  // namespace
}  // namespace sc
