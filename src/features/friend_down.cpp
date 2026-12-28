// A friend who falls in a fight lies on the ground for a while and can be helped
// up. The game puts a sign over them, which one sees only when one happens to
// look that way. This says it in the corner, with the way there: "Alex is down:
// 85 m, behind you". Every now and then again until somebody has helped, and
// once more when they are back on their feet.
//
// What it knows the game sends around by itself (friends.h), so only the one
// who wants to read it needs the mod.
#include <algorithm>
#include <string>
#include <vector>

#include "feature.h"
#include "friends.h"
#include "handy_keys.h"
#include "settings.h"

namespace sc {
namespace {

constexpr double kAgain = 12;   // s between two lines about the same friend
constexpr int kMost = 6;        // lines about one fall
constexpr float kThere = 6;     // m: who stands beside them needs no line
constexpr float kStays = 6;     // s

class FriendDown final : public Feature {
public:
    FriendDown()
        : Feature({.id = "friend_down",
                   .section = "interface",
                   .kind = Kind::kLocal,
                   .mode = Mode::kOn,
                   .title = {"A friend is down", "Друг упал"},
                   .help = {"In co-op a line in the corner says when a friend is lying on the ground, how far away and in "
                            "which direction, until somebody has helped them up",
                            "В кооперативе строчка в углу говорит, что друг лежит без сил, как далеко и в какой стороне, "
                            "пока кто-нибудь его не поднимет"},
                   .interval = 0.25f,
                   .needs = {handy::KeysReady, friends::Ready}}) {}

    void Tick(const Frame& frame) override {
        if (frame.unseen) return;
        const friends::Party& party = friends::Now(frame);
        if (!party.known) {
            falls_.clear();
            return;
        }
        std::erase_if(falls_, [&](const Fall& fall) {
            return std::none_of(party.others.begin(), party.others.end(),
                                [&](const friends::Friend& f) { return f.id == fall.id && !f.dead; });
        });
        for (const friends::Friend& who : party.others) {
            auto fall = std::find_if(falls_.begin(), falls_.end(), [&](const Fall& f) { return f.id == who.id; });
            if (who.down && fall == falls_.end()) {
                fall = falls_.insert(falls_.end(), {who.id, 0, 0});
                LOGI("friend_down: a friend is down");
            }
            if (fall == falls_.end()) continue;
            // Who lies on the ground themselves cannot help, and has other worries.
            if (party.me.down || party.me.dead || !handy::PlayerActs(frame)) continue;
            if (!who.down) {
                if (fall->told > 0) Say(frame, who.name, {" is back on their feet", " снова на ногах"}, {});
                falls_.erase(fall);
                continue;
            }
            if (fall->told >= kMost || frame.now < fall->next) continue;
            if ((party.me.id == 0 || friends::SameArea(party.me, who)) &&
                Distance(who.position, frame.playerPos) < kThere)
                continue;
            fall->next = frame.now + kAgain;
            ++fall->told;
            Say(frame, who.name, {" is down: ", " без сил: "}, friends::WhereIs(frame, party, who));
        }
    }

    void Reset() override { falls_.clear(); }

private:
    struct Fall {
        int32_t id;
        double next;
        int told;
    };

    static void Say(const Frame& frame, const std::string& name, const Text& what, const friends::Where& where) {
        const std::string en = (name.empty() ? "A friend" : name) + what.en + where.en;
        const std::string ru = (name.empty() ? "Друг" : name) + what.ru + where.ru;
        handy::Tell(frame, {en.c_str(), ru.c_str()}, kStays);
    }

    std::vector<Fall> falls_;
};
SC_FEATURE(FriendDown);

}  // namespace
}  // namespace sc
