#include "ui_outline.h"

#include <algorithm>

#include "il2cpp_api.h"
#include "log.h"

namespace sc::ui {
namespace {

SC_BINDINGS("ui_outline");
SC_CLASS(Shaders, "", "ShaderRuntimeLookup");  // the game's own list; Shader.Find does not know every shader
SC_METHOD(FindInList, Shaders, "static UnityEngine.Shader Find(System.String)", Obj*(Obj*));
SC_CLASS(MeshFilter, "UnityEngine", "MeshFilter");
SC_METHOD(GetMesh, MeshFilter, "UnityEngine.Mesh get_sharedMesh()", Obj*(Obj*));
SC_METHOD(PutMesh, MeshFilter, "System.Void set_sharedMesh(UnityEngine.Mesh)", void(Obj*, Obj*));
SC_CLASS(MeshClass, "UnityEngine", "Mesh");
SC_METHOD(SubMeshes, MeshClass, "System.Int32 get_subMeshCount()", int32_t(Obj*));
SC_CLASS(MeshRenderer, "UnityEngine", "MeshRenderer");
SC_CLASS(Renderer, "UnityEngine", "Renderer");
SC_METHOD(IsDrawn, Renderer, "System.Boolean get_enabled()", bool(Obj*));
SC_METHOD(PutShadows, Renderer, "System.Void set_shadowCastingMode(UnityEngine.Rendering.ShadowCastingMode)",
          void(Obj*, int32_t));
SC_METHOD(PutMaterials, Renderer, "System.Void set_sharedMaterials(UnityEngine.Material[])", void(Obj*, Obj*));
SC_CLASS(MaterialClass, "UnityEngine", "Material");
SC_CLASS(TransformClass, "UnityEngine", "Transform");
SC_METHOD(WorldScale, TransformClass, "UnityEngine.Vector3 get_lossyScale()", Vec3(Obj*));
SC_ENUM(kNoShadows, "UnityEngine.Rendering.ShadowCastingMode.Off", 0);

constexpr const char* kShader = "Sons/Outline/StructuresGhostHLSL";

// The simpler models a thing shows from afar are named ..._LOD1 and up.
bool IsFarModel(const std::string& name) {
    const size_t at = name.rfind("LOD");
    return at != name.npos && at + 3 < name.size() && name[at + 3] >= '1' && name[at + 3] <= '9';
}

}  // namespace

bool OutlineReady(std::string* error) { return sc_bindings.Resolve(error); }

Obj* Outlines::Material() {
    if (Obj* material = unity::OrNull(material_.Get())) return material;
    if (failed_) return nullptr;
    Obj* shader = FindInList(Il2CppApi::Get().NewString(kShader));
    if (!unity::Alive(shader)) shader = unity::FindShader(kShader);
    if (!unity::Alive(shader)) {
        failed_ = true;
        LOGW("outline: the game has no shader \"%s\"; nothing is outlined", kShader);
        return nullptr;
    }
    Obj* material = unity::NewMaterial(shader);
    material_.Set(material);
    unity::SetFloat(material, unity::PropertyId("_MinOutlineWidth"), pixels_);
    // The second line is a dark rim, so that the first shows on bright ground.
    unity::SetFloat(material, unity::PropertyId("_MinOutlineWidth2nd"), pixels_ * 1.5f);
    SetColor(color_);
    return material;
}

void Outlines::SetColor(Color color) {
    color_ = color;
    if (Obj* material = unity::OrNull(material_.Get())) unity::SetColor(material, unity::PropertyId("_Color"), color);
}

bool Outlines::Place(Mesh& mesh) {
    Obj* from = mesh.from.Get();
    Obj* own = mesh.own.Transform();
    if (!unity::Alive(from) || !own) return false;
    unity::SetPose(own, unity::Position(from), unity::Rotation(from));
    unity::SetLocalScale(own, WorldScale(from));
    return true;
}

void Outlines::Drop(Meshes_* meshes) {
    for (Mesh& mesh : *meshes) mesh.own.Destroy();
    meshes->clear();
}

void Outlines::Add(Obj* thing, Meshes_* out) {
    Obj* material = Material();
    if (!material) return;
    size_t room = kMostMeshes - std::min(kMostMeshes, Meshes());
    for (Obj* renderer : unity::GetComponentsInChildren(thing, MeshRenderer)) {
        if (!room) break;
        if (!unity::Alive(renderer) || !IsDrawn(renderer)) continue;
        Obj* filter = unity::GetComponent(renderer, MeshFilter);
        Obj* shape = filter ? GetMesh(filter) : nullptr;
        if (!unity::Alive(shape) || IsFarModel(unity::Name(unity::GameObjectOf(renderer)))) continue;
        Mesh mesh;
        mesh.from.Set(unity::TransformOf(renderer));
        Obj* own = mesh.own.Create("SotfCompleteOutline");
        unity::SetLayer(own, unity::Layer(renderer));
        PutMesh(unity::AddComponent(own, MeshFilter), shape);
        Obj* drawn = unity::AddComponent(own, MeshRenderer);
        PutShadows(drawn, kNoShadows);
        // One material per part of the mesh, or the other parts are not drawn.
        const auto parts = static_cast<size_t>(std::max(1, SubMeshes(shape)));
        const Il2CppApi& api = Il2CppApi::Get();
        Obj* materials = api.NewArray(MaterialClass.Get(), parts);
        for (Obj*& slot : unity::ArrayItems<Obj*>(materials)) api.WriteReference(materials, &slot, material);
        PutMaterials(drawn, materials);
        Place(mesh);
        out->push_back(std::move(mesh));
        --room;
    }
}

void Outlines::Only(std::span<Obj* const> things, int atOnce) {
    std::map<int32_t, Obj*> wanted;
    for (Obj* thing : things)
        if (unity::Alive(thing)) wanted.emplace(unity::InstanceId(thing), thing);
    std::erase_if(things_, [&](auto& known) {
        if (wanted.count(known.first)) return false;
        Drop(&known.second);
        return true;
    });
    Follow();
    for (const auto& [id, thing] : wanted) {
        if (atOnce <= 0) break;
        if (things_.count(id)) continue;
        Meshes_ meshes;
        Add(thing, &meshes);
        if (failed_) break;
        things_.emplace(id, std::move(meshes));
        --atOnce;
    }
}

void Outlines::Follow() {
    std::erase_if(things_, [](auto& known) {
        const bool gone = std::any_of(known.second.begin(), known.second.end(), [](Mesh& m) { return !Place(m); });
        if (gone) Drop(&known.second);  // the next Only makes it anew if the thing only changed
        return gone;
    });
}

void Outlines::Clear() {
    for (auto& [id, meshes] : things_) Drop(&meshes);
    things_.clear();
    if (Obj* material = unity::OrNull(material_.Get())) unity::Destroy(material);
    material_.Reset();
    failed_ = false;
}

size_t Outlines::Meshes() const {
    size_t n = 0;
    for (const auto& [id, meshes] : things_) n += meshes.size();
    return n;
}

}  // namespace sc::ui
