#include "life_wings.h"

#include <utility>

namespace sc::life {
namespace {

SC_BINDINGS("small animals");
SC_CLASS(Mesh, "UnityEngine", "Mesh");
SC_METHOD(MeshCtor, Mesh, "System.Void .ctor()", void(Obj*));
SC_METHOD(MeshDynamic, Mesh, "System.Void MarkDynamic()", void(Obj*));
SC_METHOD(MeshPoints, Mesh, "System.Void set_vertices(UnityEngine.Vector3[])", void(Obj*, Obj*));
SC_METHOD(MeshNormals, Mesh, "System.Void set_normals(UnityEngine.Vector3[])", void(Obj*, Obj*));
SC_METHOD(MeshTangents, Mesh, "System.Void set_tangents(UnityEngine.Vector4[])", void(Obj*, Obj*));
SC_METHOD(MeshColors, Mesh, "System.Void set_colors(UnityEngine.Color[])", void(Obj*, Obj*));
SC_METHOD(MeshPlaces, Mesh, "System.Void set_uv(UnityEngine.Vector2[])", void(Obj*, Obj*));
SC_METHOD(MeshTriangles, Mesh, "System.Void set_triangles(System.Int32[])", void(Obj*, Obj*));
SC_CLASS(Vector2, "UnityEngine", "Vector2");
SC_CLASS(Vector3, "UnityEngine", "Vector3");
SC_CLASS(Vector4, "UnityEngine", "Vector4");
SC_CLASS(ColorClass, "UnityEngine", "Color");
SC_CLASS(Int32, "System", "Int32");
SC_CLASS(MeshFilter, "UnityEngine", "MeshFilter");
SC_METHOD(SetMesh, MeshFilter, "System.Void set_sharedMesh(UnityEngine.Mesh)", void(Obj*, Obj*));
SC_CLASS(MeshRenderer, "UnityEngine", "MeshRenderer");
SC_CLASS(Renderer, "UnityEngine", "Renderer");
SC_METHOD(SetShadows, Renderer, "System.Void set_shadowCastingMode(UnityEngine.Rendering.ShadowCastingMode)",
          void(Obj*, int32_t));
SC_METHOD(SetReceivesShadows, Renderer, "System.Void set_receiveShadows(System.Boolean)", void(Obj*, bool));
SC_METHOD(SetLightProbes, Renderer, "System.Void set_lightProbeUsage(UnityEngine.Rendering.LightProbeUsage)",
          void(Obj*, int32_t));
SC_METHOD(SetMotion, Renderer,
          "System.Void set_motionVectorGenerationMode(UnityEngine.MotionVectorGenerationMode)", void(Obj*, int32_t));
SC_ENUM(kNoShadow, "UnityEngine.Rendering.ShadowCastingMode.Off", 0);
SC_ENUM(kBlendProbes, "UnityEngine.Rendering.LightProbeUsage.BlendProbes", 1);
SC_ENUM(kCameraMotion, "UnityEngine.MotionVectorGenerationMode.Camera", 0);
SC_CLASS(Texture2D, "UnityEngine", "Texture2D");
SC_METHOD(TextureCtor, Texture2D,
          "System.Void .ctor(System.Int32, System.Int32, UnityEngine.TextureFormat, System.Boolean, System.Boolean)",
          void(Obj*, int32_t, int32_t, int32_t, bool, bool));
SC_METHOD(TexturePixels, Texture2D, "System.Void SetPixels(UnityEngine.Color[])", void(Obj*, Obj*));
SC_METHOD(TextureApply, Texture2D, "System.Void Apply(System.Boolean, System.Boolean)", void(Obj*, bool, bool));
SC_ENUM(kRgba32, "UnityEngine.TextureFormat.RGBA32", 4);

constexpr double kAskAgain = 5;
constexpr int32_t kNeverTooFar = 13;    // the layer "CullingNone", as for the pictures of sky_fx.h
constexpr int32_t kAfterTheSea = 3010;  // and its place in the queue: the sea writes its depth
constexpr float kFar = 500;             // metres from the eye to which the engine takes it to reach
// The bit in the stencil that keeps a pixel out of the smoothing over time. The
// game's material lets its forward pass write it (_StencilWriteMask 6) and sets it to 0.
SC_ENUM(kNoHistory, "UnityEngine.Rendering.HighDefinition.StencilUsage.ExcludeFromTAA", 2);

template <class T>
std::span<T> NewArray(const ClassRef& element, size_t count, ManagedRef* keep) {
    keep->Set(Il2CppApi::Get().NewArray(element.Get(), count));
    return unity::ArrayItems<T>(keep->Get());
}

}  // namespace

bool WingsReady(std::string* error) { return Ready(error) && sc_bindings.Resolve(error); }

bool Painter::Make(const Paint& paint, double now) {
    if (object_) return true;
    if (now < nextTry_) return false;
    Obj* base = GameMaterial(false);
    if (!base) {
        nextTry_ = now + kAskAgain;
        if (!told_) LOGW("%s: the game has no material for it loaded; asking again every %.0f s", paint.name, kAskAgain);
        told_ = true;
        return false;
    }
    Destroy();  // what an object that went away with a scene leaves
    paint_ = paint;
    const Il2CppApi& api = Il2CppApi::Get();
    room_ = static_cast<size_t>(paint.usual && !wide_ ? paint.usual : paint.most);
    // One triangle more, without a surface: it reaches from one end of the world the
    // mesh may fill to the other, so whatever the engine makes of the bounds, the
    // animals are never left out for being outside the picture.
    const size_t corners = (room_ + 1) * 3;
    mesh_.Set(api.NewObject(Mesh.Get()));
    Obj* mesh = mesh_.Get();
    MeshCtor(mesh);
    unity::Keep(mesh);
    MeshDynamic(mesh);
    const auto points = NewArray<Vec3>(Vector3, corners, &points_);
    points[0] = {-kFar, -kFar, -kFar};
    points[1] = points[2] = {kFar, kFar, kFar};
    NewArray<Vec3>(Vector3, corners, &normals_);
    NewArray<Color>(ColorClass, corners, &colors_);
    ManagedRef tangents, places, triangles;
    // Never used without a map of normals, but a shader may divide by its length.
    for (Vec4& t : NewArray<Vec4>(Vector4, corners, &tangents)) t = {0.36f, 0.48f, 0.8f, 1};
    for (Vec2& p : NewArray<Vec2>(Vector2, corners, &places)) p = {0.5f, 0.5f};
    const auto order = NewArray<int32_t>(Int32, corners, &triangles);
    for (size_t i = 0; i < corners; ++i) order[i] = static_cast<int32_t>(i);
    MeshPoints(mesh, points_.Get());
    MeshNormals(mesh, normals_.Get());
    MeshTangents(mesh, tangents.Get());
    MeshColors(mesh, colors_.Get());
    MeshPlaces(mesh, places.Get());
    MeshTriangles(mesh, triangles.Get());  // and the bounds with them

    // White all over: the colours are those of the corners.
    ManagedRef pixels;
    for (Color& c : NewArray<Color>(ColorClass, 16, &pixels)) c = {1, 1, 1, 1};
    texture_.Set(api.NewObject(Texture2D.Get()));
    TextureCtor(texture_.Get(), 4, 4, kRgba32, false, true);
    unity::Keep(texture_.Get());
    TexturePixels(texture_.Get(), pixels.Get());
    TextureApply(texture_.Get(), false, true);

    material_.Set(unity::NewMaterial(base));
    Obj* material = material_.Get();
    unity::SetTexture(material, unity::PropertyId("_BaseColorMap"), texture_.Get());
    unity::SetColor(material, unity::PropertyId("_BaseColor"), {1, 1, 1, 1});
    unity::SetColor(material, unity::PropertyId("_MultiplyColor"), {1, 1, 1, 0});
    struct Number {
        const char* property;
        float value;
    };
    // The numbers of life_fx.cpp without what is soft; seen from both sides.
    const Number numbers[] = {{"_MultiplyAlpha", 1},       {"_RisAlpha", 1},           {"_AlphaCutoff", 0.001f},
                              {"_EnableFlipbookBlending", 0}, {"_EnableNormalMap", 0}, {"_EnableRefraction", 0},
                              {"_EnableSoftParticles", 0}, {"_EnableCameraFade", 0},
                              {"_Smoothness", paint.shine > 0 ? 0.35f : 0},
                              {"_Thickness", paint.thick}, {"_CullMode", 0},           {"_CullModeForward", 0},
                              {"_TransparentCullMode", 0}, {"_StencilRef", static_cast<float>(kNoHistory)},
                              {"_EnableFogOnTransparent", paint.fog ? 1.0f : 0.0f}};
    for (const auto& [property, value] : numbers) unity::SetFloat(material, unity::PropertyId(property), value);
    unity::SetColor(material, unity::PropertyId("_Specular"), {paint.shine, paint.shine, paint.shine, 0});
    if (!paint.fog) unity::SetKeyword(material, "_ENABLE_FOG_ON_TRANSPARENT", false);
    unity::SetRenderQueue(material, kAfterTheSea);

    Obj* object = object_.Create(paint.name);
    unity::SetActive(object, false);
    unity::SetLayer(object, kNeverTooFar);
    SetMesh(unity::AddComponent(object, MeshFilter), mesh);
    Obj* renderer = unity::AddComponent(object, MeshRenderer);
    unity::SetSharedMaterial(renderer, material);
    SetShadows(renderer, kNoShadow);
    SetReceivesShadows(renderer, true);
    SetLightProbes(renderer, kBlendProbes);
    SetMotion(renderer, kCameraMotion);
    used_ = 0;
    LOGI("%s: ready, room for %zu triangles", paint.name, room_);
    return true;
}

void Painter::WarmUp(const Paint& paint, const Frame& frame) {
    if (!frame.unseen) {
        if (std::exchange(warming_, false)) Hide();
        return;
    }
    // Without the material the world is not complete yet: no reason for a warning.
    if (warming_ || (!object_ && !GameMaterial(false)) || !Make(paint, frame.now)) return;
    // In the picture, or it would not be drawn; clear, should the screen be bright already.
    Canvas canvas;
    canvas.Begin(frame.cameraPos);
    const Vec3 at = frame.cameraPos + frame.cameraForward * 2.0f, right = Right(frame.cameraRot), up = Up(frame.cameraRot);
    canvas.Triangle(at, at + up * 0.02f, at + right * 0.02f, {1, 1, 1, 0});
    Show(canvas);
    warming_ = true;
}

void Painter::Show(const Canvas& canvas) {
    if (canvas.Faces().empty()) return Hide();
    warming_ = false;
    if (!object_) return;
    if (canvas.Faces().size() > room_ && room_ < static_cast<size_t>(paint_.most)) {
        wide_ = true;
        const Paint paint = paint_;
        Destroy();
        if (!Make(paint, 0)) return;
    }
    Obj* transform = object_.Transform();
    if (!transform) return;
    // Around the eye, where numbers are finest.
    unity::SetPose(transform, canvas.Eye(), kIdentity);
    const auto points = unity::ArrayItems<Vec3>(points_.Get()), normals = unity::ArrayItems<Vec3>(normals_.Get());
    const auto colors = unity::ArrayItems<Color>(colors_.Get());
    const size_t count = std::min(canvas.Faces().size(), room_);
    size_t at = 3;
    for (size_t i = 0; i < count; ++i) {
        const Canvas::Face& face = canvas.Faces()[i];
        const Vec3 normal = paint_.lean > 0 ? Normalized(face.normal + Vec3{0, 2 * paint_.lean, 0}) : face.normal;
        for (size_t c = 0; c < 3; ++c, ++at) {
            points[at] = face.at[c] - canvas.Eye();
            normals[at] = normal;
            colors[at] = face.color[c];
        }
    }
    // What is left of the last frame shrinks to a point.
    for (; at < (used_ + 1) * 3; ++at) {
        points[at] = {0, 0, 0};
        colors[at] = {0, 0, 0, 0};
    }
    used_ = count;
    Obj* mesh = mesh_.Get();
    MeshPoints(mesh, points_.Get());
    MeshNormals(mesh, normals_.Get());
    MeshColors(mesh, colors_.Get());
    if (!shown_) unity::SetActive(object_.Get(), true);
    shown_ = true;
}

void Painter::Hide() {
    if (warming_) return;  // it has to be drawn once
    if (shown_ && object_) unity::SetActive(object_.Get(), false);
    shown_ = false;
}

void Painter::Destroy() {
    object_.Destroy();
    for (ManagedRef* made : {&material_, &texture_, &mesh_}) {
        if (Obj* object = unity::OrNull(made->Get())) unity::Destroy(object);
        made->Reset();
    }
    for (ManagedRef* array : {&points_, &normals_, &colors_}) array->Reset();
    nextTry_ = -1e9;
    shown_ = warming_ = told_ = false;
}

}  // namespace sc::life
