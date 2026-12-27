#pragma once
// Menus for the fake game: GameObjects with children in an order, copies that
// bring everything along (also the lists and events inside of components, as
// Unity's do), and components that wake up when they are first shown.
//
// FakeGame knows objects but no such trees. A UiFake takes the calls about
// GameObjects over; every object of the test has to be made with it then.
#include <algorithm>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "fake_game.h"
#include "il2cpp_api.h"
#include "runner.h"

namespace sc_test {

class UiFake {
public:
    struct Node {
        Obj* go = nullptr;
        Obj* transform = nullptr;
        std::string name;
        bool active = true, awake = false;
        Node* parent = nullptr;
        std::vector<Node*> kids;
        std::vector<Obj*> parts;
    };

    FakeGame& game;
    int woken = 0;                             // components that ran their Awake
    std::map<std::string, int> wokenByClass;
    int32_t scene = 1;

    explicit UiFake(FakeGame& g) : game(g) {
        for (const auto& [cls, parent] : std::vector<std::pair<const char*, const char*>>{
                 {"UnityEngine.UI.Selectable", "UnityEngine.MonoBehaviour"},
                 {"UnityEngine.UI.Graphic", "UnityEngine.MonoBehaviour"},
                 {"UnityEngine.UI.Button", "UnityEngine.UI.Selectable"},
                 {"UnityEngine.UI.Slider", "UnityEngine.UI.Selectable"},
                 {"UnityEngine.UI.Image", "UnityEngine.UI.Graphic"},
                 {"UnityEngine.UI.RawImage", "UnityEngine.UI.Graphic"},
                 {"UnityEngine.UI.ScrollRect", "UnityEngine.MonoBehaviour"},
                 {"UnityEngine.UI.LayoutElement", "UnityEngine.MonoBehaviour"},
                 {"UnityEngine.Localization.Components.LocalizeStringEvent", "UnityEngine.MonoBehaviour"},
                 {"UnityEngine.Localization.PropertyVariants.GameObjectLocalizer", "UnityEngine.MonoBehaviour"},
                 {"TMPro.TMP_Text", "UnityEngine.UI.Graphic"},
                 {"TMPro.TextMeshProUGUI", "TMPro.TMP_Text"},
                 {"TMPro.TMP_Dropdown", "UnityEngine.UI.Selectable"},
                 {"Sons.UiElements.SonsDropdown", "TMPro.TMP_Dropdown"},
                 {"Sons.UiElements.SonsSlider", "UnityEngine.UI.Slider"},
             })
            Derive(cls, parent);
        Handlers();
    }
    // The features put everything back while there still is a menu.
    ~UiFake() { sc::runner::ForgetForTest(); }

    void Derive(const char* cls, const char* parent) {
        for (const char* c : {parent, cls})
            if (!Fake()->findClass(c)) game.New(c);  // makes the class known
        game.SetParent(cls, parent);
    }

    // ---- Building
    Node* Make(const std::string& name, Node* parent, const std::vector<std::string>& parts = {}, bool active = true) {
        Node* n = NewNode(name, active);
        n->transform = Part(n, "UnityEngine.RectTransform");
        for (const std::string& c : parts) Part(n, c);
        Hang(n, parent);
        return n;
    }
    Obj* Part(Node* n, const std::string& cls) {
        Obj* c = game.New(cls);
        game.Set(c, "enabled", true);
        n->parts.push_back(c);
        owner_[c] = n;
        return c;
    }
    // A managed object inside of a component: an event, a list. Copied with it.
    Obj* Plain(const std::string& cls) {
        if (!Fake()->findClass(cls.c_str())) game.New(cls);
        Obj* o = sc::Il2CppApi::Get().NewObject(reinterpret_cast<sc::Il2CppClass*>(Fake()->findClass(cls.c_str())));
        plain_.insert(o);
        return o;
    }
    Obj* List(const std::vector<Obj*>& items) {
        Obj* list = game.List(items);
        lists_.insert(list);
        return list;
    }

    // ---- Looking
    Node* Of(Obj* object) {
        if (const auto it = owner_.find(object); it != owner_.end()) return it->second;
        return nullptr;
    }
    static Node* Child(Node* at, const std::string& path) {
        std::string rest = path;
        while (at && !rest.empty()) {
            const size_t slash = rest.find('/');
            const std::string part = rest.substr(0, slash);
            rest = slash == rest.npos ? "" : rest.substr(slash + 1);
            Node* next = nullptr;
            for (Node* k : at->kids)
                if (k->name == part && !next) next = k;
            at = next;
        }
        return at;
    }
    Obj* Get(Node* n, const std::string& cls) {
        if (!n) return nullptr;
        for (Obj* c : n->parts)
            if (game.Alive(c) && Is(c, cls)) return c;
        return nullptr;
    }
    // The first one in the tree, the node itself included.
    Obj* Below(Node* n, const std::string& cls) {
        if (!n) return nullptr;
        if (Obj* c = Get(n, cls)) return c;
        for (Node* k : n->kids)
            if (Obj* c = Below(k, cls)) return c;
        return nullptr;
    }
    bool Shown(const Node* n) const {
        for (; n; n = n->parent)
            if (!n->active) return false;
        return true;
    }
    std::string TextOf(Obj* tmp) { return sc::Il2CppApi::Get().StringText(game.Get<Obj*>(tmp, "text")); }
    size_t Count() const { return nodes_.size(); }
    std::vector<Node*> Roots() const {
        std::vector<Node*> out;
        for (const auto& n : nodes_)
            if (!n->parent) out.push_back(n.get());
        return out;
    }
    void Remove(Node* n) {
        for (Node* k : std::vector<Node*>(n->kids)) Remove(k);
        if (n->parent) std::erase(n->parent->kids, n);
        for (Obj* c : n->parts) game.Kill(c), owner_.erase(c);
        game.Kill(n->go);
        owner_.erase(n->go);
        std::erase_if(nodes_, [n](const auto& p) { return p.get() == n; });
    }
    void SetActive(Node* n, bool active) {
        n->active = active;
        if (active && Shown(n)) Wake(n);
    }

private:
    bool Is(Obj* o, const std::string& cls) const {
        FakeClass* c = Fake()->findClass(cls.c_str());
        return c && sc::Il2CppApi::Get().IsA(o, reinterpret_cast<sc::Il2CppClass*>(c));
    }
    bool Is(Obj* o, FakeClass* c) const {
        return sc::Il2CppApi::Get().IsA(o, reinterpret_cast<sc::Il2CppClass*>(c));
    }
    Node* NewNode(const std::string& name, bool active) {
        nodes_.push_back(std::make_unique<Node>());
        Node* n = nodes_.back().get();
        n->go = game.New("UnityEngine.GameObject");
        n->name = name;
        n->active = active;
        owner_[n->go] = n;
        return n;
    }
    void Hang(Node* n, Node* parent) {
        if (n->parent) std::erase(n->parent->kids, n);
        n->parent = parent;
        if (parent) parent->kids.push_back(n);
        if (Shown(n)) Wake(n);
    }
    void Wake(Node* n) {
        if (!n->active) return;
        if (!n->awake) {
            n->awake = true;
            for (Obj* c : n->parts) {
                ++woken;
                ++wokenByClass[Fake()->className(Fake()->objectClass(reinterpret_cast<FakeObject*>(c)))];
            }
        }
        for (Node* k : n->kids) Wake(k);
    }

    // ---- Copies
    using Pairs = std::map<Obj*, Obj*>;
    Node* CopyTree(Node* from, Node* parent, Pairs* pairs) {
        Node* n = NewNode(from->name + (parent || !pairs->empty() ? "" : "(Clone)"), from->active);
        (*pairs)[from->go] = n->go;
        for (Obj* c : from->parts) {
            Obj* made = Part(n, Fake()->className(Fake()->objectClass(reinterpret_cast<FakeObject*>(c))));
            if (c == from->transform) n->transform = made;
            (*pairs)[c] = made;
        }
        n->parent = parent;
        if (parent) parent->kids.push_back(n);
        for (Node* k : from->kids) CopyTree(k, n, pairs);
        return n;
    }
    static constexpr size_t kFirst = 0x18, kEnd = 0x4000;
    Obj* CopyOf(Obj* value, Pairs* pairs) {
        if (!value) return value;
        if (const auto it = pairs->find(value); it != pairs->end()) return it->second;
        if (lists_.count(value)) {
            std::vector<Obj*> items;
            for (Obj* o : sc::unity::ListItems(value)) items.push_back(CopyOf(o, pairs));
            return (*pairs)[value] = List(items);
        }
        if (plain_.count(value)) {
            Obj* made = Plain(Fake()->className(Fake()->objectClass(reinterpret_cast<FakeObject*>(value))));
            (*pairs)[value] = made;
            CopyFields(value, made, 0x10, pairs);
            return made;
        }
        return value;
    }
    void CopyFields(Obj* from, Obj* to, size_t first, Pairs* pairs) {
        for (size_t at = first; at < kEnd; at += 8) {
            const uint64_t v = *reinterpret_cast<uint64_t*>(reinterpret_cast<uint8_t*>(from) + at);
            if (v) *reinterpret_cast<uint64_t*>(reinterpret_cast<uint8_t*>(to) + at) =
                       reinterpret_cast<uint64_t>(CopyOf(reinterpret_cast<Obj*>(v), pairs));
        }
    }
    template <class T>
    void CopyProperty(Obj* from, Obj* to, const char* name) {
        game.Set(to, name, game.Get<T>(from, name));
    }
    Node* Copy(Node* from, Node* parent) {
        Pairs pairs;
        Node* made = CopyTree(from, nullptr, &pairs);
        for (const auto& [a, b] : Pairs(pairs)) {
            if (!Of(a)) continue;
            CopyFields(a, b, kFirst, &pairs);
            for (const char* p : {"text", "sprite", "texture"}) CopyProperty<Obj*>(a, b, p);
            for (const char* p : {"color", "uvRect"}) CopyProperty<sc::Color>(a, b, p);
            for (const char* p : {"anchorMin", "anchorMax", "pivot", "anchoredPosition", "sizeDelta"})
                CopyProperty<sc::Vec2>(a, b, p);
            for (const char* p : {"fontSize", "alpha"}) CopyProperty<float>(a, b, p);
        }
        made->name = from->name + "(Clone)";
        Hang(made, parent);
        return made;
    }

    // ---- What Unity does
    void Handlers() {
        const auto type = [](Call& c, int i) { return Fake()->typeClass(reinterpret_cast<FakeObject*>(c.Arg<Obj*>(i))); };
        const auto text = [](Obj* s) { return sc::Il2CppApi::Get().StringText(s); };
        const auto array = [](const std::vector<Obj*>& items) {
            const sc::Il2CppApi& api = sc::Il2CppApi::Get();
            Obj* a = api.NewArray(reinterpret_cast<sc::Il2CppClass*>(Fake()->findClass("UnityEngine.Object")), items.size());
            std::copy(items.begin(), items.end(), reinterpret_cast<Obj**>(api.ArrayData(a)));
            return a;
        };
        const std::string go = "UnityEngine.GameObject::", tr = "UnityEngine.Transform::", ob = "UnityEngine.Object::";
        const auto kill = [this](Call& c) {
            Obj* o = c.Arg<Obj*>(0);
            Node* n = Of(o);
            if (n && n->go == o) {
                Remove(n);
            } else if (n) {
                std::erase(n->parts, o);
                owner_.erase(o);
                game.Kill(o);
            } else {
                game.Kill(o);
            }
        };
        game.On(ob + "Destroy", kill);
        game.On(ob + "DestroyImmediate", kill);
        game.On(ob + "Instantiate", [this](Call& c) {
            Node* from = Of(c.Arg<Obj*>(0));
            c.Return(from ? Copy(from, c.count > 1 ? Of(c.Arg<Obj*>(1)) : nullptr)->go : static_cast<Obj*>(nullptr));
        });
        game.On(ob + "get_name", [this](Call& c) {
            Node* n = Of(c.self);
            c.Return(n ? game.String(n->name.c_str()) : game.Get<Obj*>(c.self, "name"));
        });
        game.On(ob + "set_name", [this, text](Call& c) {
            if (Node* n = Of(c.self)) n->name = text(c.Arg<Obj*>(0));
        });
        const auto all = [this, type](Call& c, bool inactiveToo) {
            std::vector<Obj*> out;
            for (const auto& n : nodes_)
                for (Obj* part : n->parts)
                    if (game.Alive(part) && Is(part, type(c, 0)) && (inactiveToo || Shown(n.get()))) out.push_back(part);
            return out;
        };
        game.On(ob + "FindObjectsByType", [all, array](Call& c) { c.Return(array(all(c, c.Arg<int32_t>(1) == 1))); });
        game.On(ob + "FindAnyObjectByType", [all](Call& c) {
            const auto found = all(c, c.Arg<int32_t>(1) == 1);
            c.Return(found.empty() ? nullptr : found.front());
        });

        game.On(go + ".ctor", [this, text](Call& c) {
            // The object exists already; give it an engine side.
            *reinterpret_cast<void**>(reinterpret_cast<uint8_t*>(c.self) + 0x10) = this;
            nodes_.push_back(std::make_unique<Node>());
            Node* n = nodes_.back().get();
            n->go = c.self;
            n->name = c.count ? text(c.Arg<Obj*>(0)) : "";
            owner_[c.self] = n;
            n->transform = Part(n, "UnityEngine.RectTransform");
        });
        game.On(go + "get_transform", [this](Call& c) { c.Return(Of(c.self) ? Of(c.self)->transform : nullptr); });
        game.On("UnityEngine.Component::get_transform",
                [this](Call& c) { c.Return(Of(c.self) ? Of(c.self)->transform : nullptr); });
        game.On("UnityEngine.Component::get_gameObject",
                [this](Call& c) { c.Return(Of(c.self) ? Of(c.self)->go : nullptr); });
        game.On(go + "SetActive", [this](Call& c) {
            if (Node* n = Of(c.self)) SetActive(n, c.Arg<bool>(0));
        });
        game.On(go + "get_activeSelf", [this](Call& c) { c.Return(Of(c.self) && Of(c.self)->active); });
        game.On(go + "get_activeInHierarchy", [this](Call& c) { c.Return(Of(c.self) && Shown(Of(c.self))); });
        game.On(go + "AddComponent", [this, type](Call& c) {
            Node* n = Of(c.self);
            c.Return(n ? Part(n, Fake()->className(type(c, 0))) : static_cast<Obj*>(nullptr));
        });
        const auto own = [this](Node* n, FakeClass* cls) -> Obj* {
            for (Obj* part : n->parts)
                if (game.Alive(part) && Is(part, cls)) return part;
            return nullptr;
        };
        game.On(go + "GetComponent", [this, own, type](Call& c) {
            Node* n = Of(c.self);
            c.Return(n ? own(n, type(c, 0)) : nullptr);
        });
        game.On(go + "GetComponentInParent", [this, own, type](Call& c) {
            for (Node* n = Of(c.self); n; n = n->parent)
                if (Obj* found = own(n, type(c, 0))) return c.Return(found);
        });
        // Depth first, as Unity goes.
        const auto below = [this, type](Call& c) {
            std::vector<Obj*> out;
            const bool inactiveToo = c.count > 1 && c.Arg<bool>(1);
            const std::function<void(Node*)> walk = [&](Node* n) {
                if (!inactiveToo && !n->active) return;
                for (Obj* part : n->parts)
                    if (game.Alive(part) && Is(part, type(c, 0))) out.push_back(part);
                for (Node* k : n->kids) walk(k);
            };
            if (Node* n = Of(c.self)) walk(n);
            return out;
        };
        game.On(go + "GetComponentInChildren", [below](Call& c) {
            const auto found = below(c);
            c.Return(found.empty() ? nullptr : found.front());
        });
        game.On(go + "GetComponentsInChildren", [below, array](Call& c) { c.Return(array(below(c))); });

        game.On(tr + "SetParent", [this](Call& c) {
            if (Node* n = Of(c.self)) Hang(n, Of(c.Arg<Obj*>(0)));
        });
        game.On(tr + "get_parent", [this](Call& c) {
            Node* n = Of(c.self);
            c.Return(n && n->parent ? n->parent->transform : nullptr);
        });
        game.On(tr + "get_childCount",
                [this](Call& c) { c.Return(Of(c.self) ? static_cast<int32_t>(Of(c.self)->kids.size()) : 0); });
        game.On(tr + "GetChild", [this](Call& c) {
            const auto i = static_cast<size_t>(c.Arg<int32_t>(0));
            if (Node* n = Of(c.self); n && i < n->kids.size()) return c.Return(n->kids[i]->transform);
            game.Throw("Transform child out of bounds");
        });
        game.On(tr + "Find", [this, text](Call& c) {
            Node* n = Of(c.self) ? Child(Of(c.self), text(c.Arg<Obj*>(0))) : nullptr;
            c.Return(n ? n->transform : nullptr);
        });
        game.On(tr + "GetSiblingIndex", [this](Call& c) {
            Node* n = Of(c.self);
            if (!n || !n->parent) return;
            const auto& kids = n->parent->kids;
            c.Return(static_cast<int32_t>(std::find(kids.begin(), kids.end(), n) - kids.begin()));
        });
        game.On(tr + "SetSiblingIndex", [this](Call& c) {
            Node* n = Of(c.self);
            if (!n || !n->parent) return;
            auto& kids = n->parent->kids;
            std::erase(kids, n);
            kids.insert(kids.begin() + std::min<ptrdiff_t>(c.Arg<int32_t>(0), static_cast<ptrdiff_t>(kids.size())), n);
        });
        game.On("UnityEngine.SceneManagement.SceneManager::GetActiveScene", [this](Call& c) { c.Return(scene); });

        // TextMesh Pro's dropdown and Unity's slider.
        const std::string dd = "TMPro.TMP_Dropdown::", sl = "UnityEngine.UI.Slider::";
        game.On(dd + "ClearOptions", [this](Call& c) {
            choices[c.self].clear();
            game.Field<int32_t>(c.self, "m_Value") = 0;
        });
        game.On(dd + "AddOptions", [this, text](Call& c) {
            for (Obj* s : sc::unity::ListItems(c.Arg<Obj*>(0))) choices[c.self].push_back(text(s));
        });
        game.On(dd + "SetValueWithoutNotify", [this](Call& c) {
            const int last = static_cast<int>(choices[c.self].size()) - 1;
            game.Field<int32_t>(c.self, "m_Value") = std::clamp(c.Arg<int32_t>(0), 0, std::max(0, last));
        });
        game.On(sl + "SetValueWithoutNotify",
                [this](Call& c) { game.Field<float>(c.self, "m_Value") = c.Arg<float>(0); });
    }

public:
    std::map<Obj*, std::vector<std::string>> choices;  // of dropdowns

private:
    std::vector<std::unique_ptr<Node>> nodes_;
    std::map<Obj*, Node*> owner_;  // GameObjects and components
    std::set<Obj*> plain_, lists_;
};

}  // namespace sc_test
