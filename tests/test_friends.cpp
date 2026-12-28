// The other players of a co-op game: friends.h, friend_down and sleep_news.
#include "friends_world.h"

using namespace sc_test;

namespace {

constexpr int32_t kUp = 0, kDown = 1, kDead = 2, kCave = 4, kBunker = 131072;

sc::friends::Where WhereTo(Company& c, sc::Vec3 at) {
    sc::friends::Friend who;
    who.position = at;
    return sc::friends::WhereIs(c.game.frame, sc::friends::Now(c.game.frame), who);
}

}  // namespace

TEST(Friends_EverybodyButThePlayer) {
    Company c("friend_down");
    c.Join("Alex", {0, 0, 50});
    c.Join("Kim", {30, 0, 0});
    c.Seconds(1);
    const auto& party = sc::friends::Now(c.game.frame);
    CHECK(party.known);
    CHECK_EQ(party.others.size(), 2u);
    CHECK_EQ(party.others[0].name, "Alex");
    CHECK_EQ(party.me.name, "Me");
}

TEST(Friends_GoneDeadAndStrangeOnesAreLeftOut) {
    Company c("friend_down");
    c.Join("Alex", {0, 0, 50});
    auto detached = c.Join("Kim", {30, 0, 0});
    auto killed = c.Join("Sam", {30, 0, 0});
    auto stateless = c.Join("Jo", {30, 0, 0});
    c.game.Set(detached.entity, "isAttached", false);
    c.game.Kill(killed.entity);
    c.game.Field<Obj*>(c.game.Field<Obj*>(stateless.entity, "_entity"), "Serializer") = nullptr;
    c.Seconds(1);
    CHECK_EQ(sc::friends::Now(c.game.frame).others.size(), 1u);
}

TEST(Friends_NobodyInSinglePlayer) {
    Company c("friend_down", sc::Role::kSingle);
    auto& alex = c.Join("Alex", {0, 0, 50});
    c.game.Set(alex.state, "Dying", kDown);
    c.Seconds(5);
    CHECK(!sc::friends::Now(c.game.frame).known);
    CHECK(c.told.empty());
}

TEST(Friends_ANameIsNoCommand) {
    Company c("friend_down");
    c.Join("<size=500>Big</size>", {0, 0, 50});
    std::string longName, cut;  // letters that take two bytes each
    for (int i = 0; i < 30; ++i) longName += '\xC4';
    for (int i = 0; i < 24; ++i) cut += "\xC3\x84";
    c.Join(longName.c_str(), {0, 0, 50});
    c.Seconds(1);
    const auto& party = sc::friends::Now(c.game.frame);
    CHECK_EQ(party.others[0].name, "size=500Big/size");
    CHECK_EQ(party.others[1].name, cut + "...");
}

TEST(Friends_TheWay) {
    Company c("friend_down");  // looks to +z
    c.Seconds(1);
    CHECK_EQ(WhereTo(c, {0, 0, 85}).en, "85 m, ahead");
    CHECK_EQ(WhereTo(c, {0, 0, -87}).en, "85 m, behind you");
    CHECK_EQ(WhereTo(c, {153, 0, 10}).en, "150 m, to your right");
    CHECK_EQ(WhereTo(c, {-34, 0, 10}).ru, "35 м, слева");
    CHECK_EQ(WhereTo(c, {0, 0, 4}).ru, "совсем рядом");
}

TEST(FriendDown_ToldWithTheWayUntilTheyAreUp) {
    Company c("friend_down");
    auto alex = c.Join("Alex", {0, 0, -85});
    c.Seconds(3);
    CHECK(c.told.empty());
    c.game.Set(alex.state, "Dying", kDown);
    c.Seconds(2);
    CHECK_EQ(c.told.size(), 1u);
    CHECK_EQ(c.told.back(), "Alex is down: 85 m, behind you");
    c.game.Set(alex.transform, "position", sc::Vec3{40, 0, 0});
    c.Seconds(12);
    CHECK_EQ(c.told.size(), 2u);
    CHECK_EQ(c.told.back(), "Alex is down: 40 m, to your right");
    c.game.Set(alex.state, "Dying", kUp);
    c.Seconds(1);
    CHECK_EQ(c.told.size(), 3u);
    CHECK_EQ(c.told.back(), "Alex is back on their feet");
    c.Seconds(30);
    CHECK_EQ(c.told.size(), 3u);
}

TEST(FriendDown_NotForever) {
    Company c("friend_down");
    auto alex = c.Join("Alex", {0, 0, 85});
    c.game.Set(alex.state, "Dying", kDown);
    c.Seconds(300);
    CHECK_EQ(c.told.size(), 6u);
}

TEST(FriendDown_QuietBesideThemAndWhenOneLiesThereToo) {
    Company c("friend_down");
    auto alex = c.Join("Alex", {0, 0, 3});
    c.game.Set(alex.state, "Dying", kDown);
    c.Seconds(20);
    CHECK(c.told.empty());
    c.game.Set(alex.transform, "position", sc::Vec3{0, 0, 60});
    c.game.Set(c.me.state, "Dying", kDown);
    c.Seconds(20);
    CHECK(c.told.empty());
    c.game.Set(c.me.state, "Dying", kUp);
    c.Seconds(2);
    CHECK_EQ(c.told.size(), 1u);
}

TEST(FriendDown_TheDeadAndTheGoneDoNotGetUp) {
    Company c("friend_down");
    auto alex = c.Join("Alex", {0, 0, 60});
    auto kim = c.Join("Kim", {0, 0, 60});
    c.game.Set(alex.state, "Dying", kDown);
    c.game.Set(kim.state, "Dying", kDown);
    c.Seconds(2);
    CHECK_EQ(c.told.size(), 2u);
    c.game.Set(alex.state, "Dying", kDead);
    c.game.Set(kim.entity, "isAttached", false);
    c.Seconds(2);
    c.game.Set(alex.state, "Dying", kUp);  // awake at the camp again
    c.Seconds(20);
    CHECK_EQ(c.told.size(), 2u);
}

TEST(FriendDown_InACaveAMetreMeansNothing) {
    Company c("friend_down");
    auto alex = c.Join("Alex", {0, -3, 0});
    c.game.Set(alex.state, "caveMask", kCave);
    c.game.Set(alex.state, "Dying", kDown);
    c.Seconds(2);
    CHECK_EQ(c.told.size(), 1u);
    CHECK_EQ(c.told.back(), "Alex is down: in a cave");
    c.game.Set(alex.state, "caveMask", kBunker);
    c.Seconds(12);
    CHECK_EQ(c.told.back(), "Alex is down: in a bunker");
    c.game.Set(c.me.state, "caveMask", kBunker);
    c.game.Set(alex.state, "caveMask", int32_t{0});
    c.Seconds(12);
    CHECK_EQ(c.told.back(), "Alex is down: on the surface");
}

TEST(FriendDown_WaitsForTheMenuAndForgetsWhenSwitchedOff) {
    Company c("friend_down", sc::Role::kServer);
    auto alex = c.Join("Alex", {0, 0, 60});
    c.game.frame.inInventory = true;
    c.game.Set(alex.state, "Dying", kDown);
    c.Seconds(5);
    CHECK(c.told.empty());
    c.game.frame.inInventory = false;
    c.Seconds(1);
    CHECK_EQ(c.told.size(), 1u);
    c.Switch(false);
    c.Seconds(30);
    c.game.Set(alex.state, "Dying", kUp);
    c.Switch(true);
    c.Seconds(5);
    CHECK_EQ(c.told.size(), 1u);
    CHECK(c.State() == sc::runner::State::kRunning);
}

TEST(SleepNews_TheOneInBedHearsWhoIsUp) {
    Company c("sleep_news");
    auto alex = c.Join("Alex", {0, 0, 120});
    auto kim = c.Join("Kim", {0, 0, 0});
    c.game.Set(kim.state, "caveMask", kCave);
    c.game.Set(c.me.state, "IsWaitingToSleep", true);
    c.Seconds(3);
    CHECK(c.told.empty());
    c.Seconds(3);
    CHECK_EQ(c.told.size(), 1u);
    CHECK_EQ(c.told.back(), "Still up: Alex (120 m, ahead), Kim (in a cave)");
    c.game.Set(kim.state, "IsWaitingToSleep", true);
    c.Seconds(25);
    CHECK_EQ(c.told.size(), 2u);
    CHECK_EQ(c.told.back(), "Still up: Alex (120 m, ahead)");
    c.game.Set(alex.state, "IsWaitingToSleep", true);
    c.Seconds(60);
    CHECK_EQ(c.told.size(), 2u);
}

TEST(SleepNews_TheOthersHearThatSomebodyWaits) {
    Company c("sleep_news");
    auto alex = c.Join("Alex", {0, 0, 120});
    auto kim = c.Join("Kim", {0, 0, 20});
    c.game.Set(alex.state, "IsWaitingToSleep", true);
    c.Seconds(6);
    CHECK_EQ(c.told.size(), 1u);
    CHECK_EQ(c.told.back(), "Alex is in bed and waits for the others");
    c.game.Set(kim.state, "IsWaitingToSleep", true);
    c.Seconds(30);
    CHECK_EQ(c.told.size(), 1u);
    c.Seconds(65);
    CHECK_EQ(c.told.size(), 2u);
    CHECK_EQ(c.told.back(), "Alex and 1 more are in bed and wait for the others");
}

TEST(SleepNews_NothingWhenAllGoToBedTogether) {
    Company c("sleep_news");
    auto alex = c.Join("Alex", {0, 0, 5});
    c.game.Set(alex.state, "IsWaitingToSleep", true);
    c.Seconds(2);
    c.game.Set(c.me.state, "IsWaitingToSleep", true);
    c.Seconds(30);
    CHECK(c.told.empty());
}

TEST(SleepNews_AlongLineEnds) {
    Company c("sleep_news");
    for (const char* name : {"A", "B", "C", "D", "E"}) c.Join(name, {0, 0, 50});
    c.game.Set(c.me.state, "IsWaitingToSleep", true);
    c.Seconds(6);
    CHECK_EQ(c.told.back(), "Still up: A (50 m, ahead), B (50 m, ahead), C (50 m, ahead) and 2 more");
}

namespace {

// Friends with the signs the game hangs over them.
struct Signs : Company {
    static constexpr const char* kLink = "Sons.Multiplayer.Gui.PlayerNameUiLink";
    static constexpr const char* kSign = "Sons.Multiplayer.Gui.PlayerName";
    static constexpr const char* kText = "TMPro.TextMeshProUGUI";
    Signs() : Company("friend_distance") {
        game.SetParent(kText, "TMPro.TMP_Text");
    }
    Obj* Sign(const char* name) {
        Obj* text = game.Component(game.NewGameObject(name, {kText}), kText);
        Obj* sign = game.Component(game.NewGameObject("sign", {kSign}), kSign);
        game.Field<Obj*>(sign, "_targetText") = game.List({text});
        return sign;
    }
    Obj* Hang(const Mate& mate, Obj* sign) {
        Obj* link = game.Component(game.NewGameObject("link", {kLink}), kLink);
        sc::unity::SetParent(sc::unity::TransformOf(link), mate.transform, false);
        game.Field<Obj*>(link, "_playerNameLinkedUi") = sign;
        game.Set(link, "IsActive", true);
        return link;
    }
    // The words below a sign, "" when there are none to be seen.
    std::string Below(Obj* sign) {
        Obj* t = sc::unity::TransformOf(sign);
        for (int32_t i = 0; i < sc::unity::ChildCount(t); ++i) {
            Obj* child = sc::unity::Child(t, i);
            if (!game.Alive(child) || !sc::unity::IsActive(child)) continue;
            Obj* label = game.Component(sc::unity::GameObjectOf(child), kText);
            return sc::Il2CppApi::Get().StringText(game.Get<Obj*>(label, "text"));
        }
        return "";
    }
};

}  // namespace

TEST(FriendDistance_BelowTheNameFromAfar) {
    Signs s;
    auto alex = s.Join("Alex", {0, 0, 120});
    Obj* sign = s.Sign("Alex");
    Obj* link = s.Hang(alex, sign);
    s.Seconds(1);
    CHECK_EQ(s.Below(sign), "120 m");
    s.game.Set(alex.transform, "position", sc::Vec3{0, 0, 47});
    s.Seconds(1);
    CHECK_EQ(s.Below(sign), "45 m");
    s.game.Set(alex.transform, "position", sc::Vec3{0, 0, 12});
    s.Seconds(1);
    CHECK_EQ(s.Below(sign), "");
    s.game.Set(alex.transform, "position", sc::Vec3{0, 0, 120});
    s.Seconds(1);
    CHECK_EQ(s.Below(sign), "120 m");
    s.game.Set(link, "IsActive", false);  // one looks the other way
    s.Seconds(1);
    CHECK_EQ(s.Below(sign), "");
}

TEST(FriendDistance_ASignGoesToSomebodyElse) {
    Signs s;
    auto alex = s.Join("Alex", {0, 0, 120});
    auto kim = s.Join("Kim", {0, 0, 60});
    Obj* sign = s.Sign("Alex");
    Obj* a = s.Hang(alex, sign);
    Obj* b = s.Hang(kim, nullptr);
    s.Seconds(1);
    CHECK_EQ(s.Below(sign), "120 m");
    s.game.Set(a, "IsActive", false);
    s.game.Field<Obj*>(b, "_playerNameLinkedUi") = sign;
    s.Seconds(1);
    CHECK_EQ(s.Below(sign), "60 m");
    CHECK_EQ(sc::unity::ChildCount(sc::unity::TransformOf(sign)), 1);
}

TEST(FriendDistance_NotThroughTheRock) {
    Signs s;
    auto alex = s.Join("Alex", {0, 0, 120});
    Obj* sign = s.Sign("Alex");
    s.Hang(alex, sign);
    s.game.Set(alex.state, "caveMask", kCave);
    s.Seconds(1);
    CHECK_EQ(s.Below(sign), "");
}

TEST(FriendDistance_LeavesNothing) {
    Signs s;
    auto alex = s.Join("Alex", {0, 0, 120});
    Obj* sign = s.Sign("Alex");
    s.Hang(alex, sign);
    for (int i = 0; i < 5; ++i) {
        s.Switch(true);
        s.Seconds(1);
        CHECK_EQ(s.Below(sign), "120 m");
        s.Switch(false);
        CHECK_EQ(s.Below(sign), "");
    }
    s.Switch(true);
    s.Seconds(1);
    s.game.Kill(sign);
    s.Seconds(1);
    CHECK(s.State() == sc::runner::State::kRunning);
}

TEST(Friends_PretendedOnesDoWhenAlone) {
    Company c("friend_down", sc::Role::kSingle);
    sc::friends::Friend alex;
    alex.name = "Alex";
    alex.entity = c.game.NewGameObject("Alex");
    c.game.Set(sc::unity::TransformOf(alex.entity), "position", sc::Vec3{0, 0, 85});
    sc::friends::Pretended().push_back(alex);
    c.Seconds(1);
    CHECK(sc::friends::Now(c.game.frame).known);
    sc::friends::Pretended()[0].down = true;
    c.Seconds(1);
    CHECK_EQ(c.told.size(), 1u);
    CHECK_EQ(c.told.back(), "Alex is down: 85 m, ahead");
    sc::friends::Friend me;
    CHECK(sc::friends::ReadOwn(c.game.frame, &me));
    CHECK_EQ(me.name, "Me");
    ++c.game.frame.world;
    c.Seconds(5);
    CHECK(!sc::friends::Now(c.game.frame).known);
}

TEST(Friends_AHostMayOwnThemAll) {
    Company c("friend_down", sc::Role::kServer);
    auto alex = c.Join("Alex", {0, 0, 50});
    c.game.Set(alex.entity, "isOwner", true);
    c.Seconds(1);
    CHECK_EQ(sc::friends::Now(c.game.frame).others.size(), 1u);
    // Without the player's own entity in reach, the one the computer owns is left out.
    sc::unity::SetParent(c.game.frame.player, nullptr, false);
    c.Seconds(1);
    CHECK_EQ(sc::friends::Now(c.game.frame).others.size(), 0u);
}
