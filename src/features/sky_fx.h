#pragma once
// What the features of the sky and the air have in common: where the sun and the
// moon stand and how thick the clouds are, pictures that hang in the sky, and
// spots on the ground that the player will see.
#include <string>
#include <vector>

#include "life_fx.h"

namespace sc::sky {

bool Ready(std::string* error);  // for FeatureInfo::needs

// Of the game's clouds, which know both lights. Read anew on every tick, for a
// few getters.
struct State {
    bool known = false;  // false while a world is still being built
    Obj* sun = nullptr;  // the UnityEngine.Light of each
    Obj* moon = nullptr;
    Vec3 toSun{0, 1, 0}, toMoon{0, 1, 0};  // directions, length 1
    Quat sunRotation = kIdentity, moonRotation = kIdentity;  // they shine along their z axis
    float sunHeight = -90, moonHeight = -90;  // degrees above the horizon
    float storm = 0;  // the game's storm factor: 0 clear, 0.1 light rain, 0.25 medium, 0.7 heavy
};
State Look();

// A spot at the height of the eye, up to spread radians to either side of where
// the player looks and between nearest and farthest metres away.
Vec3 Ahead(const Frame& frame, life::Dice& dice, float spread, float nearest, float farthest);
// What lies under a spot: a ray from above metres over it, for reach metres down.
bool Below(Vec3 spot, float above, float reach, RaycastHit* hit);
// The height of the sea; on a beach there are no leaves and no snow.
constexpr float kSea = 14;

// The rotation whose z axis is forward and whose x axis lies as close to right
// as it can.
Quat Facing(Vec3 forward, Vec3 right);

// A direction by its compass angle (0 is +z, 90 is +x) and height, in degrees.
Vec3 Direction(float yaw, float height);

struct Shape {
    std::vector<Vec3> points;
    std::vector<Vec2> places;  // in the texture, one per point
    std::vector<int32_t> triangles;
};
// Parts of cones around the z axis, open towards the eye at the origin: a part
// spans the angles from[i]..to[i] away from the axis, in degrees, and all parts
// together the texture from left to right, by their angles between the least
// and the greatest one. distances: one such ring in each of them, in metres.
struct Span {
    float from, to;
};
Shape Rings(const std::vector<Span>& spans, const std::vector<float>& distances, int segments);
// 1 by 1 metre around the origin, facing -z.
Shape Quad();

// A picture that adds its light to what is behind it. Its colours are those of
// the finished image: 1 is about white by day and at night, whatever the
// exposure. Nothing is lit by it, the fog does not dim it, and everything of the
// world that is nearer hides it.
class Picture {
public:
    using Paint = Color (*)(float u, float v);  // u, v 0..1, v upwards
    // Makes it, once; returns at once when it is there. False while the game has
    // no shader for it (that is logged, and asked again every few seconds).
    bool Make(const char* name, const Shape& shape, int width, int height, Paint paint, double now);
    explicit operator bool() const { return static_cast<bool>(object_); }
    // color is light, linear: 1 is about white in the finished image, whatever the exposure.
    void Show(Vec3 position, Quat rotation, Vec3 scale, Color color);
    void Hide();
    bool Shown() const { return shown_; }
    void Destroy();

private:
    unity::OwnObject object_;
    ManagedRef mesh_, material_, texture_;
    double nextTry_ = -1e9;
    bool shown_ = false, told_ = false;
    Color color_{-1, 0, 0, 0};
};

}  // namespace sc::sky
