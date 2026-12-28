#include "life_fx.h"

namespace sc {

// A module is a C# struct that holds nothing but its particle system.
struct LifeModule {
    Obj* system;
};
struct LifeCurve {
    int32_t mode;
    float multiplier;
    Obj* curveMin;
    Obj* curveMax;
    float min, max;
};
// One particle as the engine keeps it, and what Emit takes: a particle and
// which of its values count; the rest comes from the system's modules.
struct LifeParticle {
    Vec3 position, velocity, animatedVelocity, initialVelocity;
    Vec3 axisOfRotation, rotation, angularVelocity, startSize;
    uint8_t color[4];
    uint32_t seed, parentSeed;
    float lifetime, startLifetime;
    int32_t mesh;
    float emitted0, emitted1;
    uint32_t flags;
};
struct LifeEmitParams {
    LifeParticle particle;
    bool positionSet, velocitySet, axisSet, rotationSet, angularSet, sizeSet, colorSet, seedSet, lifetimeSet, meshSet;
    bool applyShape;
};

SC_VALUE_TYPE(LifeCurve, "UnityEngine.ParticleSystem.MinMaxCurve", 32);
SC_VALUE_TYPE(LifeParticle, "UnityEngine.ParticleSystem.Particle", 0x84);
SC_VALUE_TYPE(LifeEmitParams, "UnityEngine.ParticleSystem.EmitParams", 0x90);

namespace life {
namespace {

SC_BINDINGS("particles and small life");

// ---- Where the game keeps the prefabs of its impact effects
SC_CLASS(Impacts, "Sons.Weapon", "ImpactEffectManager");
SC_FIELD(ImpactsInstance, Impacts, "static Sons.Weapon.ImpactEffectManager _instance", Obj*);
SC_FIELD(ImpactKinds, Impacts, "Sons.Weapon.ImpactEffectManager.ParticleTypeDefinition[] _particleTypeDefinitions",
         Obj*);
SC_CLASS(ImpactKind, "Sons.Weapon", "ImpactEffectManager.ParticleTypeDefinition");
SC_FIELD(ImpactPrefabs, ImpactKind, "UnityEngine.GameObject[] _prefabs", Obj*);

// ---- Particles, beyond what core/particles.h needs
SC_CLASS(ParticleSystem, "UnityEngine", "ParticleSystem");
SC_METHOD(EmitOne, ParticleSystem,
          "System.Void Emit_Injected(UnityEngine.ParticleSystem.EmitParams&, System.Int32)",
          void(Obj*, LifeEmitParams*, int32_t));
SC_METHOD(SetAll, ParticleSystem, "System.Void SetParticles(UnityEngine.ParticleSystem.Particle[], System.Int32)",
          void(Obj*, Obj*, int32_t));
SC_CLASS(ParticleStruct, "UnityEngine", "ParticleSystem.Particle");
SC_CLASS(Renderer, "UnityEngine", "ParticleSystemRenderer");
SC_METHOD(SetVelocityScale, Renderer, "System.Void set_velocityScale(System.Single)", void(Obj*, float));
SC_METHOD(SetLargest, Renderer, "System.Void set_maxParticleSize(System.Single)", void(Obj*, float));
SC_CLASS(AnyRenderer, "UnityEngine", "Renderer");
SC_METHOD(SetLightProbes, AnyRenderer, "System.Void set_lightProbeUsage(UnityEngine.Rendering.LightProbeUsage)",
          void(Obj*, int32_t));
SC_METHOD(SetReceivesShadows, AnyRenderer, "System.Void set_receiveShadows(System.Boolean)", void(Obj*, bool));
SC_METHOD(SetMotionVectors, AnyRenderer,
          "System.Void set_motionVectorGenerationMode(UnityEngine.MotionVectorGenerationMode)", void(Obj*, int32_t));
SC_ENUM(kNoProbes, "UnityEngine.Rendering.LightProbeUsage.Off", 0);
SC_ENUM(kBlendProbes, "UnityEngine.Rendering.LightProbeUsage.BlendProbes", 1);
SC_ENUM(kCameraMotion, "UnityEngine.MotionVectorGenerationMode.Camera", 0);
SC_ENGINE_ICALL(SizeEnabled,
                "static System.Void UnityEngine.ParticleSystem/SizeOverLifetimeModule::set_enabled_Injected("
                "UnityEngine.ParticleSystem.SizeOverLifetimeModule&, System.Boolean)",
                void(void*, bool));
SC_ENGINE_ICALL(SizeCurve,
                "static System.Void UnityEngine.ParticleSystem/SizeOverLifetimeModule::set_size_Injected("
                "UnityEngine.ParticleSystem.SizeOverLifetimeModule&, UnityEngine.ParticleSystem.MinMaxCurve&)",
                void(void*, LifeCurve*));
SC_ENGINE_ICALL(LimitEnabled,
                "static System.Void UnityEngine.ParticleSystem/LimitVelocityOverLifetimeModule::set_enabled_Injected("
                "UnityEngine.ParticleSystem.LimitVelocityOverLifetimeModule&, System.Boolean)",
                void(void*, bool));
SC_ENGINE_ICALL(LimitSpeed,
                "static System.Void UnityEngine.ParticleSystem/LimitVelocityOverLifetimeModule::set_limit_Injected("
                "UnityEngine.ParticleSystem.LimitVelocityOverLifetimeModule&, "
                "UnityEngine.ParticleSystem.MinMaxCurve&)",
                void(void*, LifeCurve*));
SC_ENGINE_ICALL(LimitDampen,
                "static System.Void UnityEngine.ParticleSystem/LimitVelocityOverLifetimeModule::set_dampen_Injected("
                "UnityEngine.ParticleSystem.LimitVelocityOverLifetimeModule&, System.Single)",
                void(void*, float));
SC_ENGINE_ICALL(SetCulling,
                "static System.Void UnityEngine.ParticleSystem/MainModule::set_cullingMode_Injected("
                "UnityEngine.ParticleSystem.MainModule&, System.Int32)",
                void(void*, int32_t));
constexpr int32_t kAlwaysSimulate = 3;  // ParticleSystemCullingMode; the enum is not in the game's C#
SC_ENUM(kConstant, "UnityEngine.ParticleSystemCurveMode.Constant", 0);
SC_ENUM(kCurve, "UnityEngine.ParticleSystemCurveMode.Curve", 1);

SC_CLASS(AnimationCurve, "UnityEngine", "AnimationCurve");
SC_METHOD(LinearCurve, AnimationCurve,
          "static UnityEngine.AnimationCurve Linear(System.Single, System.Single, System.Single, System.Single)",
          Obj*(float, float, float, float));

// ---- Textures
SC_CLASS(Texture2D, "UnityEngine", "Texture2D");
SC_METHOD(TextureCtor, Texture2D,
          "System.Void .ctor(System.Int32, System.Int32, UnityEngine.TextureFormat, System.Boolean, System.Boolean)",
          void(Obj*, int32_t, int32_t, int32_t, bool, bool));
SC_METHOD(TexturePixels, Texture2D, "System.Void SetPixels(UnityEngine.Color[])", void(Obj*, Obj*));
SC_METHOD(TextureApply, Texture2D, "System.Void Apply(System.Boolean, System.Boolean)", void(Obj*, bool, bool));
SC_CLASS(Texture, "UnityEngine", "Texture");
SC_METHOD(TextureWrap, Texture, "System.Void set_wrapMode(UnityEngine.TextureWrapMode)", void(Obj*, int32_t));
SC_CLASS(ColorClass, "UnityEngine", "Color");
SC_CLASS(Material, "UnityEngine", "Material");
SC_ENUM(kRgba32, "UnityEngine.TextureFormat.RGBA32", 4);
SC_ENUM(kClamp, "UnityEngine.TextureWrapMode.Clamp", 1);

// ---- The surroundings
SC_CLASS(WindManager, "Sons.Atmosphere", "WindManager");
SC_FIELD(WindInstance, WindManager, "static Sons.Atmosphere.WindManager _instance", Obj*);
SC_FIELD(WindZone, WindManager, "UnityEngine.WindZone _windZone", Obj*);
SC_CLASS(WaterUtilities, "Sons.Physics", "WaterUtilities");
SC_METHOD(IsPointInWaterZone, WaterUtilities,
          "static System.Boolean IsPointInWaterZone(UnityEngine.Vector3, System.Single, System.Boolean)",
          bool(Vec3, float, bool));
SC_CLASS(MeshFilter, "UnityEngine", "MeshFilter");
SC_METHOD(SharedMesh, MeshFilter, "UnityEngine.Mesh get_sharedMesh()", Obj*(Obj*));
SC_CLASS(Mesh, "UnityEngine", "Mesh");
SC_METHOD(MeshBounds, Mesh, "UnityEngine.Bounds get_bounds()", Bounds(Obj*));

constexpr const char* kLit = "TreeTrunkImpactDustA";
constexpr const char* kGlowing = "EmberBillboard";
constexpr double kAskAgain = 5;
constexpr int32_t kTransparent = 3000;
constexpr int kTexture = 64;
constexpr int kLargeTexture = 128;  // for what is metres wide
constexpr int32_t kNeverTooFar = 13;  // the layer "CullingNone", as for the pictures of sky_fx.h

// The game's two materials, by their ids: a handle would outlive the Reset of
// the features.
struct Bases {
    int generation = 0;
    int32_t impacts = 0;  // the ImpactEffectManager they were looked for in
    int32_t lit = 0, glowing = 0;
};
Bases g_bases;

// Both in one walk through the prefabs of the impact effects: the first walk
// takes the game up to 0.2 s.
void FindBases(Obj* impacts) {
    g_bases = {Il2CppApi::Get().Generation(), unity::InstanceId(impacts), 0, 0};
    for (Obj* kind : unity::ArrayItems(ImpactKinds.Get(impacts)))
        for (Obj* prefab : unity::ArrayItems(ImpactPrefabs.Get(kind))) {
            if (!unity::Alive(prefab)) continue;
            for (Obj* renderer : unity::GetComponentsInChildren(prefab, Renderer, true)) {
                Obj* material = unity::SharedMaterial(renderer);
                const std::string name = unity::Name(material);
                if (!g_bases.lit && name == kLit) g_bases.lit = unity::InstanceId(material);
                if (!g_bases.glowing && name == kGlowing) g_bases.glowing = unity::InstanceId(material);
                if (g_bases.lit && g_bases.glowing) return;
            }
        }
    // Should a version move one elsewhere: everything that is loaded, slow, so
    // only once in a world.
    if (!g_bases.lit) g_bases.lit = unity::InstanceId(unity::FindAsset(Material, kLit));
    if (!g_bases.glowing) g_bases.glowing = unity::InstanceId(unity::FindAsset(Material, kGlowing));
}

Obj* NewTexture(Shape shape, ManagedRef* keep) {
    const Il2CppApi& api = Il2CppApi::Get();
    const int size = shape == Shape::kWisp ? kLargeTexture : kTexture;
    ManagedRef pixels;
    pixels.Set(api.NewArray(ColorClass.Get(), static_cast<size_t>(size * size)));
    const auto out = unity::ArrayItems<Color>(pixels.Get());
    for (int row = 0; row < size; ++row)
        for (int column = 0; column < size; ++column) {
            const auto at = [size](int i) { return (static_cast<float>(i) + 0.5f) * (2.0f / static_cast<float>(size)) - 1; };
            const float v = Draw(shape, at(column), at(row));
            out[static_cast<size_t>(row * size + column)] = {v, v, v, v};  // the first row is the lowest
        }
    keep->Set(api.NewObject(Texture2D.Get()));
    TextureCtor(keep->Get(), size, size, kRgba32, true, true);
    unity::Keep(keep->Get());
    TexturePixels(keep->Get(), pixels.Get());
    TextureWrap(keep->Get(), kClamp);
    TextureApply(keep->Get(), true, true);
    return keep->Get();
}

void SetUp(Obj* material, Obj* texture, const Recipe& r) {
    const auto number = [&](const char* name, float value) {
        unity::SetFloat(material, unity::PropertyId(name), value);
    };
    unity::SetTexture(material, unity::PropertyId("_BaseColorMap"), texture);
    unity::SetColor(material, unity::PropertyId("_BaseColor"), {1, 1, 1, 1});
    unity::SetColor(material, unity::PropertyId("_MultiplyColor"), {r.tint.r, r.tint.g, r.tint.b, 0});
    // The game draws its dust in the half-size pass for soft, large things.
    // Anything small would be gone there.
    if (r.shape != Shape::kPuff && r.shape != Shape::kWisp) unity::SetRenderQueue(material, kTransparent);
    number("_MultiplyAlpha", r.tint.a);
    number("_RisAlpha", 1);  // the red channel is the opacity, the colour is white
    number("_AlphaCutoff", 0.001f);
    number("_EnableFlipbookBlending", 0);
    number("_EnableNormalMap", 0);
    number("_EnableRefraction", 0);
    number("_EnableSoftParticles", r.soft > 0 ? 1.0f : 0.0f);
    number("_SoftParticleNear", 0);
    number("_SoftParticleFar", std::max(r.soft, 0.01f));
    number("_EnableCameraFade", r.nearTo > r.nearFrom ? 1.0f : 0.0f);
    number("_FadeStart", r.nearFrom);
    number("_InverseFade", r.nearTo > r.nearFrom ? 1 / (r.nearTo - r.nearFrom) : 1.0f);
}

// Smooth noise of about 1 over the texture, for the edges of a puff.
float Hash(int x, int y) {
    uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>((h ^ (h >> 16)) & 0xFFFF) / 65535.0f;
}
float Noise(float x, float y) {
    const float fx = std::floor(x), fy = std::floor(y);
    const int ix = static_cast<int>(fx), iy = static_cast<int>(fy);
    const float u = SmoothStep(x - fx), v = SmoothStep(y - fy);
    return Lerp(Lerp(Hash(ix, iy), Hash(ix + 1, iy), u), Lerp(Hash(ix, iy + 1), Hash(ix + 1, iy + 1), u), v);
}
// A line from a to b that gets thinner.
float Spike(float x, float y, Vec2 a, Vec2 b, float wide) {
    const float dx = b.x - a.x, dy = b.y - a.y;
    const float t = Clamp01(((x - a.x) * dx + (y - a.y) * dy) / (dx * dx + dy * dy));
    const float d = std::hypot(x - a.x - dx * t, y - a.y - dy * t);
    return Clamp01(1 - d / (wide * (1.15f - t))) * (1 - 0.5f * t);
}

}  // namespace

bool Ready(std::string* error) { return particles::Ready(error) && sc_bindings.Resolve(error); }

Obj* GameMaterial(bool glows) {
    Obj* impacts = unity::OrNull(ImpactsInstance.Get());
    if (!impacts) return nullptr;
    const int32_t& id = glows ? g_bases.glowing : g_bases.lit;
    const bool here = g_bases.generation == Il2CppApi::Get().Generation() &&
                      g_bases.impacts == unity::InstanceId(impacts);
    if (!here || (id && !unity::OrNull(unity::FromInstanceId(id)))) FindBases(impacts);
    return unity::OrNull(unity::FromInstanceId(id));
}

float Draw(Shape shape, float x, float y) {
    const float r = std::sqrt(x * x + y * y);
    switch (shape) {
        case Shape::kDot: {
            const float v = Clamp01(1 - r * r);
            return v * v;
        }
        case Shape::kPuff: {
            // Every octave turned against the last, or its grid would show.
            const float n = 0.5f * Noise(2.1f * x + 1.1f * y + 7, 2.1f * y - 1.1f * x + 3) +
                            0.32f * Noise(2.6f * x - 4.1f * y + 1, 2.6f * y + 4.1f * x + 9) +
                            0.18f * Noise(9.1f * x + 3.3f * y + 5, 9.1f * y - 3.3f * x + 2);
            const float body = SmoothStep((0.98f - r) / 0.8f - (0.5f - n) * 1.1f * r);
            return body * (0.55f + 0.45f * n) * SmoothStep((1 - r) * 5);
        }
        case Shape::kWisp: {
            // Drawn out sideways and bent, and torn wherever the noise is thin, so
            // that it has neither a middle nor an outline.
            const float bx = x + 0.35f * (Noise(1.7f * x + 3, 2.3f * y + 8) - 0.5f);
            const float by = y + 0.45f * (Noise(1.9f * x + 11, 1.3f * y + 2) - 0.5f);
            const float n = 0.52f * Noise(1.6f * bx + 0.9f * by + 4, 4.2f * by - 0.5f * bx + 6) +
                            0.31f * Noise(3.7f * bx - 1.3f * by + 9, 8.3f * by + 1.1f * bx + 1) +
                            0.17f * Noise(8.9f * bx + 2.7f * by + 2, 15.1f * by - 2.2f * bx + 7);
            const float edge = SmoothStep((1 - std::fabs(x)) * 2.2f) * SmoothStep((1 - std::fabs(y)) * 2) *
                               SmoothStep(1.25f - std::hypot(x * 0.95f, y * 1.25f));
            return SmoothStep((n - 0.38f) / 0.38f) * edge;
        }
        case Shape::kCrown: {
            // A ring on the ground, a low spray, and drops that have left it.
            const float ex = x / 0.55f, ey = (y + 0.72f) / 0.15f;
            float v = Clamp01(1 - std::fabs(std::sqrt(ex * ex + ey * ey) - 0.8f) * 2.6f) * 0.5f;
            constexpr Vec2 kFrom[] = {{-0.32f, -0.68f}, {-0.12f, -0.62f}, {0.12f, -0.62f}, {0.34f, -0.69f}};
            constexpr Vec2 kTo[] = {{-0.62f, -0.2f}, {-0.2f, 0.12f}, {0.24f, 0.02f}, {0.66f, -0.28f}};
            for (int i = 0; i < 4; ++i) v = std::max(v, 0.75f * Spike(x, y, kFrom[i], kTo[i], 0.17f));
            constexpr Vec3 kDrops[] = {{-0.7f, 0.12f, 0.1f}, {-0.3f, 0.52f, 0.11f}, {0.1f, 0.3f, 0.08f},
                                       {0.36f, 0.44f, 0.1f}, {0.78f, -0.02f, 0.09f}};  // z: how large
            for (const Vec3 drop : kDrops) {
                const float d = std::hypot(x - drop.x, y - drop.y) / drop.z;
                v = std::max(v, SmoothStep(1.3f - d) * 0.9f);
            }
            return v;
        }
        case Shape::kChip: {
            // A slanted splinter, about three times as long as it is wide.
            const float u = 0.94f * x + 0.34f * y, w = -0.34f * x + 0.94f * y;
            const float wide = 0.26f * (1 - 0.55f * u) + 0.05f * Noise(u * 6 + 4, 2);
            return Clamp01((0.86f - std::fabs(u)) * 12) * Clamp01((wide - std::fabs(w)) * 14);
        }
        case Shape::kLeaf: {
            // Broadest behind the middle, pointed in front, slightly bent.
            const float bent = y + 0.16f * x * x - 0.05f;
            const float along = (x + 0.62f) / 1.46f;  // 0 at the stem, 1 at the point
            const float wide = along <= 0 || along >= 1 ? 0 : 0.5f * std::sin(3.1416f * std::pow(along, 0.72f)) *
                                                                  (1 + 0.1f * std::sin(along * 40));
            const float rib = 1 - 0.3f * Clamp01(1 - std::fabs(bent) * 26);
            const float blade = Clamp01((wide - std::fabs(bent)) * 16) * rib;
            const float stem = x < -0.5f && x > -0.92f ? Clamp01(1.4f - std::fabs(bent) * 28) : 0;
            return std::max(blade, stem);
        }
        case Shape::kSeed: {
            // Hairs from one point upwards, the seed on a thread below.
            const float dx = x, dy = y + 0.12f, d = std::hypot(dx, dy);
            const float angle = std::atan2(dx, dy);  // 0 is up
            const float hair = std::fabs(std::sin(angle * 6.5f));
            float v = std::fabs(angle) < 1.45f ? Clamp01(1.3f - hair * d * 5.5f) * SmoothStep((0.86f - d) * 5) * 0.75f : 0;
            v = std::max(v, 0.35f * Clamp01(1 - d / 0.8f) * (angle > -1.6f && angle < 1.6f ? 1.0f : 0.0f));
            if (y < 0 && y > -0.75f) v = std::max(v, Clamp01(1 - std::fabs(x) * 22) * 0.8f);
            const float seed = std::hypot(x / 0.07f, (y + 0.76f) / 0.13f);
            return std::max(v, Clamp01((1.2f - seed) * 3)) * SmoothStep((1 - r) * 12);
        }
        case Shape::kMoth: {
            const float side = std::fabs(x);
            const auto wing = [&](float cx, float cy, float rx, float ry, float turn) {
                const float c = std::cos(turn), s = std::sin(turn), px = side - cx, py = y - cy;
                return Clamp01((1 - std::hypot((px * c + py * s) / rx, (py * c - px * s) / ry)) * 5);
            };
            const float front = wing(0.42f, 0.22f, 0.46f, 0.23f, 0.5f), back = wing(0.3f, -0.24f, 0.32f, 0.22f, -0.5f);
            const float body = Clamp01((1 - std::hypot(x / 0.1f, y / 0.5f)) * 4);
            return std::max(std::max(front, back * 0.85f) * 0.85f, body);
        }
    }
    return 0;
}

bool Emitter::Make(const Recipe& recipe, double now) {
    if (system_) return true;
    if (now < nextTry_) return false;
    nextTry_ = now + kAskAgain;
    Obj* base = GameMaterial(recipe.glows);
    if (!base) {
        if (!told_) LOGW("%s: the game has no material %s loaded; asking again every %.0f s", recipe.look.name,
                         recipe.glows ? kGlowing : kLit, kAskAgain);
        told_ = true;
        return false;
    }
    Destroy();  // a system that went away with a scene leaves its material
    material_.Set(unity::NewMaterial(base));
    SetUp(material_.Get(), NewTexture(recipe.shape, &texture_), recipe);

    particles::Look look = recipe.look;
    look.material = material_.Get();
    if (!system_.Create(look)) {
        Destroy();
        nextTry_ = now + kAskAgain;
        return false;
    }
    most_ = look.maxParticles;
    LifeModule module{system_.System()};
    if (recipe.landmark) unity::SetLayer(module.system, kNeverTooFar);
    // Out of sight a system pauses; its particles would still be there, minutes
    // old, when the player turns round.
    SetCulling(&module, kAlwaysSimulate);
    if (recipe.growFrom != 1 || recipe.growTo != 1) {
        const float most = std::max(recipe.growFrom, recipe.growTo);
        ManagedRef line;
        line.Set(LinearCurve(0, recipe.growFrom / most, 1, recipe.growTo / most));
        LifeCurve size{kCurve, most, nullptr, line.Get(), 0, 0};
        SizeCurve(&module, &size);
        SizeEnabled(&module, true);
    }
    if (recipe.brake > 0) {
        LifeCurve limit{kConstant, 1, nullptr, nullptr, 0.03f, 0.03f};
        LimitSpeed(&module, &limit);
        LimitDampen(&module, recipe.brake);
        LimitEnabled(&module, true);
    }
    if (Obj* renderer = unity::GetComponent(module.system, Renderer)) {
        // As on the game's own dust and sparks.
        SetLightProbes(renderer, recipe.glows ? kNoProbes : kBlendProbes);
        SetReceivesShadows(renderer, !recipe.glows);
        SetMotionVectors(renderer, kCameraMotion);
        SetLargest(renderer, recipe.largest);
        if (look.stretch > 0) SetVelocityScale(renderer, recipe.speedStretch);
    }
    LOGI("%s: ready, at most %d particles", recipe.look.name, look.maxParticles);
    return true;
}

bool Emitter::WarmUp(const Recipe& recipe, const Frame& frame) {
    // Without the manager the world is not complete yet: no reason for a warning.
    if (system_ || !(frame.unseen || frame.paused) || !unity::OrNull(ImpactsInstance.Get())) return false;
    // Whoever switches the mod on in the middle of a game is in the menu. There
    // a long frame is no harm, but all systems in one would look like a crash.
    static double last = -1e9;
    if (!frame.unseen && std::fabs(frame.now - last) < 0.1) return false;
    if (!Make(recipe, frame.now)) return false;
    last = frame.now;
    // In the picture, or it would not be drawn; clear, should the screen be bright already.
    Put({.position = frame.cameraPos + frame.cameraForward * 1.5f,
         .velocity = {0, 0, 0},
         .size = 0.02f,
         .lifetime = 0.5f,
         .color = {1, 1, 1, 0}});
    return true;
}

void Emitter::Put(const Particle& p) const {
    Obj* system = system_.System();
    if (!system) return;
    LifeEmitParams e{};
    e.particle.position = p.position;
    e.particle.velocity = p.velocity;
    e.particle.rotation = {0, 0, p.rotation};
    e.particle.startSize = {p.size, p.size, p.size};
    e.particle.lifetime = e.particle.startLifetime = p.lifetime;
    const float channels[] = {p.color.r, p.color.g, p.color.b, p.color.a};
    for (int i = 0; i < 4; ++i) e.particle.color[i] = static_cast<uint8_t>(Clamp01(channels[i]) * 255 + 0.5f);
    e.positionSet = e.velocitySet = e.rotationSet = e.sizeSet = e.colorSet = e.lifetimeSet = true;
    EmitOne(system, &e, 1);
}

void Emitter::Show(const std::vector<Particle>& particles) {
    Obj* system = system_.System();
    if (!system) return;
    if (!shown_) shown_.Set(Il2CppApi::Get().NewArray(ParticleStruct.Get(), static_cast<size_t>(most_)));
    const auto out = unity::ArrayItems<LifeParticle>(shown_.Get());
    const size_t count = std::min(particles.size(), out.size());
    for (size_t i = 0; i < count; ++i) {
        const Particle& p = particles[i];
        LifeParticle one{};
        one.position = p.position;
        one.rotation = {0, 0, p.rotation};
        one.startSize = {p.size, p.size, p.size};
        // In the middle of its life, where nothing fades it.
        one.lifetime = 5;
        one.startLifetime = 10;
        one.seed = static_cast<uint32_t>(i) + 1;
        const float channels[] = {p.color.r, p.color.g, p.color.b, p.color.a};
        for (int c = 0; c < 4; ++c) one.color[c] = static_cast<uint8_t>(Clamp01(channels[c]) * 255 + 0.5f);
        out[i] = one;
    }
    SetAll(system, shown_.Get(), static_cast<int32_t>(count));
}

void Emitter::Destroy() {
    system_.Destroy();
    if (material_) unity::Destroy(material_.Get());
    if (texture_) unity::Destroy(texture_.Get());
    material_.Reset();
    texture_.Reset();
    shown_.Reset();
    nextTry_ = -1e9;
    told_ = false;
}

Vec3 Wind(const Frame& frame) {
    Obj* manager = WindInstance.Get();
    Obj* zone = unity::Alive(manager) ? WindZone.Get(manager) : nullptr;
    if (!unity::Alive(zone)) return {0, 0, 0};
    Vec3 along = Forward(unity::Rotation(unity::TransformOf(zone)));
    along.y = 0;
    return Normalized(along) * (4 * frame.wind);
}

bool InWater(Vec3 point) { return IsPointInWaterZone(point, 0.05f, false); }

int Box::Longest() const {
    int longest = 0;
    for (int i = 1; i < 3; ++i)
        if (Dot(half[i], half[i]) > Dot(half[longest], half[longest])) longest = i;
    return longest;
}

Vec3 Box::Below(float u, float v) const {
    int up = 0;
    for (int i = 1; i < 3; ++i)
        if (std::fabs(half[i].y) * Length(half[up]) > std::fabs(half[up].y) * Length(half[i])) up = i;
    const Vec3 down = half[up] * (half[up].y > 0 ? -1.0f : 1.0f);
    return center + down + half[(up + 1) % 3] * u + half[(up + 2) % 3] * v;
}

bool BoxOf(Obj* of, Box* box) {
    Obj* filter = unity::GetComponentInChildren(of, MeshFilter, true);
    Obj* mesh = filter ? SharedMesh(filter) : nullptr;
    if (!unity::Alive(mesh)) return false;
    const Bounds b = MeshBounds(mesh);
    Obj* t = unity::TransformOf(filter);
    box->center = unity::ToWorld(t, b.center);
    const Vec3 sides[] = {{b.extents.x, 0, 0}, {0, b.extents.y, 0}, {0, 0, b.extents.z}};
    for (int i = 0; i < 3; ++i) box->half[i] = unity::ToWorld(t, b.center + sides[i]) - box->center;
    return true;
}

float Dryness(const Frame& frame) {
    if (frame.room >= Room::kCeiling || frame.inCave) return 1;
    if (frame.rain != Rain::kNone && !frame.snowing) return 0.1f;
    return Lerp(1, 0.25f, frame.wetness);
}

static const Recipe kPuffs{.look = {.name = "sotf-complete dust",
                                    .maxParticles = 120,
                                    .rate = 0,
                                    .gravity = 0.02f,
                                    .fade = 0.1f,
                                    .fadeOut = 0.75f},
                           .shape = Shape::kPuff,
                           .tint = {1, 1, 1, 0.32f},
                           .soft = 0.25f,
                           .nearFrom = 0.3f,
                           .nearTo = 1.0f,
                           .growFrom = 0.45f,
                           .growTo = 1.6f,
                           .brake = 0.1f,
                           .largest = 0.5f};
static const Recipe kChips{.look = {.name = "sotf-complete chips",
                                    .maxParticles = 60,
                                    .rate = 0,
                                    .gravity = 1,
                                    .fade = 0.05f},
                           .shape = Shape::kChip,
                           .nearFrom = 0.1f,
                           .nearTo = 0.3f};

void Dust::WarmUp(const Frame& frame) {
    puffs_.WarmUp(kPuffs, frame);
    chips_.WarmUp(kChips, frame);
}

void Dust::Burst(const Box& box, float strength, bool chips, bool stone, const Frame& frame) {
    const bool snow = frame.season == Season::kWinter && frame.inOutsideWorld && frame.room < Room::kCeiling;
    const float dry = snow ? 1 : Dryness(frame);
    const float length = 2 * Length(box.half[box.Longest()]);
    const float share = ByTier(frame.tier, 0.35f, 0.75f, 1.0f, 1.25f);
    const float amount = strength * dry * share * std::clamp(length, 0.3f, 6.0f);
    const Vec3 wind = frame.room < Room::kCeiling ? Wind(frame) * 0.35f : Vec3{0, 0, 0};
    // Earth, stone dust or powder snow, a little different every time.
    const Color dust = snow ? Color{0.9f, 0.93f, 0.97f, 1} : stone ? Color{0.62f, 0.6f, 0.57f, 1}
                                                                  : Color{0.52f, 0.44f, 0.34f, 1};
    const int puffs = std::min(static_cast<int>(amount * 4 + dice_.Next()), 28);
    if (puffs > 0 && puffs_.Make(kPuffs, frame.now)) {
        for (int i = 0; i < puffs; ++i) {
            const Vec3 at = box.Below(dice_.Around(1), dice_.Around(1));
            Vec3 out = at - box.center;  // away from the middle line, as if pressed out
            const Vec3 along = Normalized(box.half[box.Longest()]);
            out = out - along * Dot(out, along);
            out.y = 0;
            const float shade = dice_.In(0.85f, 1.1f);
            puffs_.Put({.position = at + Vec3{0, 0.03f, 0},
                        .velocity = Normalized(out) * (dice_.In(0.4f, 1.3f) * strength) + dice_.Sideways() * 0.15f +
                                    Vec3{0, dice_.In(0.1f, 0.45f) * strength, 0} + wind,
                        .size = dice_.In(0.16f, 0.4f) * (0.6f + 0.4f * strength),
                        .lifetime = dice_.In(0.7f, 1.8f),
                        .rotation = dice_.In(0, 6.28f),
                        .color = {dust.r * shade, dust.g * shade, dust.b * shade, dice_.In(0.45f, 1.0f)}});
        }
    }
    const int count = chips ? std::min(static_cast<int>(strength * share * length * 2 + dice_.Next()), 14) : 0;
    if (count > 0 && chips_.Make(kChips, frame.now)) {
        for (int i = 0; i < count; ++i) {
            const float shade = dice_.In(0.6f, 1.1f);
            chips_.Put({.position = box.Below(dice_.Around(1), dice_.Around(1)) + Vec3{0, 0.04f, 0},
                        .velocity = dice_.Sideways() * dice_.In(0.3f, 1.4f) + Vec3{0, dice_.In(0.8f, 2.2f) * strength, 0},
                        .size = dice_.In(0.012f, 0.035f),
                        .lifetime = dice_.In(0.25f, 0.5f),
                        .rotation = dice_.In(0, 6.28f),
                        .color = {0.5f * shade, 0.36f * shade, 0.22f * shade, 1}});
        }
    }
}

void Dust::Destroy() {
    puffs_.Destroy();
    chips_.Destroy();
}

}  // namespace life
}  // namespace sc
