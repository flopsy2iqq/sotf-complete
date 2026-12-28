// Lakes and streams you can look into.
//
// The game has one shader for all still and running water on the island and a
// material of its own for each lake. In all of them the water is murky from the
// first centimetre: the shader takes the depth of the water, but never less than
// about a metre (_UnderwaterFogBoost), so at the shore, where it is ankle-deep,
// more than half of what is seen is the colour of mud. Here that least depth
// nearly goes away and the water gets about three times thinner. How much of the
// bottom is seen is e^(-density * metres of water on the way): at 2.5 m, looking
// down at 45 degrees, that is half of it instead of a tenth, and the middle of a
// lake, 10 m deep, stays as dark as it was. Swamps stay murkier than lakes.
//
// The bright net that the sun draws on the bottom gets stronger too. The shader
// multiplies it with the murk of the water twice, so in clear water it would nearly
// vanish without that. It goes with the sun: at night and in caves it is the game's.
//
// WATER QUALITY in the menu is nothing but two switches of this shader: with LOW
// there is neither refraction nor that net. With the `ultra` preset, where the
// graphics card has time to spare, both are on whatever the menu says.
//
// The sea is another shader and is left alone.
#include <algorithm>
#include <vector>

#include "feature.h"
#include "light_look.h"

namespace sc {
namespace {

SC_BINDINGS("clear_water");
SC_CLASS(Resources, "UnityEngine", "Resources");
SC_METHOD(FindAssets, Resources, "static UnityEngine.Object[] FindObjectsOfTypeAll(System.Type)", Obj*(Obj*));
SC_CLASS(Material, "UnityEngine", "Material");

constexpr float kShallow = 0.25f;  // of the least depth, at full clarity
// The density of most lakes is 0.6 to 1, of the clearest 0.2, of a swamp 3.
float Thinner(float density, float clarity) {
    const float clear = std::min(density, 0.22f + 0.25f * std::max(density - 0.6f, 0.0f));
    return std::max(density + (clear - density) * clarity, density * 0.1f);
}
constexpr int kDaySteps = 10;      // the net of light follows the sun in steps
// The menu writes 0 or 1 and the shader asks whether it is 0. So this is "on", and
// a 1 that is there afterwards is the menu's.
constexpr float kOnByMod = 1.5f;

class ClearWater final : public Feature {
public:
    ClearWater()
        : Feature({.id = "clear_water",
                   .section = "light",
                   .title = {"Clear water", "Прозрачная вода"},
                   .help = {"You can see the bottom of lakes and streams down to 2 or 3 metres, with a net of sunlight "
                            "moving on it.",
                            "Дно озёр и ручьёв видно до глубины 2–3 метров, и по нему бегает сетка солнечного света."},
                   .interval = 0.2f,
                   .bindings = &sc_bindings,
                   .needs = {light::LookReady}}) {}

    Option<float> clarity{this, "clarity", 1, 0, 1.4f, {"How clear the water is", "Насколько прозрачна вода"}, 0.1f};
    Option<float> net{this, "sun_net", 2, 1, 4,
                      {"Net of sunlight on the bottom: how much stronger", "Сетка света на дне: во сколько раз ярче"}, 0.1f};
    Option<bool> always{this, "even_on_low", {false, false, false, true},
                        {"Refraction and that net also with WATER QUALITY on LOW",
                         "Преломление и эта сетка и при качестве воды LOW"}};

    bool Resolve(std::string*) override {
        for (int i = 0; i < kIds; ++i) ids_[i] = unity::PropertyId(kNames[i]);
        return true;
    }

    void Tick(const Frame& frame) override {
        if (!Found(frame)) return;
        const float up = frame.night || frame.inCave ? 0 : light::LightElevation();
        const int day = static_cast<int>(SmoothStep(InverseLerp(0, 14, up)) * kDaySteps + 0.5f);
        Switches();
        if (day == day_ && clarity == clarity_ && net == net_ && forced_ == forcedBefore_) return;
        day_ = day, clarity_ = clarity, net_ = net, forcedBefore_ = forced_;
        const float sun = static_cast<float>(day) / kDaySteps;
        const float shallow = std::max(1 - (1 - kShallow) * clarity, 0.0f);
        // Where the menu has switched the net off, a night has none at all.
        const float bright = forced_ ? net * sun : 1 + (net - 1) * sun;
        for (Water& w : waters_) {
            Obj* m = w.material.Get();
            if (!unity::Alive(m)) continue;
            Change(w.density, m, kDensity, [&](float base) { return Thinner(base, clarity); });
            Change(w.least, m, kLeastDepth, [&](float base) { return base * shallow; });
            Change(w.net, m, kNet, [&](float base) { return base * bright; });
        }
    }

    void Reset() override {
        for (Water& w : waters_) {
            Obj* m = w.material.Get();
            if (!unity::Alive(m)) continue;
            PutBack(w.density, m, kDensity);
            PutBack(w.least, m, kLeastDepth);
            PutBack(w.net, m, kNet);
        }
        waters_.clear();
        list_ = {};
        next_ = 0;
        looks_ = 0;
        lookAt_ = 0;
        day_ = -1;
        forced_ = false;
        for (int i = 0; i < 2; ++i)
            switch_[i].Restore(unity::GetGlobalFloat(ids_[kRefraction + i]),
                               [&](float v) { unity::SetGlobalFloat(ids_[kRefraction + i], v); });
    }

private:
    enum { kDensity, kLeastDepth, kNet, kRefraction, kNetSwitch, kIds };
    static constexpr const char* kNames[kIds] = {"_UnderwaterFogDensity", "_UnderwaterFogBoost", "_CausticsStrength",
                                                 "_Sons_EnableRefractionOnWater", "_Sons_EnableCausticsOnWater"};
    static constexpr size_t kFew = 20;  // the island has more than a hundred

    struct Water {
        ManagedRef material;
        Borrowed<float> density, least, net;
    };

    template <class F>
    void Change(Borrowed<float>& value, Obj* material, int id, const F& wanted) {
        value.Update(unity::GetFloat(material, ids_[id]), wanted,
                     [&](float v) { unity::SetFloat(material, ids_[id], v); });
    }
    void PutBack(Borrowed<float>& value, Obj* material, int id) {
        value.Restore(unity::GetFloat(material, ids_[id]), [&](float v) { unity::SetFloat(material, ids_[id], v); });
    }

    // The materials are assets that come with the world and stay. The list of all
    // that are loaded takes some milliseconds, so it is made while the screen is
    // still black, and gone through in parts.
    bool Found(const Frame& frame) {
        if (list_.empty()) {
            if (waters_.size() >= kFew || looks_ >= 3) return !waters_.empty();
            if (frame.now < lookAt_) return !waters_.empty();
            // Once more when the lakes were not there yet: later, and later again.
            lookAt_ = frame.now + (looks_ == 0 ? 8 : 40);
            ++looks_;
            list_ = unity::ObjArray(FindAssets(Material.Type()));
            next_ = 0;
        }
        const int atOnce = frame.unseen ? 1 << 20 : 1500;
        for (int n = 0; n < atOnce && next_ < list_.size(); ++n, ++next_) {
            Obj* m = list_[next_];
            if (!unity::Alive(m) || !unity::HasProperty(m, ids_[kLeastDepth])) continue;
            if (!unity::HasProperty(m, ids_[kNet])) continue;
            const int32_t id = unity::InstanceId(m);
            if (std::any_of(waters_.begin(), waters_.end(),
                            [&](const Water& w) { return unity::InstanceId(w.material.Get()) == id; }))
                continue;
            waters_.emplace_back().material.Set(m);
            day_ = -1;
        }
        if (next_ < list_.size()) return false;
        list_ = {};
        if (waters_.size() >= kFew && !told_) {
            told_ = true;
            LOGI("clear_water: %zu lakes and streams are clearer; a density of 0.61 becomes %.2f", waters_.size(),
                 Thinner(0.61f, clarity));
        } else if (looks_ >= 3 && waters_.size() < kFew && !told_) {
            told_ = true;
            LOGW("clear_water: only %zu lakes and streams found in this world", waters_.size());
        }
        return !waters_.empty();
    }

    // The two switches of the menu, 0 or 1. Only both together: without refraction
    // the net would have the brightness of a lamp.
    void Switches() {
        bool forced = false;
        for (int i = 0; i < 2; ++i) {
            const int32_t id = ids_[kRefraction + i];
            const float now = unity::GetGlobalFloat(id);
            if (always) {
                switch_[i].Update(now, [](float base) { return base == 0 ? kOnByMod : base; },
                                  [&](float v) { unity::SetGlobalFloat(id, v); });
                forced |= switch_[i].Base() == 0;
            } else if (switch_[i].Held()) {
                switch_[i].Restore(now, [&](float v) { unity::SetGlobalFloat(id, v); });
            }
        }
        forced_ = forced;
    }

    int32_t ids_[kIds] = {};
    std::vector<Water> waters_;
    unity::ObjArray list_;
    size_t next_ = 0;
    int looks_ = 0, day_ = -1;
    double lookAt_ = 0;
    float clarity_ = -1, net_ = -1;
    Borrowed<float> switch_[2];
    bool forced_ = false, forcedBefore_ = false, told_ = false;
};
SC_FEATURE(ClearWater);

}  // namespace
}  // namespace sc
