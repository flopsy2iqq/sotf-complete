// The moon as one remembers it: orange when it comes up over the sea, and in some
// nights with a ring around it.
//
// Low over the horizon its light has a long way through the air, which takes the
// blue out of it. The game's moon has the same white at every height. The colour
// goes on its disk only (surfaceTint of the light, which nothing but the picture
// of the disk uses): the light on the ground stays exactly what it is.
//
// The ring is ice in a thin veil of clouds, 22 degrees from the moon: a sharp
// reddish inner edge, and a soft white outside. It is a picture far behind the
// mountains that adds a little light to the sky, and none to the world.
#include "borrow.h"
#include "hdrp.h"
#include "life_fx.h"
#include "sky_fx.h"

namespace sc {
namespace {

SC_BINDINGS("moonrise");
SC_CLASS(HdLight, "UnityEngine.Rendering.HighDefinition", "HDAdditionalLightData");
SC_METHOD(DiskTint, HdLight, "UnityEngine.Color get_surfaceTint()", Color(Obj*));
SC_METHOD(SetDiskTint, HdLight, "System.Void set_surfaceTint(UnityEngine.Color)", void(Obj*, Color));

constexpr Color kLow{1, 0.5f, 0.2f, 1};  // the colour right over the horizon
constexpr float kWhiteFrom = 20;         // degrees
constexpr float kInner = 20.6f, kEdge = 21.7f, kOuter = 28.5f;  // of the ring, degrees
constexpr float kRingLight = 0.022f;     // linear; the clear night sky behind it has about 0.03
constexpr float kRingFar = 9000;         // metres; behind every mountain
constexpr float kRingComes = 40;         // seconds

Color Ring(float u, float) {
    const float angle = Lerp(kInner, kOuter, u);
    const auto light = [&](float from) {  // of one colour, whose ring begins at this angle
        return SmoothStep(InverseLerp(from, from + 0.7f, angle)) * std::exp(-std::max(angle - from - 0.7f, 0.0f) / 1.7f) *
               SmoothStep(InverseLerp(kOuter, kOuter - 1.5f, angle));
    };
    return {light(kEdge - 0.45f), light(kEdge - 0.12f) * 0.95f, light(kEdge + 0.15f), 1};
}

class Moonrise final : public Feature {
public:
    Moonrise()
        : Feature({.id = "moonrise",
                   .section = "light",
                   .title = {"Red moonrise and moon ring", "Красный восход луны и гало"},
                   .help = {"The moon is orange low over the horizon, and in some nights a faint ring surrounds it. The night "
                            "gets no brighter.",
                            "Низко над горизонтом луна оранжевая, а в иные ночи вокруг неё бледное кольцо. Ночь от этого не "
                            "светлее."},
                   .bindings = &sc_bindings,
                   .needs = {sky::Ready, hdrp::Ready}}) {}

    Option<float> color{this, "color", 1, 0, 1, {"How red the low moon is", "Насколько красна низкая луна"}, 0.1f};
    Option<float> ring{this, "ring", 1, 0, 3, {"Brightness of the ring, 0 is none", "Яркость кольца, 0 — без него"}, 0.25f};
    Option<float> ringNights{this, "ring_nights", 45, 0, 100,
                             {"In how many of 100 nights there is a ring", "В скольких ночах из 100 есть кольцо"}, 5};

    void Tick(const Frame& frame) override {
        const sky::State sky = sky::Look();
        if (!sky.known) return;
        const int32_t id = unity::InstanceId(sky.moon);
        if (id != moonId_) {  // another world
            Reset();
            moonId_ = id;
            data_.Set(hdrp::LightData(sky.moon));
        }
        if (frame.unseen && !picture_) Make(frame.now);
        if (sky.moonHeight < -4) night_ = dice_.Next();  // below the horizon the next night is chosen
        Dye(sky);

        const bool open = frame.inOutsideWorld && !frame.inCave && !frame.underwater;
        const float height = SmoothStep(InverseLerp(4, 16, sky.moonHeight));
        const float dark = SmoothStep(InverseLerp(-5, -10, sky.sunHeight));
        const float veil = 1 - SmoothStep(InverseLerp(0.1f, 0.3f, sky.storm));
        const float wanted = night_ * 100 < ringNights && ring > 0 ? height * dark * veil : 0;
        shown_ = MoveTowards(shown_, wanted, frame.gameDt / kRingComes);
        if (shown_ <= 0 || !open || (!picture_ && !Make(frame.now))) return picture_.Hide();
        const float light = kRingLight * ring * SmoothStep(shown_);
        picture_.Show(frame.cameraPos, sky::Facing(sky.toMoon, {1, 0, 0}), {1, 1, 1}, {light, light, light * 1.08f, 1});
        if (!ringTold_) LOGI("moonrise: a ring around the moon, %.0f degrees high", sky.moonHeight);
        ringTold_ = true;
    }

    void Reset() override {
        if (Obj* data = unity::OrNull(data_.Get()); data && dyed_ && Same(DiskTint(data), wrote_)) SetDiskTint(data, base_);
        data_.Reset();
        dyed_ = false;
        picture_.Destroy();
        shown_ = 0;
        moonId_ = 0;
        told_ = ringTold_ = false;
    }

private:
    bool Make(double now) {
        return picture_.Make("sotf-complete moon ring", sky::Rings({{kInner, kOuter}}, {kRingFar}, 96), 256, 4, Ring, now);
    }

    static bool Same(Color a, Color b) { return SameValue(a.r, b.r) && SameValue(a.g, b.g) && SameValue(a.b, b.b); }

    void Dye(const sky::State& sky) {
        Obj* data = unity::OrNull(data_.Get());
        if (!data) return;
        const float low = color * (1 - SmoothStep(InverseLerp(-1, kWhiteFrom, sky.moonHeight)));
        const Color now = DiskTint(data);
        // Somebody else has written: that is the colour to start from.
        if (!dyed_ || !Same(now, wrote_)) base_ = now;
        const Color tint = Lerp({1, 1, 1, 1}, kLow, low);
        const Color wanted{base_.r * tint.r, base_.g * tint.g, base_.b * tint.b, base_.a};
        if (!dyed_ && low <= 0) return;
        if (!Same(now, wanted)) SetDiskTint(data, wanted);
        wrote_ = wanted;
        dyed_ = low > 0;
        if (!told_ && sky.moonHeight > 0 && low > 0.3f) {
            told_ = true;
            LOGI("moonrise: the moon stands %.0f degrees high and has the colour %.2f %.2f %.2f", sky.moonHeight, wanted.r,
                 wanted.g, wanted.b);
        }
    }

    sky::Picture picture_;
    life::Dice dice_;
    ManagedRef data_;
    int32_t moonId_ = 0;
    Color base_{}, wrote_{};
    float night_ = 0.2f;  // of the dice; the first night of a session has a ring
    float shown_ = 0;
    bool dyed_ = false, told_ = false, ringTold_ = false;
};
SC_FEATURE(Moonrise);

}  // namespace
}  // namespace sc
