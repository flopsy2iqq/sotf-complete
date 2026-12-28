// The shadows of clouds wander over the land.
//
// With the clouds of the menu on HIGH the pipeline lays the shadows of the thick
// clouds on the ground. On LOW, which many players use because the thick clouds
// are expensive, the sun shines through all of them and the land lies in the same
// light for hours. The makers of the game had an effect for this, a picture in
// front of the sun, and left it switched off in the scene.
//
// This is the same idea, for the price of one more look into a picture: a cookie
// on the light of the sun, 1500 m wide, that repeats. The pattern is painted once.
// It moves because the light moves: a sun has no place, only a direction, so its
// position does nothing but say where the cookie lies. The trees, the mist and the
// grass get the shadow like any other shadow of the sun.
//
// It only ever takes light away, and only from a sun that stands above the
// horizon: at night there is no cookie. Before a storm the sky closes
// (storm_light), and a closed sky has no single shadows.
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <vector>

#include "feature.h"
#include "hdrp.h"
#include "light_look.h"

namespace sc {
namespace {

SC_BINDINGS("cloud_shadows");
SC_CLASS(CloudManager, "Sons.Atmosphere", "CloudManager");
SC_FIELD(CloudInstance, CloudManager, "static Sons.Atmosphere.CloudManager _instance", Obj*);
SC_FIELD(CloudSun, CloudManager, "UnityEngine.Light _sunLight", Obj*);
SC_FIELD(StormFactor, CloudManager, "System.Single _currentCloudStormFactor", float);
SC_CLASS(Environment, "UnityEngine.Rendering.HighDefinition", "VisualEnvironment");
SC_FIELD(CloudKind, Environment, "UnityEngine.Rendering.NoInterpIntParameter cloudType", Obj*);
SC_ENUM(kFlatClouds, "UnityEngine.Rendering.HighDefinition.CloudType.CloudLayer", 1);
SC_CLASS(CloudLayer, "UnityEngine.Rendering.HighDefinition", "CloudLayer");
SC_FIELD(LayerCount, CloudLayer,
         "UnityEngine.Rendering.VolumeParameter<UnityEngine.Rendering.HighDefinition.CloudMapMode> layers", Obj*);
SC_ENUM(kTwoLayers, "UnityEngine.Rendering.HighDefinition.CloudMapMode.Double", 1);
SC_FIELD(LayerA, CloudLayer, "UnityEngine.Rendering.HighDefinition.CloudLayer.CloudMap layerA", Obj*);
SC_FIELD(LayerB, CloudLayer, "UnityEngine.Rendering.HighDefinition.CloudLayer.CloudMap layerB", Obj*);
SC_CLASS(CloudMap, "UnityEngine.Rendering.HighDefinition", "CloudLayer.CloudMap");
SC_FIELD(ShareR, CloudMap, "UnityEngine.Rendering.ClampedFloatParameter opacityR", Obj*);
SC_FIELD(Rotation, CloudMap, "UnityEngine.Rendering.ClampedFloatParameter rotation", Obj*);
SC_FIELD(CloudExposure, CloudMap, "UnityEngine.Rendering.FloatParameter exposure", Obj*);
SC_FIELD(Lighting, CloudMap, "UnityEngine.Rendering.BoolParameter lighting", Obj*);
SC_FIELD(ShadeSteps, CloudMap, "UnityEngine.Rendering.ClampedIntParameter steps", Obj*);

SC_CLASS(Light, "UnityEngine", "Light");
SC_METHOD(CookieOf, Light, "UnityEngine.Texture get_cookie()", Obj*(Obj*));
SC_METHOD(SetPlainCookie, Light, "System.Void set_cookie(UnityEngine.Texture)", void(Obj*, Obj*));
SC_CLASS(HdLight, "UnityEngine.Rendering.HighDefinition", "HDAdditionalLightData");
SC_METHOD(Width, HdLight, "System.Single get_shapeWidth()", float(Obj*));
SC_METHOD(SetWidth, HdLight, "System.Void set_shapeWidth(System.Single)", void(Obj*, float));
SC_METHOD(Height, HdLight, "System.Single get_shapeHeight()", float(Obj*));
SC_METHOD(SetHeight, HdLight, "System.Void set_shapeHeight(System.Single)", void(Obj*, float));
SC_CLASS(Transform, "UnityEngine", "Transform");
SC_METHOD(LocalPosition, Transform, "UnityEngine.Vector3 get_localPosition()", Vec3(Obj*));
SC_METHOD(SetLocalPosition, Transform, "System.Void set_localPosition(UnityEngine.Vector3)", void(Obj*, Vec3));

SC_CLASS(Texture2D, "UnityEngine", "Texture2D");
SC_METHOD(TextureCtor, Texture2D,
          "System.Void .ctor(System.Int32, System.Int32, UnityEngine.TextureFormat, System.Boolean, System.Boolean)",
          void(Obj*, int32_t, int32_t, int32_t, bool, bool));
SC_METHOD(SetPixels, Texture2D,
          "System.Boolean SetPixelDataImpl(System.IntPtr, System.Int32, System.Int32, System.Int32, System.Int32)",
          bool(Obj*, const void*, int32_t, int32_t, int32_t, int32_t));
SC_METHOD(TextureApply, Texture2D, "System.Void Apply(System.Boolean, System.Boolean)", void(Obj*, bool, bool));
SC_CLASS(Texture, "UnityEngine", "Texture");
SC_METHOD(TextureWrap, Texture, "System.Void set_wrapMode(UnityEngine.TextureWrapMode)", void(Obj*, int32_t));
SC_ENUM(kRgba32, "UnityEngine.TextureFormat.RGBA32", 4);
SC_ENUM(kRepeat, "UnityEngine.TextureWrapMode.Repeat", 0);

constexpr int kPicture = 256;
constexpr float kTile = 1500;  // metres until the pattern repeats
constexpr int kSteps = 16;     // of strength: each one is a new picture for the graphics card

float Corner(int x, int y, uint32_t salt) {
    uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u + salt * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>((h ^ (h >> 16)) >> 8) / 16777216.0f;
}
// Noise that fits together at the edges: `cells` of it on the tile. x and y in 0..1.
float Noise(float x, float y, int cells, uint32_t salt) {
    x *= static_cast<float>(cells), y *= static_cast<float>(cells);
    const int ix = static_cast<int>(x), iy = static_cast<int>(y);
    const float u = SmoothStep(x - static_cast<float>(ix)), v = SmoothStep(y - static_cast<float>(iy));
    const auto at = [&](int dx, int dy) { return Corner((ix + dx) % cells, (iy + dy) % cells, salt); };
    return Lerp(Lerp(at(0, 0), at(1, 0), u), Lerp(at(0, 1), at(1, 1), u), v);
}
// How much cloud is above a point of the tile, 0..1. About a quarter of the land
// lies in shadow, in patches of 100 to 300 metres with soft edges.
float Cloud(float x, float y) {
    const float n = 0.55f * Noise(x, y, 6, 1) + 0.3f * Noise(x, y, 13, 2) + 0.15f * Noise(x, y, 29, 3);
    return SmoothStep(InverseLerp(0.47f, 0.69f, n));
}

// More of the clouds that throw those shadows. The game draws one layer of flat
// clouds, which covers a tenth of the sky, and has a second one set up that is
// never switched on. This switches it on, turned by a third of the horizon and in
// the light of the sun like the first.
class SecondLayer {
public:
    void Set(const Frame& frame, const light::GameLook& look, float share) {
        // In steps: every one makes the pipeline draw the map of the sky again.
        const int step = static_cast<int>(share * 40 + 0.5f);
        if (step == shown_) return;
        if (step == 0) {
            Destroy();
            return;
        }
        if (!volume_) {
            if (frame.now < retry_) return;
            retry_ = frame.now + 5;
            if (!volume_.Create("sotf-complete clouds", 0.55f, frame.camera)) return;
            Obj* layer = volume_.Add(CloudLayer);
            Obj* map = layer ? LayerB.Get(layer) : nullptr;
            if (!map) {
                volume_.Destroy();
                return;
            }
            struct {
                Obj* Get(Obj* layer) const {
                    Obj* a = LayerA.Get(layer);
                    return a ? CloudExposure.Get(a) : nullptr;
                }
            } ofLayerA;
            hdrp::Override(Rotation.Get(map), 131.0f);
            hdrp::Override(CloudExposure.Get(map), look.Below(0.55f, CloudLayer, ofLayerA, 0.0f));
            hdrp::Override(Lighting.Get(map), true);
            hdrp::Override(ShadeSteps.Get(map), int32_t{6});
            layer_.Set(layer);
        }
        Obj* layer = layer_.Get();
        hdrp::Override(LayerCount.Get(layer), int32_t{kTwoLayers});
        // The share fades, not the volume: without a value of its own this layer
        // covers the sky as thickly as it can.
        hdrp::Override(ShareR.Get(LayerB.Get(layer)), static_cast<float>(step) / 40);
        volume_.SetWeight(1);
        shown_ = step;
    }
    void Destroy() {
        volume_.Destroy();
        layer_.Reset();
        shown_ = 0;
        retry_ = 0;
    }

private:
    hdrp::OwnVolume volume_;
    ManagedRef layer_;
    int shown_ = 0;
    double retry_ = 0;
};

class CloudShadows final : public Feature {
public:
    CloudShadows()
        : Feature({.id = "cloud_shadows",
                   .section = "light",
                   .title = {"Shadows of clouds", "Тени облаков"},
                   .help = {"On a bright day there are more clouds, and their shadows wander over forest and mountains. "
                            "For the clouds setting LOW; on HIGH the game has that.",
                            "В ясный день облаков больше, и по лесу и горам ползут их тени. Для облаков на LOW: на HIGH "
                            "это в игре есть."},
                   .bindings = &sc_bindings,
                   .needs = {hdrp::Ready, light::LookReady}}) {}

    Option<float> strength{this, "strength", 0.75f, 0.1f, 0.9f,
                           {"How much of the sun a cloud takes", "Сколько солнца забирает облако"}, 0.05f};
    Option<float> more{this, "more_clouds", 0.7f, 0, 1,
                       {"More clouds in the sky", "Больше облаков в небе"}, 0.05f};
    Option<float> speed{this, "speed", 1, 0, 4, {"How fast they move", "Как быстро они движутся"}, 0.1f};

    void Tick(const Frame& frame) override {
        if (density_.size() < kPicture * kPicture) {
            Paint();
            return;
        }
        Obj* clouds = unity::OrNull(CloudInstance.Get());
        Obj* sun = clouds ? unity::OrNull(CloudSun.Get(clouds)) : nullptr;
        const int32_t id = sun ? unity::InstanceId(sun) : 0;
        if (id != sunId_) {  // another world
            PutBack();
            sunId_ = id;
            if (sun) {
                sun_.Set(sun);
                data_.Set(hdrp::LightData(sun));
                transform_.Set(unity::TransformOf(sun));
            }
        }
        if (!sun || !unity::Alive(data_.Get())) return;
        if (frame.now >= askAt_) {
            askAt_ = frame.now + 0.5;
            wanted_ = Wanted(frame, StormFactor.Get(clouds));
        }
        // Slowly: a leap of the light would be seen.
        now_ = MoveTowards(now_, wanted_, frame.dt / 6);
        sky_.Set(frame, look_, more * Clamp01(now_ / strength));
        const int step = static_cast<int>(now_ * kSteps + 0.5f);
        if (step == 0) {
            if (on_) PutBack(true);
            return;
        }
        Obj* cookie = CookieOf(sun);
        if (cookie && (!picture_.Get() || cookie != picture_.Get())) {
            if (!toldTaken_) {
                toldTaken_ = true;
                LOGW("cloud_shadows: somebody else has put a picture in front of the sun, so that one stays");
            }
            if (on_) PutBack(true);
            return;
        }
        if (step != shown_ && frame.now >= pictureAt_) {
            pictureAt_ = frame.now + 0.3;
            if (!Upload(static_cast<float>(step) / kSteps)) return;
            shown_ = step;
        }
        if (!on_ || !cookie) Begin(sun);
        Move(frame);
    }

    void Reset() override {
        PutBack();
        sky_.Destroy();
        if (Obj* p = unity::OrNull(picture_.Get())) unity::Destroy(p);
        picture_.Reset();
        look_.Reset();
        now_ = wanted_ = 0;
        shown_ = 0;
        askAt_ = pictureAt_ = 0;
    }

private:
    // How strong, 0..1.
    float Wanted(const Frame& frame, float storm) {
        look_.Update(frame.now);
        const bool flat = look_.Below(50, Environment, CloudKind, int32_t{0}) == kFlatClouds;
        if (!flat && !toldHigh_) {
            toldHigh_ = true;
            LOGI("cloud_shadows: the clouds are not on LOW, so the game casts their shadows itself");
        }
        if (!flat || frame.night || frame.inCave) return 0;
        const float height = light::Elevation(sun_.Get());
        return strength * SmoothStep(InverseLerp(3, 14, height)) * (1 - SmoothStep(InverseLerp(0.08f, 0.35f, storm)));
    }

    // Two rows a frame: the noise of the whole picture takes milliseconds.
    void Paint() {
        for (int rows = 0; rows < 2; ++rows) {
            const float y = static_cast<float>(density_.size() / kPicture) / kPicture;
            for (int x = 0; x < kPicture; ++x)
                density_.push_back(static_cast<uint8_t>(Cloud(static_cast<float>(x) / kPicture, y) * 255 + 0.5f));
        }
    }

    bool Upload(float darkest) {
        struct Pixel {
            uint8_t r, g, b, a;
        };
        std::vector<Pixel> pixels(density_.size());
        for (size_t i = 0; i < density_.size(); ++i) {
            const auto v = static_cast<uint8_t>(255 - static_cast<float>(density_[i]) * darkest + 0.5f);
            pixels[i] = {v, v, v, v};
        }
        Obj* picture = unity::OrNull(picture_.Get());
        if (!picture) {
            picture = Il2CppApi::Get().NewObject(Texture2D.Get());
            picture_.Set(picture);
            TextureCtor(picture, kPicture, kPicture, kRgba32, false, true);
            unity::Keep(picture);
            TextureWrap(picture, kRepeat);
        }
        if (!SetPixels(picture, pixels.data(), 0, sizeof(Pixel), kPicture * kPicture, 0))
            throw std::runtime_error("the game does not take the picture of the clouds");
        TextureApply(picture, false, false);
        return true;
    }

    void Begin(Obj* sun) {
        Obj* data = data_.Get();
        if (!on_) {
            home_ = LocalPosition(transform_.Get());
            width_ = Width(data), height_ = Height(data);
        }
        SetWidth(data, kTile);
        SetHeight(data, kTile);
        SetPlainCookie(sun, picture_.Get());
        on_ = true;
        if (!told_) {
            told_ = true;
            LOGI("cloud_shadows: the shadows of clouds are on the land, a cloud takes %.0f %% of the sun",
                 100 * static_cast<float>(strength));
        }
    }

    // Puts the light where the cookie has to begin, so that the pattern stays on
    // the land when the camera moves, and when the sun turns.
    void Move(const Frame& frame) {
        Obj* transform = transform_.Get();
        const Quat turn = unity::Rotation(transform);
        const Vec3 right = Right(turn), up = Up(turn);
        const Vec3 wind = Vec3{0.83f, 0, 0.56f} * (speed * (6 + 8 * Clamp01(frame.wind)) * frame.gameDt);
        const Vec3 way = (placed_ ? frame.cameraPos - camera_ : Vec3{}) - wind;
        placed_ = true;
        camera_ = frame.cameraPos;
        u_ = std::remainder(u_ + Dot(way, right), kTile);
        v_ = std::remainder(v_ + Dot(way, up), kTile);
        unity::SetPosition(transform, frame.cameraPos - right * u_ - up * v_);
    }

    void PutBack(bool sameSun = false) {
        Obj* sun = sun_.Get();
        Obj* data = data_.Get();
        Obj* transform = transform_.Get();
        if (on_ && unity::Alive(sun) && unity::Alive(data) && unity::Alive(transform)) {
            if (Obj* p = picture_.Get(); p && CookieOf(sun) == p) SetPlainCookie(sun, nullptr);
            if (Width(data) == kTile) SetWidth(data, width_);
            if (Height(data) == kTile) SetHeight(data, height_);
            SetLocalPosition(transform, home_);
        }
        on_ = false;
        if (sameSun) return;
        sun_.Reset(), data_.Reset(), transform_.Reset();
        sunId_ = 0;
        placed_ = false;
    }

    light::GameLook look_;
    SecondLayer sky_;
    ManagedRef sun_, data_, transform_, picture_;
    int32_t sunId_ = 0;
    std::vector<uint8_t> density_;  // of the tile; stays for the next world
    bool on_ = false, placed_ = false;
    float now_ = 0, wanted_ = 0;
    int shown_ = 0;       // the step of strength that is painted
    Vec3 home_{}, camera_{};
    float width_ = 0, height_ = 0;
    float u_ = 0, v_ = 0;  // where the camera is on the tile, in metres
    double askAt_ = 0, pictureAt_ = 0;
    bool told_ = false, toldHigh_ = false, toldTaken_ = false;
};
SC_FEATURE(CloudShadows);

}  // namespace
}  // namespace sc
