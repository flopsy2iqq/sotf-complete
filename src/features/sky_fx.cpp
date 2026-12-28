#include "sky_fx.h"

namespace sc::sky {
namespace {

SC_BINDINGS("things in the sky");
SC_CLASS(Clouds, "Sons.Atmosphere", "CloudManager");
SC_FIELD(CloudInstance, Clouds, "static Sons.Atmosphere.CloudManager _instance", Obj*);
SC_FIELD(SunLight, Clouds, "UnityEngine.Light _sunLight", Obj*);
SC_FIELD(MoonLight, Clouds, "UnityEngine.Light _moonLight", Obj*);
SC_FIELD(StormFactor, Clouds, "System.Single _currentCloudStormFactor", float);

SC_CLASS(ShaderLookup, "", "ShaderRuntimeLookup");
SC_METHOD(LookupShader, ShaderLookup, "static UnityEngine.Shader Find(System.String)", Obj*(Obj*));
SC_CLASS(Material, "UnityEngine", "Material");
SC_METHOD(EnablePass, Material, "System.Void SetShaderPassEnabled(System.String, System.Boolean)",
          void(Obj*, Obj*, bool));
SC_CLASS(Texture2D, "UnityEngine", "Texture2D");
SC_METHOD(TextureCtor, Texture2D,
          "System.Void .ctor(System.Int32, System.Int32, UnityEngine.TextureFormat, System.Boolean, System.Boolean)",
          void(Obj*, int32_t, int32_t, int32_t, bool, bool));
SC_METHOD(TexturePixels, Texture2D, "System.Void SetPixels(UnityEngine.Color[])", void(Obj*, Obj*));
SC_METHOD(TextureApply, Texture2D, "System.Void Apply(System.Boolean, System.Boolean)", void(Obj*, bool, bool));
SC_CLASS(Texture, "UnityEngine", "Texture");
SC_METHOD(TextureWrap, Texture, "System.Void set_wrapMode(UnityEngine.TextureWrapMode)", void(Obj*, int32_t));
SC_ENUM(kRgba32, "UnityEngine.TextureFormat.RGBA32", 4);
SC_ENUM(kClamp, "UnityEngine.TextureWrapMode.Clamp", 1);
SC_CLASS(ColorClass, "UnityEngine", "Color");
SC_CLASS(Vector2, "UnityEngine", "Vector2");
SC_CLASS(Vector3, "UnityEngine", "Vector3");
SC_CLASS(Int32, "System", "Int32");
SC_CLASS(Mesh, "UnityEngine", "Mesh");
SC_METHOD(MeshCtor, Mesh, "System.Void .ctor()", void(Obj*));
SC_METHOD(MeshPoints, Mesh, "System.Void set_vertices(UnityEngine.Vector3[])", void(Obj*, Obj*));
SC_METHOD(MeshPlaces, Mesh, "System.Void set_uv(UnityEngine.Vector2[])", void(Obj*, Obj*));
SC_METHOD(MeshTriangles, Mesh, "System.Void set_triangles(System.Int32[])", void(Obj*, Obj*));
SC_CLASS(MeshFilter, "UnityEngine", "MeshFilter");
SC_METHOD(SetMesh, MeshFilter, "System.Void set_sharedMesh(UnityEngine.Mesh)", void(Obj*, Obj*));
SC_CLASS(Renderer, "UnityEngine", "Renderer");
SC_CLASS(MeshRenderer, "UnityEngine", "MeshRenderer");
SC_METHOD(SetShadows, Renderer, "System.Void set_shadowCastingMode(UnityEngine.Rendering.ShadowCastingMode)",
          void(Obj*, int32_t));
SC_METHOD(SetReceivesShadows, Renderer, "System.Void set_receiveShadows(System.Boolean)", void(Obj*, bool));
SC_METHOD(SetMotion, Renderer,
          "System.Void set_motionVectorGenerationMode(UnityEngine.MotionVectorGenerationMode)", void(Obj*, int32_t));
SC_ENUM(kNoShadow, "UnityEngine.Rendering.ShadowCastingMode.Off", 0);
SC_ENUM(kCameraMotion, "UnityEngine.MotionVectorGenerationMode.Camera", 0);

constexpr const char* kShader = "HDRP/Unlit";
constexpr double kAskAgain = 5;
// The layer "CullingNone": the camera leaves out most other layers beyond a
// distance. The game's own rainbow is on it.
constexpr int32_t kNeverTooFar = 13;
// The sea is transparent for the renderer, in the queue 3000, and writes its
// depth. Drawn after it, a picture is hidden by the water in front of it and
// not painted over by the water behind it.
constexpr int32_t kAfterTheSea = 3010;
constexpr float kDegrees = 57.29578f;

template <class T>
Obj* NewArray(const ClassRef& element, const std::vector<T>& from, ManagedRef* keep) {
    keep->Set(Il2CppApi::Get().NewArray(element.Get(), from.size()));
    std::copy(from.begin(), from.end(), unity::ArrayItems<T>(keep->Get()).begin());
    return keep->Get();
}

int32_t ColorId() {
    static const int32_t id = unity::PropertyId("_UnlitColor");
    return id;
}

void Direct(Obj* light, Vec3* to, Quat* rotation, float* height) {
    *rotation = unity::Rotation(unity::TransformOf(light));
    *to = Forward(*rotation) * -1.0f;
    *height = std::asin(std::clamp(to->y, -1.0f, 1.0f)) * kDegrees;
}

}  // namespace

bool Ready(std::string* error) { return unity::Ready(error) && sc_bindings.Resolve(error); }

State Look() {
    State s;
    Obj* clouds = unity::OrNull(CloudInstance.Get());
    if (!clouds) return s;
    s.sun = unity::OrNull(SunLight.Get(clouds));
    s.moon = unity::OrNull(MoonLight.Get(clouds));
    s.storm = StormFactor.Get(clouds);
    if (s.sun) Direct(s.sun, &s.toSun, &s.sunRotation, &s.sunHeight);
    if (s.moon) Direct(s.moon, &s.toMoon, &s.moonRotation, &s.moonHeight);
    s.known = s.sun && s.moon;
    return s;
}

Vec3 Ahead(const Frame& frame, life::Dice& dice, float spread, float nearest, float farthest) {
    const float yaw = std::atan2(frame.cameraForward.x, frame.cameraForward.z) + dice.Around(spread);
    const float distance = dice.In(nearest, farthest);
    return frame.cameraPos + Vec3{std::sin(yaw) * distance, 0, std::cos(yaw) * distance};
}

bool Below(Vec3 spot, float above, float reach, RaycastHit* hit) {
    static int32_t mask = 0;
    if (!mask) mask = unity::LayerMaskOf({"Default", "BasicCollider", "Prop", "Terrain"});
    return unity::Raycast(spot + Vec3{0, above, 0}, {0, -1, 0}, reach, mask, hit);
}

Vec3 Direction(float yaw, float height) {
    const float a = yaw / kDegrees, h = height / kDegrees;
    return {std::sin(a) * std::cos(h), std::sin(h), std::cos(a) * std::cos(h)};
}

Quat Facing(Vec3 forward, Vec3 right) {
    const Vec3 z = Normalized(forward);
    Vec3 x = right - z * Dot(right, z);
    if (Dot(x, x) < 1e-6f) x = std::fabs(z.y) < 0.9f ? Cross({0, 1, 0}, z) : Cross({0, 0, 1}, z);
    x = Normalized(x);
    const Vec3 y = Cross(z, x);
    // The rotation matrix with these columns, as a quaternion.
    const float trace = x.x + y.y + z.z;
    if (trace > 0) {
        const float s = 2 * std::sqrt(trace + 1);
        return {(y.z - z.y) / s, (z.x - x.z) / s, (x.y - y.x) / s, s / 4};
    }
    if (x.x > y.y && x.x > z.z) {
        const float s = 2 * std::sqrt(1 + x.x - y.y - z.z);
        return {s / 4, (y.x + x.y) / s, (z.x + x.z) / s, (y.z - z.y) / s};
    }
    if (y.y > z.z) {
        const float s = 2 * std::sqrt(1 + y.y - x.x - z.z);
        return {(y.x + x.y) / s, s / 4, (z.y + y.z) / s, (z.x - x.z) / s};
    }
    const float s = 2 * std::sqrt(1 + z.z - x.x - y.y);
    return {(z.x + x.z) / s, (z.y + y.z) / s, s / 4, (x.y - y.x) / s};
}

Shape Rings(const std::vector<Span>& spans, const std::vector<float>& distances, int segments) {
    Shape s;
    const float least = spans.front().from, most = spans.back().to;
    for (const float distance : distances)
        for (const Span& span : spans) {
            const auto first = static_cast<int32_t>(s.points.size());
            for (int i = 0; i <= segments; ++i) {
                const float around = 6.2831853f * static_cast<float>(i) / static_cast<float>(segments);
                for (const float angle : {span.from, span.to}) {
                    const float a = angle / kDegrees;
                    s.points.push_back(Vec3{std::sin(a) * std::cos(around), std::sin(a) * std::sin(around), std::cos(a)} *
                                       distance);
                    s.places.push_back({(angle - least) / (most - least), 0.5f});
                }
            }
            for (int32_t i = 0; i < segments; ++i) {
                const int32_t at = first + i * 2;
                for (const int32_t corner : {0, 1, 2, 2, 1, 3}) s.triangles.push_back(at + corner);
            }
        }
    return s;
}

Shape Quad() {
    return {.points = {{-0.5f, -0.5f, 0}, {-0.5f, 0.5f, 0}, {0.5f, -0.5f, 0}, {0.5f, 0.5f, 0}},
            .places = {{0, 0}, {0, 1}, {1, 0}, {1, 1}},
            .triangles = {0, 1, 2, 2, 1, 3}};
}

bool Picture::Make(const char* name, const Shape& shape, int width, int height, Paint paint, double now) {
    if (object_) return true;
    if (now < nextTry_) return false;
    nextTry_ = now + kAskAgain;
    Destroy();  // what an object that went away with a scene leaves
    nextTry_ = now + kAskAgain;
    const Il2CppApi& api = Il2CppApi::Get();
    Obj* shader = unity::OrNull(LookupShader(api.NewString(kShader)));
    if (!shader) shader = unity::FindShader(kShader);
    if (!shader) {
        if (!told_) LOGW("%s: the game has no shader %s; asking again every %.0f s", name, kShader, kAskAgain);
        told_ = true;
        return false;
    }

    ManagedRef points, places, triangles, pixels;
    mesh_.Set(api.NewObject(Mesh.Get()));
    Obj* mesh = mesh_.Get();
    MeshCtor(mesh);
    unity::Keep(mesh);
    MeshPoints(mesh, NewArray(Vector3, shape.points, &points));
    MeshPlaces(mesh, NewArray(Vector2, shape.places, &places));
    MeshTriangles(mesh, NewArray(Int32, shape.triangles, &triangles));  // and the bounds with them

    std::vector<Color> image;
    image.reserve(static_cast<size_t>(width) * static_cast<size_t>(height));
    for (int row = 0; row < height; ++row)  // the first row is the lowest
        for (int column = 0; column < width; ++column)
            image.push_back(paint((static_cast<float>(column) + 0.5f) / static_cast<float>(width),
                                  (static_cast<float>(row) + 0.5f) / static_cast<float>(height)));
    texture_.Set(api.NewObject(Texture2D.Get()));
    Obj* texture = texture_.Get();
    TextureCtor(texture, width, height, kRgba32, true, true);
    unity::Keep(texture);
    TexturePixels(texture, NewArray(ColorClass, image, &pixels));
    TextureWrap(texture, kClamp);
    TextureApply(texture, true, true);

    material_.Set(unity::NewMaterial(shader));
    Obj* material = material_.Get();
    unity::SetTexture(material, unity::PropertyId("_UnlitColorMap"), texture);
    unity::SetColor(material, ColorId(), {0, 0, 0, 1});
    // What the editor's inspector does for "transparent, additive, both sides".
    // Without fog: the variant of the shader that the outlines of building use too.
    struct Number {
        const char* property;
        float value;
    };
    constexpr Number kNumbers[] = {
        {"_SurfaceType", 1},   {"_BlendMode", 1},      {"_SrcBlend", 1},          {"_DstBlend", 1},
        {"_AlphaSrcBlend", 0}, {"_AlphaDstBlend", 1},  {"_ZWrite", 0},            {"_TransparentZWrite", 0},
        {"_ZTestDepthEqualForOpaque", 4}, {"_ZTestTransparent", 4}, {"_CullMode", 0}, {"_TransparentCullMode", 0},
        {"_CullModeForward", 0}};
    for (const auto& [property, value] : kNumbers) unity::SetFloat(material, unity::PropertyId(property), value);
    unity::SetKeyword(material, "_SURFACE_TYPE_TRANSPARENT", true);
    unity::SetRenderQueue(material, kAfterTheSea);
    // No trace in the depth or the motion of the image.
    for (const char* pass : {"MOTIONVECTORS", "DepthForwardOnly", "SHADOWCASTER", "DistortionVectors"})
        EnablePass(material, api.NewString(pass), false);

    Obj* object = object_.Create(name);
    unity::SetActive(object, false);
    unity::SetLayer(object, kNeverTooFar);
    SetMesh(unity::AddComponent(object, MeshFilter), mesh);
    Obj* renderer = unity::AddComponent(object, MeshRenderer);
    unity::SetSharedMaterial(renderer, material);
    SetShadows(renderer, kNoShadow);
    SetReceivesShadows(renderer, false);
    SetMotion(renderer, kCameraMotion);
    LOGI("%s: ready, %zu corners, a picture of %d x %d", name, shape.points.size(), width, height);
    return true;
}

void Picture::Show(Vec3 position, Quat rotation, Vec3 scale, Color color) {
    Obj* transform = object_.Transform();
    if (!transform) return;
    unity::SetPose(transform, position, rotation);
    unity::SetLocalScale(transform, scale);
    if (std::memcmp(&color, &color_, sizeof(Color)) != 0)
        unity::SetColor(material_.Get(), ColorId(), {ToGamma(color.r), ToGamma(color.g), ToGamma(color.b), color.a});
    color_ = color;
    if (!shown_) unity::SetActive(object_.Get(), true);
    shown_ = true;
}

void Picture::Hide() {
    if (shown_ && object_) unity::SetActive(object_.Get(), false);
    shown_ = false;
}

void Picture::Destroy() {
    object_.Destroy();
    for (ManagedRef* made : {&material_, &texture_, &mesh_}) {
        if (Obj* object = unity::OrNull(made->Get())) unity::Destroy(object);
        made->Reset();
    }
    color_ = {-1, 0, 0, 0};
    nextTry_ = -1e9;
    shown_ = false;
}

}  // namespace sc::sky
