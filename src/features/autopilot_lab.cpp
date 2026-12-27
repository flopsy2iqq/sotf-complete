// More commands of the autopilot, to find out what a change would look like
// before anybody writes a feature for it:
//
//   global NAME ?                  what a shader variable holds now
//   global NAME X [Y Z W]          holds it at that, until "global NAME off"
//   volume CLASS FIELD VALUE...    a parameter of a volume component of its own, above the game's
//   volume off                     all of them away
//   stack CLASS FIELD              what the camera gets for it, all volumes together
//   field CLASS FIELD VALUE|?|off  a number of the nearest object of a class, held at that
//   resolution W H, resolution off what the game draws, for films larger than the screen; off gives the old one back
//   places                         the game's own list of places, with positions; seconds of the held keys
#include <windows.h>

#include <cstring>
#include <deque>
#include <vector>

#include "autopilot_tools.h"
#include "bind.h"
#include "hdrp.h"
#include "log.h"
#include "unity.h"

namespace sc::autopilot {
namespace {

SC_BINDINGS("autopilot lab");
SC_CLASS(Shader, "UnityEngine", "Shader");
SC_METHOD(SetGlobalVector, Shader, "static System.Void SetGlobalVectorImpl(System.Int32, UnityEngine.Vector4)", void(int32_t, Vec4));
SC_METHOD(GetGlobalVector, Shader, "static UnityEngine.Vector4 GetGlobalVectorImpl(System.Int32)", Vec4(int32_t));
SC_CLASS(VolumeManager, "UnityEngine.Rendering", "VolumeManager");
SC_METHOD(TheManager, VolumeManager, "static UnityEngine.Rendering.VolumeManager get_instance()", Obj*());
SC_METHOD(StackOf, VolumeManager, "UnityEngine.Rendering.VolumeStack get_stack()", Obj*(Obj*));
SC_CLASS(VolumeStack, "UnityEngine.Rendering", "VolumeStack");
SC_METHOD(OfStack, VolumeStack, "UnityEngine.Rendering.VolumeComponent GetComponent(System.Type)", Obj*(Obj*, Obj*));

SC_CLASS(GotoManager, "Sons.World", "GotoManager");
SC_FIELD(Managers, GotoManager, "static System.Collections.Generic.List<Sons.World.GotoManager> _managers", Obj*);
SC_FIELD(Locations, GotoManager, "System.Collections.Generic.List<Sons.World.GotoManager.Location> _locations", Obj*);
SC_CLASS(Location, "Sons.World", "GotoManager.Location");
SC_FIELD(PlaceId, Location, "System.String _id", Obj*);
SC_FIELD(PlacePosition, Location, "UnityEngine.Vector3 _position", Vec3);
SC_CLASS(Input, "UnityEngine.InputSystem", "InputSystem");
SC_METHOD(Settings, Input, "static UnityEngine.InputSystem.InputSettings get_settings()", Obj*());
SC_CLASS(InputSettings, "UnityEngine.InputSystem", "InputSettings");
SC_FIELD(HoldTime, InputSettings, "System.Single m_DefaultHoldTime", float);
SC_FIELD(SlowTapTime, InputSettings, "System.Single m_DefaultSlowTapTime", float);

SC_CLASS(Screen, "UnityEngine", "Screen");
SC_METHOD(ScreenWidth, Screen, "static System.Int32 get_width()", int32_t());
SC_METHOD(ScreenHeight, Screen, "static System.Int32 get_height()", int32_t());
SC_METHOD(ScreenMode, Screen, "static UnityEngine.FullScreenMode get_fullScreenMode()", int32_t());
SC_METHOD(SetResolution, Screen, "static System.Void SetResolution(System.Int32, System.Int32, UnityEngine.FullScreenMode)",
          void(int32_t, int32_t, int32_t));
SC_ENUM(kWindowed, "UnityEngine.FullScreenMode.Windowed", 3);

struct Held {
    std::string name;
    int32_t id;
    int count;
    Vec4 value;
};
struct Number_ {  // a field held at a value
    std::string name;
    ManagedRef object;
    int offset;
    std::string type;
    float value;
};
struct Part {
    std::string name;
    ManagedRef component;
};
struct Lab {
    std::vector<Held> globals;
    std::vector<Number_> fields;
    std::deque<Part> parts;
    std::deque<std::string> texts;  // the names a ClassRef points to
    std::deque<BindTable> tables;
    std::deque<ClassRef> classes;
    hdrp::OwnVolume volume;
    int32_t width = 0, height = 0, mode = 0;
    LONG_PTR style = 0;  // the game's own, while another one is set
};
Lab& L() {
    static Lab lab;
    return lab;
}

const ClassRef& ComponentClass(const std::string& name) {
    for (const ClassRef& c : L().classes)
        if (name == c.Name()) return c;
    const std::string& text = L().texts.emplace_back(name);
    std::string why;
    for (const char* ns : {"UnityEngine.Rendering.HighDefinition", "UnityEngine.Rendering", "", "Sons.Atmosphere"}) {
        ClassRef& c = L().classes.emplace_back(L().tables.emplace_back("lab"), ns, text.c_str());
        if (c.Resolve(&why)) return c;
        L().classes.pop_back();
    }
    Fail("no volume component " + name);
}

// The parameter object in a field of a component.
Obj* Parameter(Obj* component, const std::string& field) {
    const auto& api = Il2CppApi::Get();
    FieldInfo info{};
    std::string why;
    if (!api.FindField(api.ClassOf(component), field.c_str(), nullptr, false, &info, &why)) Fail(why);
    Obj* p = *reinterpret_cast<Obj**>(reinterpret_cast<uint8_t*>(component) + info.offset);
    if (!p) Fail(field + " is empty");
    return p;
}
std::string KindOf(Obj* parameter) {
    const auto& api = Il2CppApi::Get();
    FieldInfo info{};
    std::string why;
    if (!api.FindField(api.ClassOf(parameter), "m_Value", nullptr, false, &info, &why)) Fail(why);
    return api.ClassName(info.type);
}
std::string Text(Obj* p) {
    const std::string kind = KindOf(p);
    if (kind == "Single") return Fixed(hdrp::Value<float>(p), 3);
    if (kind == "Boolean") return hdrp::Value<bool>(p) ? "true" : "false";
    if (kind == "Color") {
        const Color c = hdrp::Value<Color>(p);
        return Fixed(c.r, 3) + " " + Fixed(c.g, 3) + " " + Fixed(c.b, 3) + " " + Fixed(c.a, 3);
    }
    if (kind == "Vector4") {
        const Vec4 c = hdrp::Value<Vec4>(p);
        return Fixed(c.x, 3) + " " + Fixed(c.y, 3) + " " + Fixed(c.z, 3) + " " + Fixed(c.w, 3);
    }
    if (Il2CppApi::Get().ValueSize(Il2CppApi::Get().ClassOf(p)) == 0) return kind;
    try {
        return std::to_string(hdrp::Value<int32_t>(p));
    } catch (const std::exception&) {
        return "a " + kind;
    }
}

bool Global(const Args& a, const Frame&, const Step&) {
    const int32_t id = unity::PropertyId(a[0].c_str());
    std::erase_if(L().globals, [&](const Held& h) { return h.id == id; });
    if (a.size() < 2 || a[1] == "?") {
        const Vec4 v = GetGlobalVector(id);
        LOGI("autopilot:   %s = %.4f, as a vector %.4f %.4f %.4f %.4f", a[0].c_str(), unity::GetGlobalFloat(id), v.x, v.y,
             v.z, v.w);
        return true;
    }
    if (Same(a[1], "off")) return true;
    Held h{a[0], id, static_cast<int>(a.size()) - 1, {}};
    float* to[] = {&h.value.x, &h.value.y, &h.value.z, &h.value.w};
    for (int i = 0; i < h.count; ++i) *to[i] = Number(a[static_cast<size_t>(i) + 1]);
    L().globals.push_back(h);
    return true;
}

bool Volume(const Args& a, const Frame& f, const Step&) {
    if (Same(a[0], "off")) {
        L().volume.Destroy();
        L().parts.clear();
        return true;
    }
    if (a.size() < 3) Fail("volume CLASS FIELD VALUE");
    if (!L().volume) {
        L().parts.clear();
        if (!L().volume.Create("sotf-complete lab", 5, f.camera)) return false;
        L().volume.SetWeight(1);
    }
    Obj* component = nullptr;
    for (const Part& p : L().parts)
        if (p.name == a[0]) component = p.component.Get();
    if (!component) {
        component = L().volume.Add(ComponentClass(a[0]));
        if (!component) Fail("the component could not be made");
        Part& p = L().parts.emplace_back();
        p.name = a[0];
        p.component.Set(component);
    }
    Obj* p = Parameter(component, a[1]);
    const std::string kind = KindOf(p);
    const auto n = [&](size_t i) { return i < a.size() ? Number(a[i]) : 1.0f; };
    if (Same(a[2], "off")) hdrp::ClearOverride(p);
    else if (kind == "Single") hdrp::Override(p, n(2));
    else if (kind == "Boolean") hdrp::Override(p, Same(a[2], "true") || Same(a[2], "on") || a[2] == "1");
    else if (kind == "Color") hdrp::Override(p, Color{n(2), n(3), n(4), n(5)});
    else if (kind == "Vector4") hdrp::Override(p, Vec4{n(2), n(3), n(4), a.size() > 5 ? n(5) : 0});
    else hdrp::Override(p, static_cast<int32_t>(n(2)));
    return true;
}

bool Stack(const Args& a, const Frame&, const Step&) {
    Obj* manager = TheManager();
    Obj* stack = manager ? StackOf(manager) : nullptr;
    Obj* component = stack ? OfStack(stack, ComponentClass(a[0]).Type()) : nullptr;
    if (!component) Fail("the camera has no " + a[0]);
    for (size_t i = 1; i < a.size(); ++i)
        LOGI("autopilot:   %s.%s = %s", a[0].c_str(), a[i].c_str(), Text(Parameter(component, a[i])).c_str());
    return true;
}

void Write(const Number_& n) {
    Obj* o = n.object.Get();
    if (!unity::Alive(o)) return;
    uint8_t* at = reinterpret_cast<uint8_t*>(o) + n.offset;
    if (n.type == "Single") std::memcpy(at, &n.value, 4);
    else if (n.type == "Boolean") *at = n.value != 0;
    else if (n.type == "Int32") {
        const int32_t v = static_cast<int32_t>(n.value);
        std::memcpy(at, &v, 4);
    }
}

bool Field(const Args& a, const Frame& f, const Step&) {
    const std::string name = a[0] + "." + a[1];
    std::erase_if(L().fields, [&](const Number_& n) { return n.name == name; });
    if (Same(a[2], "off")) return true;
    const std::vector<Found> found = Nearest(a[0], f.cameraPos, 1);
    if (found.empty()) Fail("there is no " + a[0]);
    const auto& api = Il2CppApi::Get();
    FieldInfo info{};
    std::string why;
    if (!api.FindField(api.ClassOf(found[0].object), a[1].c_str(), nullptr, false, &info, &why)) Fail(why);
    Number_ n;
    n.name = name;
    n.offset = info.offset;
    n.type = api.ClassName(info.type);
    if (n.type != "Single" && n.type != "Boolean" && n.type != "Int32") Fail(name + " is a " + n.type);
    const uint8_t* at = reinterpret_cast<const uint8_t*>(found[0].object) + n.offset;
    float now = 0;
    if (n.type == "Single") std::memcpy(&now, at, 4);
    else if (n.type == "Boolean") now = *at;
    else {
        int32_t v = 0;
        std::memcpy(&v, at, 4);
        now = static_cast<float>(v);
    }
    LOGI("autopilot:   %s was %.4f (%s)", name.c_str(), now, found[0].name.c_str());
    if (a[2] == "?") return true;
    n.value = Number(a[2]);
    n.object.Set(found[0].object);
    Write(n);
    L().fields.push_back(std::move(n));
    return true;
}

bool Places(const Args&, const Frame&, const Step&) {
    for (Obj* manager : unity::ListItems(Managers.Get()))
        for (Obj* place : unity::ListItems(Locations.Get(manager))) {
            const Vec3 at = PlacePosition.Get(place);
            LOGI("autopilot:   place %s %.1f %.1f %.1f", Il2CppApi::Get().StringText(PlaceId.Get(place)).c_str(), at.x, at.y,
                 at.z);
        }
    if (Obj* s = Settings())
        LOGI("autopilot:   a held key counts after %.2f s, a slow tap after %.2f s", HoldTime.Get(s), SlowTapTime.Get(s));
    return true;
}

HWND GameWindow() {
    HWND found = nullptr;
    EnumWindows(
        [](HWND window, LPARAM to) -> BOOL {
            DWORD process = 0;
            wchar_t name[32]{};
            GetWindowThreadProcessId(window, &process);
            GetClassNameW(window, name, 32);
            if (process != GetCurrentProcessId() || std::wcscmp(name, L"UnityWndClass")) return TRUE;
            *reinterpret_cast<HWND*>(to) = window;
            return FALSE;
        },
        reinterpret_cast<LPARAM>(&found));
    return found;
}
void OldResolution() {
    if (!L().width) return;
    if (HWND window = GameWindow(); window && L().style) SetWindowLongPtrW(window, GWL_STYLE, L().style);
    SetResolution(L().width, L().height, L().mode);
    L().width = 0;
    L().style = 0;
}
// The game saves the resolution when it closes, so a script has to end with "off".
bool Resolution(const Args& a, const Frame&, const Step& s) {
    if (Same(a[0], "off")) {
        if (s.first) OldResolution();
        return !s.first;
    }
    if (a.size() < 2) Fail("a width and a height");
    const auto w = static_cast<int32_t>(Number(a[0])), h = static_cast<int32_t>(Number(a[1]));
    if (w < 640 || h < 360 || w > 7680 || h > 4320) Fail("640 x 360 to 7680 x 4320");
    if (s.first) {
        if (!L().width) {
            L().width = ScreenWidth();
            L().height = ScreenHeight();
            L().mode = ScreenMode();
            LOGI("autopilot:   it was %d x %d, mode %d", L().width, L().height, L().mode);
        }
        SetResolution(w, h, kWindowed);
        s.retryAt = 1;
        return false;
    }
    // Windows keeps a window with a frame within the screen. One without may be larger.
    if (ScreenWidth() != w && s.elapsed > s.retryAt) {
        s.retryAt = s.elapsed + 2;
        HWND window = GameWindow();
        if (!window) Fail("the game's window was not found");
        if (!L().style) L().style = GetWindowLongPtrW(window, GWL_STYLE);
        SetWindowLongPtrW(window, GWL_STYLE, WS_POPUP | WS_VISIBLE);
        SetWindowPos(window, nullptr, 0, 0, w, h, SWP_NOZORDER | SWP_FRAMECHANGED);
    }
    s.note = "it stays at " + std::to_string(ScreenWidth()) + " x " + std::to_string(ScreenHeight());
    return ScreenWidth() == w && ScreenHeight() == h;
}

}  // namespace

bool LabReady(std::string* error) { return sc_bindings.Resolve(error); }

std::vector<MoreCommand> LabCommands() {
    return {
        {"global", 1, 5, 5, false, &Global, "global NAME ?|off|X [Y Z W]"},
        {"volume", 1, 6, 10, true, &Volume, "volume CLASS FIELD VALUE..., volume off"},
        {"stack", 2, 20, 5, true, &Stack, "stack CLASS FIELD..."},
        {"resolution", 1, 2, 10, false, &Resolution, "resolution W H, resolution off"},
        {"places", 0, 0, 5, true, &Places, "places"},
        {"field", 3, 3, 10, true, &Field, "field CLASS FIELD ?|off|VALUE"},
    };
}

void KeepLab() {
    for (const Held& h : L().globals) {
        if (h.count == 1) unity::SetGlobalFloat(h.id, h.value.x);
        else SetGlobalVector(h.id, h.value);
    }
    for (const Number_& n : L().fields) Write(n);
}

void ForgetLab() {
    L().globals.clear();
    L().fields.clear();
    L().volume.Destroy();
    L().parts.clear();
    OldResolution();
}

}  // namespace sc::autopilot
