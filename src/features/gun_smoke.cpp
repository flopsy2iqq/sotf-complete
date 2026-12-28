// Powder smoke that stays for a moment in front of a gun that was fired, drifts
// off with the wind, and curls from the barrel after several shots.
//
// The game's muzzle flash has smoke of its own, a dozen flecks that live 0.1 to
// 0.3 s: gone before the eye finds them. This adds the slow part. The smoke uses
// the lit dust of the game (life_fx.h), so it is as dark at night as everything
// else and glows with no light of its own.
#include "life_fx.h"
#include "sound_loud.h"

namespace sc {
namespace {

SC_BINDINGS("gun_smoke");
SC_CLASS(LocalPlayer, "TheForest.Utils", "LocalPlayer");
SC_METHOD(PlayerItems, LocalPlayer, "static TheForest.Items.Inventory.PlayerInventory get_Inventory()", Obj*());
SC_CLASS(Inventory, "TheForest.Items.Inventory", "PlayerInventory");
SC_METHOD(RightHandItem, Inventory, "Sons.Inventory.ItemInstance get_RightHandItem()", Obj*(Obj*));
// Made when the inventory wakes up. Without them the method above throws.
SC_FIELD(HandSlots, Inventory, "Sons.Inventory.ItemInstance[] _equipmentSlots", Obj*);
SC_CLASS(ItemInstance, "Sons.Inventory", "ItemInstance");
SC_FIELD(ItemObject, ItemInstance, "UnityEngine.GameObject <ItemObject>k__BackingField", Obj*);
SC_CLASS(RangedWeapon, "Sons.Weapon", "RangedWeapon");
SC_FIELD(VisualMuzzle, RangedWeapon, "UnityEngine.Transform _projectileVisualTransform", Obj*);
SC_FIELD(Muzzle, RangedWeapon, "UnityEngine.Transform _projectileTransform", Obj*);

constexpr float kOwn = 2.6f;        // metres: a shot from there is the player's own
constexpr float kBarrelSeconds = 2.6f;

const life::Recipe kSmoke{.look = {.name = "sotf-complete gun smoke",
                                   .maxParticles = 140,
                                   .rate = 0,
                                   .gravity = -0.012f,
                                   .turbulence = 0.16f,
                                   .turbulenceScale = 0.8f,
                                   .fade = 0.08f,
                                   .fadeOut = 0.85f},
                          .shape = life::Shape::kPuff,
                          .soft = 0.3f,
                          .nearFrom = 0.22f,
                          .nearTo = 0.7f,
                          .growFrom = 0.45f,
                          .growTo = 2.8f,
                          .brake = 0.13f,
                          .largest = 0.7f};

class GunSmoke final : public Feature {
public:
    GunSmoke()
        : Feature({.id = "gun_smoke",
                   .section = "particles",
                   .title = {"Gun smoke", "Пороховой дым"},
                   .help = {"Smoke hangs in the air for a moment after a shot and drifts with the wind. After several "
                            "shots it curls from the barrel.",
                            "После выстрела дым ненадолго повисает в воздухе, и его сносит ветром. После нескольких "
                            "выстрелов он вьётся из ствола."},
                   .everyFrame = true,
                   .bindings = &sc_bindings,
                   .needs = {life::Ready, fmod::Ready}}) {}

    Option<float> amount{this, "amount", 1, 0.25f, 2, {"How much smoke", "Сколько дыма"}, 0.25f};

    void Tick(const Frame& frame) override {
        if (smoke_.WarmUp(kSmoke, frame)) Rehearse(frame);
        sound::Loud& loud = sound::Loud::Get();
        loud.Update(frame);
        bool shot = false, quiet = false;
        for (const sound::Loud::Sound& s : loud.New())
            if (s.what->noise == sound::Noise::kShot && s.distance < kOwn) {
                shot = true;
                quiet = s.suppressed;
            }
        heat_ = std::max(heat_ - frame.gameDt * 0.12f, 0.0f);
        if (!shot && frame.now > barrelUntil_) return;
        if (frame.underwater || frame.inInventory || !smoke_.Make(kSmoke, frame.now)) return;
        Vec3 at{}, way = frame.cameraForward;
        const bool held = FindMuzzle(frame, &at);
        if (shot) {
            heat_ = std::min(heat_ + 0.17f, 1.0f);
            Fire(at, way, quiet ? 0.45f : 1.0f, amount, frame);
            barrelUntil_ = held && heat_ > 0.3f ? frame.now + kBarrelSeconds : 0;
            if (!told_) LOGI("gun_smoke: the first shot%s", held ? "" : ", the barrel was not found: from the camera");
            told_ = true;
        } else if (held) {
            Curl(at, frame);
        } else {
            barrelUntil_ = 0;  // put away
        }
    }

    void Reset() override {
        smoke_.Destroy();
        heat_ = owed_ = 0;
        barrelUntil_ = 0;
    }

private:
    // The way the game itself goes from the hand to what is in it. Without a gun
    // there, a point where a barrel would be.
    static bool FindMuzzle(const Frame& frame, Vec3* at) {
        *at = frame.cameraPos + frame.cameraForward * 0.75f + Rotate(frame.cameraRot, {0.06f, -0.08f, 0});
        Obj* items = PlayerItems();
        Obj* item = unity::Alive(items) && HandSlots.Get(items) ? RightHandItem(items) : nullptr;
        Obj* object = item ? ItemObject.Get(item) : nullptr;
        if (!unity::Alive(object)) return false;
        Obj* gun = unity::GetComponentInChildren(object, RangedWeapon, true);
        if (!gun) return false;
        Obj* muzzle = VisualMuzzle.Get(gun);
        if (!unity::Alive(muzzle)) muzzle = Muzzle.Get(gun);
        if (!unity::Alive(muzzle)) return false;
        const Vec3 found = unity::Position(muzzle);
        const float ahead = Dot(found - frame.cameraPos, frame.cameraForward);
        // The game moves this point to the camera for some weapons while one aims.
        if (ahead < 0.25f || Distance(found, frame.cameraPos) > 1.8f) return true;
        *at = found;
        return true;
    }

    // The first shot took 15 ms. Behind the black screen or in the pause menu
    // everything it does is done once, with puffs that cannot be seen.
    void Rehearse(const Frame& frame) {
        Vec3 at{};
        // With empty hands the search for a gun has nothing to go through but the player.
        if (!FindMuzzle(frame, &at) && unity::Alive(frame.player))
            unity::GetComponentInChildren(frame.player, RangedWeapon, true);
        Fire(at, frame.cameraForward, 1, 0, frame);
    }

    Vec3 Drift(const Frame& frame) const {
        return frame.inCave || frame.room >= Room::kWalls ? Vec3{0, 0, 0} : life::Wind(frame) * 0.35f;
    }

    // thick 0: puffs that cannot be seen.
    void Fire(Vec3 at, Vec3 way, float strength, float thick, const Frame& frame) {
        const int puffs = static_cast<int>(std::lround(9 * strength * std::sqrt(static_cast<float>(amount))));
        for (int i = 0; i < puffs; ++i) {
            // A jet: the first ones fly far, the last stay at the barrel.
            const float t = static_cast<float>(i) / static_cast<float>(std::max(puffs - 1, 1));
            const Vec3 side = dice_.Sideways() * dice_.In(0, 0.22f) + Vec3{0, dice_.Around(0.14f), 0};
            smoke_.Put({.position = at + way * dice_.In(0.02f, 0.12f),
                        .velocity = way * Lerp(3.4f, 0.35f, t) + side + Drift(frame) + Vec3{0, 0.1f, 0},
                        .size = dice_.In(0.12f, 0.2f),
                        .lifetime = dice_.In(1.1f, 2.4f),
                        .rotation = dice_.In(0, 6.28f),
                        .color = {0.82f, 0.83f, 0.85f, Clamp01(0.27f * thick * dice_.In(0.6f, 1))}});
        }
    }

    // A thin thread that gets thinner until it ends.
    void Curl(Vec3 at, const Frame& frame) {
        const float left = static_cast<float>(barrelUntil_ - frame.now) / kBarrelSeconds;
        owed_ += frame.gameDt * 16 * heat_;
        for (; owed_ >= 1; owed_ -= 1)
            smoke_.Put({.position = at,
                        .velocity = dice_.Sideways() * 0.04f + Vec3{0, dice_.In(0.2f, 0.32f), 0} + Drift(frame) * 0.6f,
                        .size = dice_.In(0.035f, 0.055f),
                        .lifetime = dice_.In(0.9f, 1.5f),
                        .rotation = dice_.In(0, 6.28f),
                        .color = {0.85f, 0.86f, 0.88f, Clamp01(0.3f * amount * left)}});
    }

    life::Emitter smoke_;
    life::Dice dice_;
    float heat_ = 0, owed_ = 0;  // 0..1 after six shots; puffs, as a fraction
    double barrelUntil_ = 0;
    bool told_ = false;
};

SC_FEATURE(GunSmoke);

}  // namespace
}  // namespace sc
