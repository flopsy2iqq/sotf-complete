#pragma once
// A co-op game with friends in it: their entities, and the states the game
// sends around for them.
#include <vector>

#include "../src/features/friends.h"
#include "handy_hands.h"

namespace sc_test {

struct Company : HandyPlayer {
    struct Mate {
        Obj *entity = nullptr, *state = nullptr, *transform = nullptr;
    };
    Mate me;
    std::vector<Mate> mates;
    Obj* tracker = nullptr;

    explicit Company(const char* only, sc::Role role = sc::Role::kClient) {
        sc::friends::Forget();
        game.frame.role = role;
        game.frame.inOutsideWorld = true;
        tracker = game.New("PlayerTracker");
        game.StaticField<Obj*>("PlayerTracker", "_instance") = tracker;
        me = Make("Me", {0, 0, 0});
        game.Set(me.entity, "isOwner", true);
        sc::unity::SetParent(game.frame.player, me.transform, false);
        List();
        feature = &game.Only(only);
        game.Ticks(130);
    }
    Mate Make(const char* name, sc::Vec3 at) {
        Mate m;
        Obj* go = game.NewGameObject(name, {"BoltEntity"});
        m.entity = game.Component(go, "BoltEntity");
        m.transform = game.Component(go, "UnityEngine.Transform");
        Obj* inner = game.New("Bolt.Entity");
        m.state = game.New("PlayerState");
        game.Field<Obj*>(m.entity, "_entity") = inner;
        game.Field<Obj*>(inner, "Serializer") = m.state;
        game.Set(m.entity, "isAttached", true);
        game.Set(m.transform, "position", at);
        game.Set(m.state, "name", game.String(name));
        return m;
    }
    Mate& Join(const char* name, sc::Vec3 at) {
        mates.push_back(Make(name, at));
        List();
        return mates.back();
    }
    void List() {
        std::vector<Obj*> all{me.entity};
        for (const Mate& m : mates) all.push_back(m.entity);
        game.Field<Obj*>(tracker, "AllPlayerEntities") = game.List(all);
    }
    void Seconds(float s) { game.Ticks(static_cast<int>(s * 10), 0.1f); }
};

}  // namespace sc_test
