#include "build_outline.h"

#include <algorithm>
#include <tuple>

#include "bind.h"
#include "log.h"

namespace sc::build {
namespace {

SC_BINDINGS("building: outline");
SC_CLASS(ShaderLookup, "", "ShaderRuntimeLookup");
SC_METHOD(LookupShader, ShaderLookup, "static UnityEngine.Shader Find(System.String)", Obj*(Obj*));
SC_CLASS(Material, "UnityEngine", "Material");
SC_METHOD(EnablePass, Material, "System.Void SetShaderPassEnabled(System.String, System.Boolean)",
          void(Obj*, Obj*, bool));
SC_CLASS(Renderer, "UnityEngine", "Renderer");
SC_CLASS(MeshRenderer, "UnityEngine", "MeshRenderer");
SC_METHOD(RendererEnabled, Renderer, "System.Boolean get_enabled()", bool(Obj*));
SC_METHOD(EnableRenderer, Renderer, "System.Void set_enabled(System.Boolean)", void(Obj*, bool));
SC_METHOD(SetMaterials, Renderer, "System.Void set_sharedMaterials(UnityEngine.Material[])", void(Obj*, Obj*));
SC_METHOD(GetShadows, Renderer, "UnityEngine.Rendering.ShadowCastingMode get_shadowCastingMode()", int32_t(Obj*));
SC_METHOD(SetShadows, Renderer, "System.Void set_shadowCastingMode(UnityEngine.Rendering.ShadowCastingMode)",
          void(Obj*, int32_t));
SC_ENUM(kNoShadow, "UnityEngine.Rendering.ShadowCastingMode.Off", 0);
SC_ENUM(kOnlyShadow, "UnityEngine.Rendering.ShadowCastingMode.ShadowsOnly", 3);
SC_METHOD(SetMotion, Renderer,
          "System.Void set_motionVectorGenerationMode(UnityEngine.MotionVectorGenerationMode)", void(Obj*, int32_t));
SC_ENUM(kCameraMotion, "UnityEngine.MotionVectorGenerationMode.Camera", 0);
SC_METHOD(InStaticBatch, Renderer, "System.Boolean get_isPartOfStaticBatch()", bool(Obj*));
SC_CLASS(MeshFilter, "UnityEngine", "MeshFilter");
SC_METHOD(GetMesh, MeshFilter, "UnityEngine.Mesh get_sharedMesh()", Obj*(Obj*));
SC_METHOD(SetMesh, MeshFilter, "System.Void set_sharedMesh(UnityEngine.Mesh)", void(Obj*, Obj*));
SC_CLASS(Mesh, "UnityEngine", "Mesh");
SC_METHOD(SubMeshes, Mesh, "System.Int32 get_subMeshCount()", int32_t(Obj*));
SC_CLASS(LodGroup, "UnityEngine", "LODGroup");
SC_METHOD(GetLods, LodGroup, "UnityEngine.LOD[] GetLODs()", Obj*(Obj*));
SC_CLASS(Lod, "UnityEngine", "LOD");
SC_FIELD(LodRenderers, Lod, "UnityEngine.Renderer[] renderers", Obj*);
SC_CLASS(Screen, "UnityEngine", "Screen");
SC_METHOD(ScreenHeight, Screen, "static System.Int32 get_height()", int32_t());
SC_CLASS(Transform, "UnityEngine", "Transform");
SC_METHOD(WorldScale, Transform, "UnityEngine.Vector3 get_lossyScale()", Vec3(Obj*));
SC_METHOD(SiblingIndex, Transform, "System.Int32 GetSiblingIndex()", int32_t(Obj*));
SC_CLASS(StructureElement, "Construction", "StructureElement");
SC_FIELD(ProfileOf, StructureElement, "Construction.ElementProfile _profile", Obj*);
SC_CLASS(ElementProfile, "Construction", "ElementProfile");
SC_FIELD(ProfileFlags, ElementProfile, "Construction.ElementProfile.ProfileFlags _profileFlags", int32_t);
SC_ENUM(kIsCombinedLodSub, "Construction.ElementProfile.ProfileFlags.IsCombinedLodSub", 4);
SC_ENUM(kIsCombinedLod, "Construction.ElementProfile.ProfileFlags.IsCombinedLod", 8);

constexpr const char* kLineShader = "Sons/Outline/StructuresGhostHLSL";
constexpr const char* kTintShader = "HDRP/Unlit";
constexpr size_t kMostParts = 48;       // a shelf has a dozen; a palace would cost more than it shows
constexpr int32_t kMostSubMeshes = 8;
constexpr float kNearer = 0.05f;        // metres towards the eye
constexpr float kMostNearer = 0.04f;    // and no more than this share of the way
constexpr float kLinesOfScreen = 1080;  // a line's width is meant for; it grows on finer screens
constexpr size_t kLodSize = 16;         // UnityEngine.LOD: two floats and the array

struct Ids {
    int32_t color, width, minWidth, color2, width2, minWidth2;
    int32_t unlit, surface, blend, src, dst, alphaSrc, alphaDst, zwrite, zwriteT, ztest, ztestT, cull, cullT;
};
const Ids& P() {
    static const Ids ids = [] {
        const auto id = unity::PropertyId;
        return Ids{id("_Color"),        id("_OutlineWidth"),    id("_MinOutlineWidth"), id("_Color2nd"),
                   id("_OutlineWidth2nd"), id("_MinOutlineWidth2nd"), id("_UnlitColor"),  id("_SurfaceType"),
                   id("_BlendMode"),    id("_SrcBlend"),        id("_DstBlend"),        id("_AlphaSrcBlend"),
                   id("_AlphaDstBlend"), id("_ZWrite"),         id("_TransparentZWrite"),
                   id("_ZTestDepthEqualForOpaque"), id("_ZTestTransparent"), id("_CullMode"),
                   id("_TransparentCullMode")};
    }();
    return ids;
}

Obj* ShaderNamed(const char* name) {
    Obj* shader = unity::OrNull(LookupShader(Il2CppApi::Get().NewString(name)));
    return shader ? shader : unity::FindShader(name);
}

}  // namespace

bool OutlineReady(std::string* error) { return unity::Ready(error) && sc_bindings.Resolve(error); }

namespace {
int32_t FlagsOf(Obj* piece) {
    Obj* element = unity::GetComponent(piece, StructureElement);
    Obj* profile = element ? unity::OrNull(ProfileOf.Get(element)) : nullptr;
    return profile ? ProfileFlags.Get(profile) : 0;
}
}  // namespace

bool SharesItsMesh(Obj* piece) { return FlagsOf(piece) & (kIsCombinedLod | kIsCombinedLodSub); }

Obj* VisibleRoot(Obj* piece) {
    Obj* own = unity::TransformOf(piece);
    const int32_t flags = FlagsOf(piece);
    if (!(flags & (kIsCombinedLod | kIsCombinedLodSub))) return own;
    // The first log of the wall holds a group, and in it the picture of every
    // log, in the order of the logs. The far view, one mesh for all of them,
    // comes after those.
    Obj* first = flags & kIsCombinedLod ? own : unity::Child(unity::Parent(own), 0);
    Obj* group = first && unity::ChildCount(first) > 0 ? unity::Child(first, 0) : nullptr;
    const int32_t index = flags & kIsCombinedLod ? 0 : SiblingIndex(own);
    return group && index < unity::ChildCount(group) ? unity::Child(group, index) : own;
}

float Brightness(const Frame& frame) { return frame.inCave || frame.night ? 0.45f : 1.0f; }

bool PieceOutline::Materials() {
    if (unity::Alive(line_.Get()) && unity::Alive(tint_.Get())) return true;
    Obj* lineShader = ShaderNamed(kLineShader);
    Obj* tintShader = ShaderNamed(kTintShader);
    if (!lineShader || !tintShader) {
        LOG_LIMITED(Warn, 1, "building: the game has no shader %s, nothing is outlined",
                    lineShader ? kTintShader : kLineShader);
        return false;
    }
    Obj* line = unity::NewMaterial(lineShader);
    line_.Set(line);
    unity::SetFloat(line, P().width, 0);
    unity::SetFloat(line, P().width2, 0);

    Obj* tint = unity::NewMaterial(tintShader);
    tint_.Set(tint);
    // What the editor's inspector does for "surface type: transparent".
    unity::SetFloat(tint, P().surface, 1);
    unity::SetFloat(tint, P().blend, 0);
    unity::SetFloat(tint, P().src, 1);        // One: the shader multiplies with alpha itself
    unity::SetFloat(tint, P().dst, 10);       // OneMinusSrcAlpha
    unity::SetFloat(tint, P().alphaSrc, 1);
    unity::SetFloat(tint, P().alphaDst, 10);
    unity::SetFloat(tint, P().zwrite, 0);
    unity::SetFloat(tint, P().zwriteT, 0);
    unity::SetFloat(tint, P().ztest, 4);      // LessEqual
    unity::SetFloat(tint, P().ztestT, 4);
    unity::SetFloat(tint, P().cull, 2);       // the back is not drawn
    unity::SetFloat(tint, P().cullT, 2);
    unity::SetKeyword(tint, "_SURFACE_TYPE_TRANSPARENT", true);
    unity::SetRenderQueue(tint, 3000);
    // No trace in the depth or the motion of the picture.
    for (const char* pass : {"MOTIONVECTORS", "DepthForwardOnly", "SHADOWCASTER", "DistortionVectors"})
        EnablePass(tint, Il2CppApi::Get().NewString(pass), false);
    lineArrays_.clear();
    tintArrays_.clear();
    return true;
}

Obj* PieceOutline::ArrayOf(std::vector<ManagedRef>& arrays, Obj* material, int32_t count) {
    const auto n = static_cast<size_t>(std::clamp(count, 1, kMostSubMeshes));
    if (arrays.size() < n) arrays.resize(n);
    ManagedRef& ref = arrays[n - 1];
    if (!ref) {
        Obj* array = Il2CppApi::Get().NewArray(Material.Get(), n);
        for (Obj*& slot : unity::ArrayItems<Obj*>(array)) Il2CppApi::Get().WriteReference(array, &slot, material);
        ref.Set(array);
    }
    return ref.Get();
}

void PieceOutline::Copy(Obj* renderer) {
    Obj* filter = unity::GetComponent(renderer, MeshFilter);
    Obj* mesh = filter ? unity::OrNull(GetMesh(filter)) : nullptr;
    if (!mesh || used_ >= kMostParts) return;
    if (used_ == parts_.size()) parts_.emplace_back();
    Part& part = parts_[used_];
    const int32_t layer = unity::Layer(renderer);
    const auto make = [&](unity::OwnObject& object, ManagedRef& ownFilter, ManagedRef& ownRenderer, const char* name,
                          Obj* materials) {
        if (!object) {
            Obj* go = object.Create(name);
            unity::SetActive(go, false);
            ownFilter.Set(unity::AddComponent(go, MeshFilter));
            Obj* r = unity::AddComponent(go, MeshRenderer);
            ownRenderer.Set(r);
            SetShadows(r, kNoShadow);
            SetMotion(r, kCameraMotion);
        }
        SetMesh(ownFilter.Get(), mesh);
        SetMaterials(ownRenderer.Get(), materials);
        unity::SetLayer(object.Get(), layer);
    };
    const int32_t count = SubMeshes(mesh);
    make(part.line, part.lineFilter, part.lineRenderer, "sotf-complete outline",
         ArrayOf(lineArrays_, line_.Get(), count));
    make(part.tint, part.tintFilter, part.tintRenderer, "sotf-complete tint",
         ArrayOf(tintArrays_, tint_.Get(), count));
    part.source.Set(unity::TransformOf(renderer));
    ++used_;
}

bool PieceOutline::Set(Obj* piece) {
    if (!unity::Alive(piece)) return false;
    const int32_t id = unity::InstanceId(piece);
    if (id == id_) return used_ > 0;
    Hide();
    used_ = 0;
    id_ = id;
    if (!Materials()) return false;
    Obj* root = VisibleRoot(piece);
    // Of several pictures for several distances only the nearest is copied.
    std::vector<Obj*> farther;
    for (Obj* group : unity::GetComponentsInChildren(root, LodGroup)) {
        const auto lods = unity::RawArray(GetLods(group), kLodSize);
        std::vector<Obj*> nearest;
        for (size_t at = 0; at + kLodSize <= lods.size(); at += kLodSize)
            for (Obj* r : unity::ArrayItems<Obj*>(*LodRenderers.In(lods.data() + at))) {
                if (at == 0) nearest.push_back(r);
                else if (std::find(nearest.begin(), nearest.end(), r) == nearest.end()) farther.push_back(r);
            }
    }
    for (Obj* renderer : unity::GetComponentsInChildren(root, MeshRenderer)) {
        LOGD("building: %s: enabled %d, shadows %d, static %d, for afar %d", unity::Name(renderer).c_str(),
             RendererEnabled(renderer), GetShadows(renderer), InStaticBatch(renderer),
             std::find(farther.begin(), farther.end(), renderer) != farther.end());
        // The mesh of a static batch is that of the whole neighbourhood.
        if (RendererEnabled(renderer) && GetShadows(renderer) != kOnlyShadow && !InStaticBatch(renderer) &&
            std::find(farther.begin(), farther.end(), renderer) == farther.end())
            Copy(renderer);
    }
    if (!used_) id_ = 0;  // a wall just built has no picture yet: ask again
    return used_ > 0;
}

void PieceOutline::Draw(Vec3 camera, Color line, float width, Color tint) {
    if (!used_ || !Materials()) return Hide();
    const bool lineOn = width > 0.05f, tintOn = tint.a > 0.002f;
    if (lineOn) {
        Obj* m = line_.Get();
        const float finer = std::max(static_cast<float>(ScreenHeight()) / kLinesOfScreen, 1.0f);
        unity::SetColor(m, P().color, line);
        unity::SetFloat(m, P().minWidth, width * finer);
        unity::SetFloat(m, P().minWidth2, (width + 0.75f) * finer);
        unity::SetColor(m, P().color2, {0, 0, 0, 1});
    }
    if (tintOn) unity::SetColor(tint_.Get(), P().unlit, tint);
    for (size_t i = 0; i < used_; ++i) {
        Part& part = parts_[i];
        if (Obj* source = unity::OrNull(part.source.Get())) {
            part.position = unity::Position(source);
            part.rotation = unity::Rotation(source);
            part.scale = WorldScale(source);
        }
        const Vec3 way = part.position - camera;
        const float nearer = 1 - std::min(kNearer / std::max(Length(way), 0.01f), kMostNearer);
        for (const auto& [object, on, was] : {std::tuple<const unity::OwnObject&, bool, bool>{part.line, lineOn, lineOn_},
                                              {part.tint, tintOn, tintOn_}}) {
            Obj* transform = object.Transform();
            if (!transform) continue;
            if (on) {
                unity::SetPose(transform, camera + way * nearer, part.rotation);
                unity::SetLocalScale(transform, part.scale * nearer);
            }
            if (on != was || !shown_) unity::SetActive(object.Get(), on);
        }
    }
    shown_ = true;
    lineOn_ = lineOn;
    tintOn_ = tintOn;
}

void PieceOutline::Hide() {
    if (shown_)
        for (size_t i = 0; i < used_; ++i) {
            unity::SetActive(parts_[i].line.Get(), false);
            unity::SetActive(parts_[i].tint.Get(), false);
        }
    shown_ = lineOn_ = tintOn_ = false;
}

void PieceOutline::Destroy() {
    for (Part& part : parts_) {
        part.line.Destroy();
        part.tint.Destroy();
    }
    parts_.clear();
    unity::Destroy(line_.Get());
    unity::Destroy(tint_.Get());
    line_.Reset();
    tint_.Reset();
    lineArrays_.clear();
    tintArrays_.clear();
    used_ = 0;
    id_ = 0;
    shown_ = lineOn_ = tintOn_ = false;
}

}  // namespace sc::build
