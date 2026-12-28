// Nobody can sleep before everybody lies down, and in a co-op game that takes a
// lot of shouting. The game shows a number to the one who waits in bed, "1/3",
// and nothing at all to the others.
//
// Who waits is told who is still up and where they are. Who is still up is told
// that somebody waits. Both only after a few seconds, for most of the time
// everybody goes to bed together, and not over and over.
#include <algorithm>
#include <string>

#include "feature.h"
#include "friends.h"
#include "handy_keys.h"
#include "settings.h"

namespace sc {
namespace {

constexpr float kPatience = 4;   // s somebody has to wait before anybody hears of it
constexpr double kAgain = 25;    // s until the one in bed hears again who is still up
constexpr double kNotAgain = 90; // s until the others are called again
constexpr float kStays = 6;      // s
constexpr size_t kNames = 3;     // in one line

class SleepNews final : public Feature {
public:
    SleepNews()
        : Feature({.id = "sleep_news",
                   .section = "interface",
                   .kind = Kind::kLocal,
                   .mode = Mode::kOn,
                   .title = {"Who is still up", "Кто ещё не спит"},
                   .help = {"In co-op, when you wait in bed, a line in the corner says who is still up and where they are. "
                            "When a friend waits in bed and you are up, it says that too",
                            "В кооперативе, когда вы ждёте в постели, строчка в углу говорит, кто ещё не лёг и где он. "
                            "Когда ждёт друг, а не лежите вы, она скажет и об этом"},
                   .interval = 0.25f,
                   .needs = {handy::KeysReady, friends::Ready}}) {}

    void Tick(const Frame& frame) override {
        if (frame.unseen || frame.role == Role::kSingle) return;
        const friends::Party& party = friends::Now(frame);
        const auto waiting = [](const friends::Friend& f) { return f.waitsToSleep; };
        const bool me = party.me.waitsToSleep;
        const bool all = std::all_of(party.others.begin(), party.others.end(), waiting);
        const bool any = std::any_of(party.others.begin(), party.others.end(), waiting);
        if (!party.known || (me ? all : !any)) {
            waited_ = 0;
            return;
        }
        if (me != me_) waited_ = 0;  // from the one side to the other
        me_ = me;
        waited_ += frame.dt;
        if (waited_ < kPatience || !handy::PlayerActs(frame)) return;
        double& next = me ? nextMe_ : nextCall_;
        if (frame.now < next) return;
        next = frame.now + (me ? kAgain : kNotAgain);
        if (me) SayWhoIsUp(frame, party);
        else SayWhoWaits(frame, party);
    }

    void Reset() override {
        waited_ = 0;
        nextMe_ = nextCall_ = 0;
        me_ = false;
    }

private:
    static void SayWhoIsUp(const Frame& frame, const friends::Party& party) {
        std::string en = "Still up: ", ru = "Ещё не спят: ";
        size_t named = 0, up = 0;
        for (const friends::Friend& f : party.others) {
            if (f.waitsToSleep) continue;
            if (++up > kNames) continue;
            const friends::Where where = friends::WhereIs(frame, party, f);
            const char* comma = named++ ? ", " : "";
            en += comma + (f.name.empty() ? "a friend" : f.name) + " (" + where.en + ")";
            ru += comma + (f.name.empty() ? "друг" : f.name) + " (" + where.ru + ")";
        }
        if (up > kNames) {
            en += " and " + std::to_string(up - kNames) + " more";
            ru += " и ещё " + std::to_string(up - kNames);
        }
        handy::Tell(frame, {en.c_str(), ru.c_str()}, kStays);
        LOGI("sleep_news: waiting for %zu of %zu", up, party.others.size());
    }

    static void SayWhoWaits(const Frame& frame, const friends::Party& party) {
        const auto who = std::find_if(party.others.begin(), party.others.end(),
                                      [](const friends::Friend& f) { return f.waitsToSleep; });
        const auto count = std::count_if(party.others.begin(), party.others.end(),
                                         [](const friends::Friend& f) { return f.waitsToSleep; });
        std::string en = who->name.empty() ? "A friend" : who->name, ru = who->name.empty() ? "Друг" : who->name;
        if (count > 1) {
            en += " and " + std::to_string(count - 1) + " more are in bed and wait for the others";
            ru += " и ещё " + std::to_string(count - 1) + " уже в постели и ждут остальных";
        } else {
            en += " is in bed and waits for the others";
            ru += " уже в постели и ждёт остальных";
        }
        handy::Tell(frame, {en.c_str(), ru.c_str()}, kStays);
        LOGI("sleep_news: %d in bed, the player is not", static_cast<int>(count));
    }

    float waited_ = 0;
    double nextMe_ = 0, nextCall_ = 0;
    bool me_ = false;
};
SC_FEATURE(SleepNews);

}  // namespace
}  // namespace sc
