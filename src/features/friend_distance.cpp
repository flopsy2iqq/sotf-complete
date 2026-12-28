// How far away a friend is, below the name the game hangs over them.
//
// The name is there from any distance, as big for a friend across the valley as
// for one across the clearing. A few metres below it, "120 m", say whether to
// walk or to shout. Close by there is nothing, and nothing when one of the two
// is underground: a straight line through the rock is not the way.
//
// The game keeps the signs it does not need and gives them to somebody else
// later. So a number belongs to the sign, not to the friend, and is looked at
// again every time.
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "feature.h"
#include "friends.h"
#include "handy_keys.h"
#include "settings.h"
#include "ui_kit.h"
#include "unity.h"

namespace sc {
namespace {

SC_BINDINGS("friend_distance");
SC_CLASS(Link, "Sons.Multiplayer.Gui", "PlayerNameUiLink");
SC_FIELD(SignOf, Link, "Sons.Multiplayer.Gui.PlayerName _playerNameLinkedUi", Obj*);
SC_METHOD(IsShown, Link, "System.Boolean get_IsActive()", bool(Obj*));
SC_CLASS(Sign, "Sons.Multiplayer.Gui", "PlayerName");
SC_FIELD(NameTexts, Sign, "System.Collections.Generic.List<TMPro.TMP_Text> _targetText", Obj*);

constexpr float kHeight = 26;      // of the line, in the sign's units
constexpr float kBelow = 34;       // from the middle of the sign to the top of the line
constexpr float kLetters = 0.75f;  // as large as those of the name

class FriendDistance final : public Feature {
public:
    FriendDistance()
        : Feature({.id = "friend_distance",
                   .section = "interface",
                   .kind = Kind::kLocal,
                   .mode = Mode::kOn,
                   .title = {"How far friends are", "Расстояние до друзей"},
                   .help = {"In co-op the distance stands below a friend's name when they are far away",
                            "В кооперативе под именем друга, который далеко, стоит расстояние до него"},
                   .interval = 0.1f,
                   .bindings = &sc_bindings,
                   .needs = {friends::Ready, ui::Ready, handy::KeysReady}}) {}

    Option<int> from{this, "from_m", 25, 10, 200, {"From how many metres", "Начиная со скольких метров"}, 5};

    void Tick(const Frame& frame) override {
        if (frame.unseen) return;
        const friends::Party& party = friends::Now(frame);
        if (!party.known && numbers_.empty()) return;
        ui::FollowGameLanguage(frame.now);
        for (Number& n : numbers_) n.wanted = false;
        for (const friends::Friend& who : party.others) {
            const float distance = Distance(who.position, frame.playerPos);
            if (distance < static_cast<float>(from) || (party.me.id != 0 && !friends::SameArea(party.me, who))) continue;
            Obj* link = LinkOf(who);
            Obj* sign = link && IsShown(link) ? unity::OrNull(SignOf.Get(link)) : nullptr;
            if (Number* n = sign ? NumberOn(sign) : nullptr) {
                n->wanted = true;
                char text[32];
                std::snprintf(text, sizeof(text), settings::Say({"%d m", "%d м"}), friends::Metres(distance));
                ui::SetTextIfChanged(n->label.Get(), &n->shown, text);
            }
        }
        std::erase_if(numbers_, [](Number& n) {  // the sign went, and the number with it
            return !unity::Alive(n.sign.Get()) || !unity::Alive(n.object.Get());
        });
        for (Number& n : numbers_)
            if (n.wanted != n.visible) unity::SetActive(n.object.Get(), n.visible = n.wanted);
        std::erase_if(links_, [&](const Known& k) {
            return std::none_of(party.others.begin(), party.others.end(),
                                [&](const friends::Friend& f) { return f.id == k.id; });
        });
    }

    void Reset() override {
        for (Number& n : numbers_) unity::Destroy(unity::OrNull(n.object.Get()));
        numbers_.clear();
        links_.clear();
        nursery_.Destroy();
    }

private:
    struct Known {
        int32_t id;
        ManagedRef link;
    };
    struct Number {
        ManagedRef sign, object, label;
        std::string shown;
        bool wanted = false, visible = false;
    };

    Obj* LinkOf(const friends::Friend& who) {
        for (Known& k : links_)
            if (k.id == who.id) return unity::OrNull(k.link.Get());
        Known& k = links_.emplace_back();
        k.id = who.id;
        k.link.Set(unity::GetComponentInChildren(who.entity, Link, true));
        return k.link.Get();
    }

    Number* NumberOn(Obj* sign) {
        for (Number& n : numbers_)
            if (n.sign.Get() == sign) return unity::Alive(n.object.Get()) ? &n : nullptr;
        const auto names = unity::ListItems(NameTexts.Get(sign));
        Obj* pattern = names.empty() ? nullptr : unity::OrNull(names[0]);
        Obj* copy = pattern ? nursery_.Clone(unity::GameObjectOf(pattern), unity::TransformOf(sign)) : nullptr;
        Obj* label = copy ? unity::GetComponent(copy, ui::TextClass()) : nullptr;
        if (!label) return nullptr;
        unity::SetName(copy, "sotf-complete distance");
        ui::Place place;
        place.pivot = {0.5f, 1};
        place.position = {0, -kBelow};
        place.size = {200, kHeight};
        ui::SetPlace(unity::TransformOf(copy), place);
        ui::SetAlignment(label, ui::Align::kCenter);
        ui::SetFontSize(label, ui::FontSize(pattern) * kLetters);
        Number& n = numbers_.emplace_back();
        n.sign.Set(sign);
        n.object.Set(copy);
        n.label.Set(label);
        LOGI("friend_distance: a number on a sign, letters of %.0f", ui::FontSize(label));
        return &n;
    }

    std::vector<Known> links_;
    std::vector<Number> numbers_;
    ui::Nursery nursery_;
};
SC_FEATURE(FriendDistance);

}  // namespace
}  // namespace sc
