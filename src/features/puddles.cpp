// Puddles.
//
// The game makes the ground darker and shinier when it rains, but no water
// stands anywhere: its terrain shader knows puddles, and the game was built
// without them. So the mod lays its own, with the decals of the render pipeline
// and the material the game uses in its bunkers. Rain fills them, they mirror
// the sky and the trees, and they dry up when it is over.
//
// A puddle belongs to a place: the island is divided into cells, and a number
// made of the cell says whether water collects there, how much and in what
// shape. So the same puddles come back with every rain. They need flat ground
// that is no higher than what is around it, under the open sky.
#include "feature.h"
#include "log.h"
#include "unity.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <future>
#include <vector>

namespace sc {
namespace {

SC_BINDINGS("puddles");
SC_CLASS(Terrain, "UnityEngine", "Terrain");
SC_METHOD(ActiveTerrain, Terrain, "static UnityEngine.Terrain get_activeTerrain()", Obj*());
SC_METHOD(SampleHeight, Terrain, "System.Single SampleHeight(UnityEngine.Vector3)", float(Obj*, Vec3));
SC_METHOD(TerrainPosition, Terrain, "UnityEngine.Vector3 GetPosition()", Vec3(Obj*));
SC_CLASS(WaterUtilities, "Sons.Physics", "WaterUtilities");
SC_METHOD(IsPointInWaterZone, WaterUtilities,
          "static System.Boolean IsPointInWaterZone(UnityEngine.Vector3, System.Single, System.Boolean)",
          bool(Vec3, float, bool));

SC_CLASS(Projector, "UnityEngine.Rendering.HighDefinition", "DecalProjector");
SC_METHOD(SetMaterial, Projector, "System.Void set_material(UnityEngine.Material)", void(Obj*, Obj*));
SC_METHOD(SetSize, Projector, "System.Void set_size(UnityEngine.Vector3)", void(Obj*, Vec3));
SC_METHOD(SetPivot, Projector, "System.Void set_pivot(UnityEngine.Vector3)", void(Obj*, Vec3));
SC_METHOD(SetFade, Projector, "System.Void set_fadeFactor(System.Single)", void(Obj*, float));
SC_METHOD(SetDrawDistance, Projector, "System.Void set_drawDistance(System.Single)", void(Obj*, float));

SC_CLASS(Material, "UnityEngine", "Material");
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
SC_ENUM(kClamp, "UnityEngine.TextureWrapMode.Clamp", 1);

constexpr const char* kGamesPuddle = "PuddleA";
constexpr int kPicture = 256, kShapes = 3;
constexpr float kCell = 5.5f;    // metres
constexpr float kDepth = 0.5f;   // how far above and below the ground the decal reaches, together
constexpr float kFill = 50;      // seconds of heavy rain until they are full
constexpr float kDry = 300;      // seconds until the last one is gone

uint32_t Hash(int32_t x, int32_t z, uint32_t salt) {
    uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(z) * 668265263u + salt * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
float Unit(uint32_t h) { return static_cast<float>(h >> 8) / 16777216.0f; }

float Noise(float x, float y, uint32_t salt) {
    const float fx = std::floor(x), fy = std::floor(y);
    const int32_t ix = static_cast<int32_t>(fx), iy = static_cast<int32_t>(fy);
    const float u = SmoothStep(x - fx), v = SmoothStep(y - fy);
    const auto at = [&](int32_t dx, int32_t dy) { return Unit(Hash(ix + dx, iy + dy, salt)); };
    return Lerp(Lerp(at(0, 0), at(1, 0), u), Lerp(at(0, 1), at(1, 1), u), v);
}

// How deep the water is at a point of the picture, x and y in -1..1: above 0
// there is some. The shore winds in and out, and a few islands stick out.
float Depth(float x, float y, uint32_t shape) {
    const float middle = std::sqrt(x * x + y * y);
    const float winding = Noise(x * 2.1f + 9, y * 2.1f + 5, shape) * 0.62f + Noise(x * 5.3f, y * 5.3f, shape + 7) * 0.26f +
                          Noise(x * 13, y * 13, shape + 13) * 0.12f;
    return (0.36f + 0.62f * winding) - middle;
}

struct Pixel {
    uint8_t r, g, b, a;
};
using Pixels = std::vector<Pixel>;
uint8_t Byte(float v) { return static_cast<uint8_t>(Clamp01(v) * 255 + 0.5f); }

// Two pictures for each shape. First the wet earth, which reaches further than
// the water. Then the water as a mask map: red is metal, green the shade of
// small things, blue how much the decal counts, alpha how smooth it is.
std::vector<Pixels> Paint() {
    std::vector<Pixels> out;
    for (uint32_t shape = 0; shape < kShapes; ++shape) {
        Pixels earth(kPicture * kPicture), water(kPicture * kPicture);
        for (int y = 0; y < kPicture; ++y)
            for (int x = 0; x < kPicture; ++x) {
                const auto at = [](int i) { return (static_cast<float>(i) + 0.5f) * (2.0f / kPicture) - 1; };
                const float deep = Depth(at(x), at(y), shape * 31 + 3);
                const float rim = SmoothStep(InverseLerp(0.98f, 0.85f, std::max(std::fabs(at(x)), std::fabs(at(y)))));
                const size_t i = static_cast<size_t>(y * kPicture + x);
                earth[i] = {255, 255, 255, Byte(rim * (0.55f * InverseLerp(-0.16f, 0.02f, deep) +
                                                       0.45f * InverseLerp(0, 0.12f, deep)))};
                water[i] = {0, 255, Byte(rim * SmoothStep(InverseLerp(-0.02f, 0.05f, deep))), 250};
            }
        out.push_back(std::move(earth));
        out.push_back(std::move(water));
    }
    return out;
}

class Puddles final : public Feature {
public:
    Puddles()
        : Feature({.id = "puddles",
                   .section = "world",
                   .title = {"Puddles", "Лужи"},
                   .help = {"Rain leaves puddles on flat ground. They mirror the sky and the trees, and dry up afterwards.",
                            "Дождь оставляет на ровной земле лужи. В них отражаются небо и деревья, потом они высыхают."},
                   .interval = 0.05f,
                   .bindings = &sc_bindings}) {}

    Option<float> amount{this, "amount", 1, 0.2f, 1.6f, {"How many and how large", "Сколько их и какой величины"}, 0.1f};

    bool Resolve(std::string*) override {
        for (size_t i = 0; i < ids_.size(); ++i) ids_[i] = unity::PropertyId(kNames[i]);
        solid_ = unity::LayerMaskOf({"Default", "BasicCollider", "Prop"});
        return true;
    }

    void Tick(const Frame& frame) override {
        level_ = Water(frame);
        started_ = true;
        // Material and pictures take several long ticks: behind the black screen,
        // not when it begins to rain.
        if (!ready_ && frame.unseen) Prepare(frame);
        if (level_ <= 0.01f || !frame.inOutsideWorld || frame.inCave) {
            if (!laid_.empty()) Clear();
            return;
        }
        if (!ready_ && !Prepare(frame)) return;
        Obj* terrain = ActiveTerrain();
        if (!terrain) return;
        const float base = TerrainPosition(terrain).y;
        const Vec3 at = frame.playerPos;
        const float reach = ByTier(frame.tier, 20.0f, 30.0f, 38.0f, 46.0f);
        for (int i = 0; i < 2; ++i) Visit(terrain, base, at, reach, frame);

        for (size_t i = laid_.size(); i-- > 0;) {
            Laid& p = laid_[i];
            const float away = std::hypot(p.at.x - at.x, p.at.z - at.z);
            const bool gone = away > reach + 6 || p.leaves;
            const float shown = MoveTowards(p.shown, gone ? 0.0f : 1.0f, frame.dt / 1.5f);
            if (gone && shown <= 0) {
                p.object.Destroy();
                laid_.erase(laid_.begin() + static_cast<ptrdiff_t>(i));
                continue;
            }
            // A small one is there later and gone earlier than a large one.
            const float full = Clamp01((level_ - p.late * 0.45f) / 0.4f);
            const float fade = shown * SmoothStep(full);
            if (std::fabs(fade - p.fade) > 0.004f || (fade == 0) != (p.fade == 0)) {
                p.fade = fade;
                SetFade(p.projector.Get(), fade);
            }
            if (std::fabs(level_ - p.level) > 0.02f) {
                p.level = level_;
                const float size = p.size * (0.7f + 0.3f * full);
                SetSize(p.projector.Get(), Vec3{size, size * p.narrow, kDepth});
            }
            p.shown = shown;
        }
    }

    void Reset() override {
        Clear();
        for (ManagedRef& m : made_) Drop(m);
        for (ManagedRef& t : pictures_) Drop(t);
        games_.Reset();
        painted_.clear();
        ready_ = false;
        shape_ = 0;
        started_ = false;
        level_ = 0;
        retry_ = 0;
        next_ = 0;
    }

private:
    static constexpr std::array<const char*, 3> kNames{"_BaseColorMap", "_MaskMap", "_BaseColor"};
    struct Laid {
        unity::OwnObject object;
        ManagedRef projector;
        Vec3 at{};
        int32_t x = 0, z = 0;  // its cell
        float size = 0, narrow = 1, late = 0;
        float shown = 0, fade = -1, level = -1;
        bool leaves = false;
    };

    static void Drop(ManagedRef& r) {
        if (Obj* o = unity::OrNull(r.Get())) unity::Destroy(o);
        r.Reset();
    }
    void Clear() {
        for (Laid& p : laid_) p.object.Destroy();
        laid_.clear();
    }

    // The game counts how wet the world is; standing water comes after that and
    // stays longer. Where the player arrives, it has been there for a while.
    float Water(const Frame& f) {
        if (f.season == Season::kWinter || f.snowing) return MoveTowards(level_, 0, f.dt / 20);
        const float wet = SmoothStep(InverseLerp(0.35f, 0.85f, f.wetness));
        if (!started_) return wet;
        if (f.rain != Rain::kNone) return std::max(level_, MoveTowards(level_, wet, f.dt / kFill));
        return MoveTowards(level_, std::min(level_, wet * 0.5f), f.dt / kDry);
    }

    // Looks at one more cell around the player.
    void Visit(Obj* terrain, float base, Vec3 player, float reach, const Frame& frame) {
        const int32_t half = static_cast<int32_t>(reach / kCell) + 1, side = 2 * half + 1;
        const int32_t n = next_++ % (side * side);
        const int32_t x = static_cast<int32_t>(std::floor(player.x / kCell)) + n % side - half;
        const int32_t z = static_cast<int32_t>(std::floor(player.z / kCell)) + n / side - half;
        const auto known = std::find_if(laid_.begin(), laid_.end(), [&](const Laid& p) { return p.x == x && p.z == z; });
        Laid p;
        const bool good = Collects(terrain, base, x, z, &p);
        if (known != laid_.end()) {
            known->leaves = !good;  // somebody has built over it
            return;
        }
        if (!good || std::hypot(p.at.x - player.x, p.at.z - player.z) > reach) return;
        const size_t most = ByTier<size_t>(frame.tier, 10, 26, 48, 70);
        if (laid_.size() >= most) return;
        Obj* object = p.object.Create("sotf-complete puddle");
        Obj* projector = unity::AddComponent(object, Projector);
        p.projector.Set(projector);
        // A decal looks along its z axis: straight down, turned by any angle.
        const float turn = Unit(Hash(x, z, 5)) * 3.14159f;
        const float s = std::sin(turn / 2), c = std::cos(turn / 2), r = 0.70710678f;
        unity::SetPose(p.object.Transform(), p.at, Quat{c * r, s * r, -s * r, c * r});
        SetMaterial(projector, made_[Hash(x, z, 6) % kShapes].Get());
        SetPivot(projector, Vec3{0, 0, 0});
        SetDrawDistance(projector, 90);
        SetFade(projector, 0);
        p.fade = 0;
        LOGD("puddles: %.1f m at %.1f %.2f %.1f", p.size, p.at.x, p.at.y, p.at.z);
        laid_.push_back(std::move(p));
    }

    bool Collects(Obj* terrain, float base, int32_t x, int32_t z, Laid* p) const {
        if (Unit(Hash(x, z, 1)) > 0.62f * amount) return false;
        const auto ground = [&](float dx, float dz) {
            return base + SampleHeight(terrain, Vec3{p->at.x + dx, 0, p->at.z + dz});
        };
        const float roll = Unit(Hash(x, z, 4));
        p->x = x;
        p->z = z;
        p->at = {(static_cast<float>(x) + 0.15f + 0.7f * Unit(Hash(x, z, 2))) * kCell, 0,
                 (static_cast<float>(z) + 0.15f + 0.7f * Unit(Hash(x, z, 3))) * kCell};
        p->size = (1.8f + 4.4f * roll * roll) * std::min(1.0f, 0.6f + 0.4f * amount);
        p->narrow = 0.6f + 0.4f * Unit(Hash(x, z, 8));
        p->late = 1 - roll;
        p->at.y = ground(0, 0);
        const float r = p->size * 0.35f;
        float low = 1e9f, high = -1e9f, sum = 0;
        for (int i = 0; i < 6; ++i) {
            const float angle = static_cast<float>(i) * 1.0471976f;
            const float y = ground(std::cos(angle) * r, std::sin(angle) * r);
            low = std::min(low, y);
            high = std::max(high, y);
            sum += y;
        }
        if (high - low > 0.11f * r * 2 || p->at.y > sum / 6 + 0.03f) return false;  // a slope, or a hump
        if (IsPointInWaterZone(p->at + Vec3{0, 0.1f, 0}, 0.1f, false)) return false;
        return !unity::Raycast(p->at + Vec3{0, 25, 0}, Vec3{0, -1, 0}, 24.8f, solid_);  // a roof, a floor, a rock
    }

    // A step per tick: paint on another thread, find the material, then one
    // shape after the other.
    bool Prepare(const Frame& frame) {
        if (!paint_.valid() && painted_.empty()) paint_ = std::async(std::launch::async, &Paint);
        if (painted_.empty()) {
            if (paint_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return false;
            painted_ = paint_.get();
        }
        if (!games_.Get()) {
            if (frame.now < retry_) return false;
            retry_ = frame.now + (frame.unseen ? 3 : 60);
            games_.Set(unity::FindAsset(Material, kGamesPuddle));
            if (!games_.Get() && frame.unseen) return false;  // the world may not be complete yet
            if (!games_.Get()) throw std::runtime_error(std::string("the game has no material ") + kGamesPuddle);
            shape_ = 0;
            return false;
        }
        const size_t i = shape_++;
        Obj* material = unity::NewMaterial(games_.Get());
        made_[i].Set(material);
        unity::SetTexture(material, ids_[0], Picture(&pictures_[i * 2], painted_[i * 2]));
        unity::SetTexture(material, ids_[1], Picture(&pictures_[i * 2 + 1], painted_[i * 2 + 1]));
        unity::SetColor(material, ids_[2], {0.19f, 0.155f, 0.115f, 0.7f});
        if (shape_ < kShapes) return false;
        ready_ = true;
        std::vector<Pixels>().swap(painted_);
        return true;
    }

    static Obj* Picture(ManagedRef* keep, const Pixels& pixels) {
        keep->Set(Il2CppApi::Get().NewObject(Texture2D.Get()));
        TextureCtor(keep->Get(), kPicture, kPicture, kRgba32, true, true);
        unity::Keep(keep->Get());
        if (!SetPixels(keep->Get(), pixels.data(), 0, 4, static_cast<int32_t>(pixels.size()), 0))
            throw std::runtime_error("the game does not take the picture of a puddle");
        TextureWrap(keep->Get(), kClamp);
        TextureApply(keep->Get(), true, true);
        return keep->Get();
    }

    std::array<int32_t, 3> ids_{};
    int32_t solid_ = 0;
    std::array<ManagedRef, kShapes> made_;
    std::array<ManagedRef, kShapes * 2> pictures_;
    std::future<std::vector<Pixels>> paint_;
    std::vector<Pixels> painted_;
    ManagedRef games_;
    size_t shape_ = 0;
    bool ready_ = false;
    std::vector<Laid> laid_;
    float level_ = 0;
    int32_t next_ = 0;
    double retry_ = 0;
    bool started_ = false;
};
SC_FEATURE(Puddles);

}  // namespace
}  // namespace sc
