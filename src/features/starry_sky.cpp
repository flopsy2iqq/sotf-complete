// The Milky Way.
//
// The game's night has a few hundred stars on a plain dark sky. The sky of the
// High Definition Render Pipeline can show a picture of space behind the air,
// with everything the air does to it: it fades towards the horizon, in the
// moonlight and at dawn, and clouds pass in front. The game leaves that empty.
// The picture is drawn by a formula (star_map.h), so none is shipped with the
// mod, and it turns once a day around a pole in the north.
//
// It is only something to look at. What the ground gets from the sky at night
// is a five-hundredth of its light, so the nights stay as dark as they are.
#include "feature.h"
#include "hdrp.h"
#include "star_map.h"

#include <future>

namespace sc {
namespace {

SC_BINDINGS("starry_sky");
SC_CLASS(PhysicalSky, "UnityEngine.Rendering.HighDefinition", "PhysicallyBasedSky");
SC_FIELD(SpacePicture, PhysicalSky, "UnityEngine.Rendering.CubemapParameter spaceEmissionTexture", Obj*);
SC_FIELD(SpaceStrength, PhysicalSky, "UnityEngine.Rendering.MinFloatParameter spaceEmissionMultiplier", Obj*);
SC_FIELD(SpaceTurn, PhysicalSky, "UnityEngine.Rendering.Vector3Parameter spaceRotation", Obj*);
SC_CLASS(Cubemap, "UnityEngine", "Cubemap");
SC_METHOD(CubemapCtor, Cubemap, "System.Void .ctor(System.Int32, UnityEngine.TextureFormat, System.Boolean)",
          void(Obj*, int32_t, int32_t, bool));
SC_METHOD(SetFace, Cubemap,
          "System.Boolean SetPixelDataImpl(System.IntPtr, System.Int32, System.Int32, System.Int32, System.Int32, "
          "System.Int32)",
          bool(Obj*, const void*, int32_t, int32_t, int32_t, int32_t, int32_t));
SC_METHOD(ApplyFaces, Cubemap, "System.Void ApplyImpl(System.Boolean, System.Boolean)", void(Obj*, bool, bool));
SC_ENUM(kSharedExponent, "UnityEngine.TextureFormat.RGB9e5Float", 22);

constexpr float kPriority = 90;     // the game has no volume with a sky of its own above it
constexpr float kPoleTilt = 38;     // degrees from the zenith
constexpr float kBrightness = 45;   // of the brightest place of the band, seen in the game beside its moon

class StarrySky final : public Feature {
public:
    StarrySky()
        : Feature({.id = "starry_sky",
                   .section = "light",
                   .title = {"Milky Way", "Млечный Путь"},
                   .help = {"A clear night shows thousands of stars and the Milky Way. The ground stays as dark as it is.",
                            "В ясную ночь видны тысячи звёзд и Млечный Путь. На земле так же темно, как и было."},
                   .inMenu = true,
                   .bindings = &sc_bindings,
                   .needs = {hdrp::Ready}}) {}

    Option<float> brightness{this, "brightness", 1, 0.1f, 5, {"Brightness of the stars", "Яркость звёзд"}, 0.1f};

    void Tick(const Frame& frame) override {
        if (!frame.InWorld()) {
            // The picture stays for the next world, what shows it does not.
            if (strength_) Hide();
            // Handing it over is one frame of 9 ms. While a world loads nobody sees that.
            if (frame.unseen && !picture_.Get()) Draw(frame);
            return;
        }
        if (!picture_.Get() && !Draw(frame)) return;
        const bool shown = (frame.hour > 17.5f || frame.hour < 8);
        if (!shown) {
            if (volume_) volume_.SetWeight(0);
            return;
        }
        if (!volume_ && !Create(frame)) return;
        volume_.SetWeight(1);
        hdrp::Override(strength_.Get(), kBrightness * brightness);
        hdrp::Override(turn_.Get(), Vec3{kPoleTilt, 0, frame.hour * 15});
    }

    void Reset() override {
        Hide();
        for (auto* made : {&picture_, &coming_}) {
            if (Obj* p = unity::OrNull(made->Get())) unity::Destroy(p);
            made->Reset();
        }
        faces_ = 0;
    }

private:
    void Hide() {
        volume_.Destroy();
        strength_.Reset();
        turn_.Reset();
        retry_ = 0;
    }
    // Where the parameter keeps its texture: hdrp::Override is for values.
    static Obj** PlaceIn(Obj* parameter) {
        const Il2CppApi& api = Il2CppApi::Get();
        FieldInfo field;
        std::string why;
        if (!api.FindField(api.ClassOf(parameter), "m_Value", "UnityEngine.Texture", false, &field, &why))
            throw std::runtime_error(why);
        if (field.offset < static_cast<int>(sizeof(void*) * 2)) throw std::runtime_error("the texture has no place");
        return reinterpret_cast<Obj**>(reinterpret_cast<uint8_t*>(parameter) + field.offset);
    }

    // One step per frame: wait for the numbers, make the texture, one face each.
    bool Draw(const Frame& frame) {
        if (pixels_.empty()) {
            if (!work_.valid()) {
                size_ = frame.tier == Tier::kLow ? 512 : 1024;
                work_ = std::async(std::launch::async, [size = size_] {
                    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
                    return starmap::Make(size);
                });
            }
            if (work_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return false;
            pixels_ = work_.get();
        }
        if (!coming_.Get()) {
            coming_.Set(Il2CppApi::Get().NewObject(Cubemap.Get()));
            CubemapCtor(coming_.Get(), size_, kSharedExponent, false);
            unity::Keep(coming_.Get());
            faces_ = 0;
            return false;
        }
        const size_t face = static_cast<size_t>(size_) * static_cast<size_t>(size_);
        if (faces_ < 6) {
            if (!SetFace(coming_.Get(), pixels_.data() + face * static_cast<size_t>(faces_), 0, faces_, 4,
                         static_cast<int32_t>(face), 0))
                throw std::runtime_error("the game does not take the picture of the sky");
            ++faces_;
            return false;
        }
        ApplyFaces(coming_.Get(), false, true);  // on the graphics card only from now on
        picture_.Set(coming_.Get());
        coming_.Reset();
        std::vector<uint32_t>().swap(pixels_);  // 25 MB; made again for the next world
        LOGI("starry_sky: %zu stars in a picture of 6 x %d x %d", starmap::kStars, size_, size_);
        return true;
    }

    bool Create(const Frame& frame) {
        if (frame.now < retry_) return false;
        retry_ = frame.now + 5;
        if (!volume_.Create("sotf-complete stars", kPriority, frame.camera)) return false;
        Obj* sky = volume_.Add(PhysicalSky);
        Obj* picture = SpacePicture.Get(sky);
        Il2CppApi::Get().WriteReference(picture, PlaceIn(picture), picture_.Get());
        *hdrp::detail::OverrideState(picture) = true;
        strength_.Set(SpaceStrength.Get(sky));
        turn_.Set(SpaceTurn.Get(sky));
        return true;
    }

    std::future<std::vector<uint32_t>> work_;
    std::vector<uint32_t> pixels_;
    int32_t size_ = 1024, faces_ = 0;
    ManagedRef picture_, coming_, strength_, turn_;
    hdrp::OwnVolume volume_;
    double retry_ = 0;
};
SC_FEATURE(StarrySky);

}  // namespace
}  // namespace sc
