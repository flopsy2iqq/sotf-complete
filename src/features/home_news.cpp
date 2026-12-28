// What has happened at home, in one line, when the player comes back to it:
// traps that have gone off or caught an animal, plants that are ripe, pieces of
// buildings that somebody has hit.
//
// All of it goes on while one is out, and one finds out by walking past every
// trap and every wall. The game keeps lists of all three. A thing that is out of
// sight is left alone; when the player is near it again it is compared with
// what it was when they left. What happens in front of them is no news, and
// neither is what a save already had when it was loaded.
#include <algorithm>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include "build_damage.h"
#include "feature.h"
#include "handy_keys.h"

namespace sc {
namespace {

SC_BINDINGS("home_news");
SC_CLASS(TrapList, "Sons.Gameplay.Traps", "TrapSaveManager");
SC_FIELD(AllTraps, TrapList, "static System.Collections.Generic.List<Sons.Gameplay.Traps.BaseTrapController> _trapStructures",
         Obj*);
SC_CLASS(Trap, "Sons.Gameplay.Traps", "BaseTrapController");
SC_METHOD(HasGoneOff, Trap, "System.Boolean get_IsTriggered()", bool(Obj*));
SC_CLASS(AnimalTrap, "Sons.Gameplay.Traps", "SmallAnimalCatcherTrap");
SC_FIELD(Caught, AnimalTrap, "Sons.Gameplay.Traps.TrappedAnimalProfile _capturedAnimalProfile", Obj*);
SC_CLASS(Entity, "", "BoltEntity");
SC_METHOD(IsAttached, Entity, "System.Boolean get_isAttached()", bool(Obj*));

SC_CLASS(PlotList, "Sons.Gameplay.Gardening", "GardenPlotSaveManager");
SC_FIELD(AllPlots, PlotList, "static System.Collections.Generic.List<Sons.Gameplay.Gardening.GardenPlot> _gardenPlots", Obj*);
SC_CLASS(Plot, "Sons.Gameplay.Gardening", "GardenPlot");
SC_FIELD(GrownPlant, Plot, "UnityEngine.Transform _grownPlant", Obj*);
SC_FIELD(Occupied, Plot, "System.Boolean _plotIsOccupied", bool);
SC_FIELD(GrowingAgain, Plot,
         "System.Collections.Generic.List<Sons.Gameplay.Gardening.GardenPlot.PickupRespawnTracker> _regrowingPickups", Obj*);

constexpr float kHome = 40;       // m: near enough to be told
constexpr float kAway = 65;       // m: gone
constexpr float kListen = 2.5f;   // s to collect what there is to say
constexpr float kStays = 7;       // s
constexpr float kScratch = 0.5f;  // of health: less is no news

enum State { kNothing, kGoneOff, kCaught, kRipe };

class HomeNews final : public Feature {
public:
    HomeNews()
        : Feature({.id = "home_news",
                   .section = "building",
                   .kind = Kind::kLocal,
                   .mode = Mode::kOn,
                   .title = {"News from home", "Вести из дома"},
                   .help = {"When you come home, a line in the corner says what happened while you were away: traps that "
                            "have gone off or caught an animal, ripe plants, damaged pieces of buildings",
                            "Когда вы возвращаетесь домой, строчка в углу скажет, что случилось без вас: сработавшие "
                            "ловушки, пойманные звери, созревшие растения, повреждённые постройки"},
                   .interval = 0.5f,
                   .bindings = &sc_bindings,
                   .needs = {handy::KeysReady, build::DamageReady}}) {}

    Option<bool> traps{this, "traps", true, {"Traps", "Ловушки"}};
    Option<bool> plants{this, "plants", true, {"Plants", "Растения"}};
    Option<bool> damage{this, "damage", true, {"Damage", "Повреждения"}};

    void Tick(const Frame& frame) override {
        if (frame.unseen) return;
        if (frame.world != world_) {
            Reset();
            world_ = frame.world;
        }
        if (traps) Follow(frame, unity::ListItems(AllTraps.Get()), &traps_, &StateOfTrap);
        if (plants) Follow(frame, unity::ListItems(AllPlots.Get()), &plots_, &StateOfPlot);
        // Only whoever runs the world knows the health of a building.
        if (damage && frame.IsHost()) FollowDamage(frame);
        if (tell_ > 0 && frame.now >= tell_ && handy::PlayerActs(frame)) Say(frame);
    }

    void Reset() override {
        traps_.clear();
        plots_.clear();
        pieces_.clear();
        started_ = false;
        tell_ = 0;
        goneOff_ = caught_ = ripe_ = hit_ = 0;
    }

private:
    struct Known {
        ManagedRef what;
        Vec3 at{};
        State before = kNothing;  // when the player was last near it
        bool away = false;
        bool seen = false;        // in the game's list this time
    };
    struct Piece {
        Vec3 at{};
        float before = 0;
        bool away = false, seen = false;
    };

    static State StateOfTrap(Obj* trap) {
        Obj* entity = unity::GetComponentInParent(trap, Entity);
        if (!entity || !IsAttached(entity) || !HasGoneOff(trap)) return kNothing;
        Obj* small = unity::GetComponent(trap, AnimalTrap);
        return small && Caught.Get(small) ? kCaught : kGoneOff;
    }
    // Picked bushes grow again: ripe is only what has everything on it.
    static State StateOfPlot(Obj* plot) {
        return Occupied.Get(plot) && unity::Alive(GrownPlant.Get(plot)) && unity::ListItems(GrowingAgain.Get(plot)).empty()
                   ? kRipe
                   : kNothing;
    }

    void Follow(const Frame& frame, std::span<Obj*> things, std::map<int32_t, Known>* all, State (*stateOf)(Obj*)) {
        for (auto& [id, k] : *all) k.seen = false;
        for (Obj* thing : things) {
            if (!unity::Alive(thing)) continue;
            auto [it, isNew] = all->try_emplace(unity::InstanceId(thing));
            Known& k = it->second;
            k.seen = true;
            if (isNew) {
                k.what.Set(thing);
                k.at = unity::Position(unity::TransformOf(thing));
                k.before = stateOf(thing);
            }
            const float gone = Distance(k.at, frame.playerPos);
            if (gone > kAway) k.away = true;
            if (gone > kHome) continue;
            const State now = stateOf(thing);
            if (k.away && now != k.before && now != kNothing) {
                ++(now == kCaught ? caught_ : now == kRipe ? ripe_ : goneOff_);
                Soon(frame);
            }
            k.before = now;
            k.away = false;
        }
        std::erase_if(*all, [](const auto& entry) { return !entry.second.seen; });
    }

    // The game only knows the pieces that have been hit.
    void FollowDamage(const Frame& frame) {
        for (auto& [id, piece] : pieces_) piece.seen = false;
        build::EachDamaged([&](Obj* structure, build::Health health) {
            if (!unity::Alive(structure)) return;
            auto [it, isNew] = pieces_.try_emplace(unity::InstanceId(structure));
            Piece& piece = it->second;
            piece.seen = true;
            if (isNew) {
                piece.at = unity::Position(unity::TransformOf(structure));
                piece.before = started_ ? health.whole : health.left;
            }
            const float gone = Distance(piece.at, frame.playerPos);
            if (gone > kAway) piece.away = true;
            if (gone > kHome) return;
            if (piece.away && health.left < piece.before - kScratch) {
                ++hit_;
                Soon(frame);
            }
            piece.before = health.left;
            piece.away = false;
        });
        started_ = true;
        std::erase_if(pieces_, [](const auto& entry) { return !entry.second.seen; });
    }

    void Soon(const Frame& frame) {
        if (tell_ <= 0) tell_ = frame.now + kListen;
    }

    void Say(const Frame& frame) {
        std::string en, ru;
        const auto add = [&](int n, const char* oneEn, const char* manyEn, const char* oneRu, const char* manyRu) {
            if (n <= 0) return;
            char a[80], b[120];
            std::snprintf(a, sizeof(a), n == 1 ? oneEn : manyEn, n);
            std::snprintf(b, sizeof(b), n == 1 ? oneRu : manyRu, n);
            en += (en.empty() ? "" : ", ") + std::string(a);
            ru += (ru.empty() ? "" : ", ") + std::string(b);
        };
        add(caught_, "an animal is in a trap", "%d animals are in traps", "в ловушке зверь", "зверей в ловушках: %d");
        add(goneOff_, "a trap has gone off", "%d traps have gone off", "сработала ловушка", "сработало ловушек: %d");
        add(ripe_, "a plant is ripe", "%d plants are ripe", "созрело растение", "созрело растений: %d");
        add(hit_, "a piece of a building is damaged", "%d pieces of buildings are damaged", "повреждена постройка",
            "повреждено деталей построек: %d");
        en = "At home: " + en;
        ru = "Дома: " + ru;
        const bool shown = handy::Tell(frame, {en.c_str(), ru.c_str()}, kStays);
        LOGI("home_news: %s%s", en.c_str(), shown ? "" : " (the player has these messages off)");
        tell_ = 0;
        goneOff_ = caught_ = ripe_ = hit_ = 0;
    }

    std::map<int32_t, Known> traps_, plots_;  // by instance id
    std::map<int32_t, Piece> pieces_;
    uint32_t world_ = 0;
    double tell_ = 0;  // when to speak; 0: nothing to say
    int goneOff_ = 0, caught_ = 0, ripe_ = 0, hit_ = 0;
    bool started_ = false;  // the damage of a save is no news
};
SC_FEATURE(HomeNews);

}  // namespace
}  // namespace sc
