#pragma once
// Small animals made of a few triangles: birds, a bat, butterflies, dragonflies
// and a fish. Nothing here knows the game; it is geometry and colour only, so a
// picture of it can be made without the game (docs/DEVELOPING.md).
//
// An animal is drawn at its place in the world, turned the way it flies, with its
// wings where the beat has them. At the sizes at which they are seen, 10 to 100
// pixels, the outline and the movement of the wings are all that counts.
//
// Colours are shares of light that is thrown back, in linear light: the game's
// own light falls on them.
#include <array>
#include <vector>

#include "types.h"

namespace sc::life {

inline Color Shade(Color c, float times, float alpha = 1) { return {c.r * times, c.g * times, c.b * times, c.a * alpha}; }

// What is drawn in this frame: triangles, seen from both sides.
class Canvas {
public:
    struct Face {
        Vec3 at[3];
        Color color[3];
        Vec3 normal;  // to the side of the eye
    };
    void Begin(Vec3 eye) {
        eye_ = eye;
        faces_.clear();
    }
    void Triangle(Vec3 a, Vec3 b, Vec3 c, Color ca, Color cb, Color cc) {
        const Vec3 normal = Normalized(Cross(b - a, c - a));
        // Turned over where that is needed, so that the eye always sees a front,
        // which goes round clockwise.
        if (Dot(normal, eye_ - a) < 0) faces_.push_back({{a, c, b}, {ca, cc, cb}, normal * -1.0f});
        else faces_.push_back({{a, b, c}, {ca, cb, cc}, normal});
    }
    void Triangle(Vec3 a, Vec3 b, Vec3 c, Color color) { Triangle(a, b, c, color, color, color); }
    // Whether the eye sees the side of a flat piece that `up` points away from.
    bool FromBelow(Vec3 at, Vec3 up) const { return Dot(up, eye_ - at) < 0; }
    // The farthest first: nothing hides what lies behind it but what is drawn later.
    void Sort() {
        const auto away = [this](const Face& f) { return SqrDistance((f.at[0] + f.at[1] + f.at[2]) * (1.0f / 3), eye_); };
        std::sort(faces_.begin(), faces_.end(), [&](const Face& a, const Face& b) { return away(a) > away(b); });
    }
    const std::vector<Face>& Faces() const { return faces_; }
    Vec3 Eye() const { return eye_; }

private:
    Vec3 eye_{};
    std::vector<Face> faces_;
};

// Where an animal is and how it is turned; size is what 1 means in its own measure.
struct Body {
    Vec3 at{};
    Vec3 right{1, 0, 0}, up{0, 1, 0}, forward{0, 0, 1};
    float size = 1;
    Vec3 Place(float x, float y, float z) const { return at + (right * x + up * y + forward * z) * size; }
    Vec3 Place(Vec3 p) const { return Place(p.x, p.y, p.z); }
};

// Looks along `way` and leans by `bank` radians, to the right when it is above 0.
inline Body Facing(Vec3 at, Vec3 way, float bank, float size) {
    Body b;
    b.at = at;
    b.size = size;
    b.forward = Normalized(way);
    if (Dot(b.forward, b.forward) < 0.5f) b.forward = {0, 0, 1};
    const Vec3 side = Cross({0, 1, 0}, b.forward);
    b.right = Dot(side, side) > 1e-4f ? Normalized(side) : Vec3{1, 0, 0};
    b.up = Cross(b.forward, b.right);
    const float c = std::cos(bank), s = std::sin(bank);
    const Vec3 right = b.right * c - b.up * s;
    b.up = b.up * c + b.right * s;
    b.right = right;
    return b;
}

// ---- Birds. Everything is measured in half wingspans, so size is that in metres.

// They are drawn larger than life: at its true size a crow over the next trees is
// a dot of ten pixels, and with its wings up or down only half as wide.
inline constexpr float kLargerBirds = 1.7f;

// Too small in the picture for all its triangles: less than 12 pixels for one wing.
inline bool Coarse(float size, float distance) { return size * 49 < distance; }

struct BirdLook {
    float half;        // half the wingspan, metres
    float chord;       // how broad the wing is at the body
    float wrist;       // where along the wing it bends
    float swept;       // how far the tip lies behind the shoulder
    float blunt;       // how broad the wing still is near the tip
    float neck, tail;  // how far the beak and the end of the tail are from the shoulder
    float girth;       // half the thickness of the body
    float slim;        // the neck, as a share of that
    float fan;         // half the breadth of the tail
    float rise;        // radians the wings stand up when it glides
    float beat;        // radians a wing goes up and down
    float hertz;       // beats a second
    Color back, belly, wing, under, tip, head;
};

inline constexpr BirdLook kCrow{.half = 0.48f, .chord = 0.36f, .wrist = 0.46f, .swept = 0.16f, .blunt = 0.24f,
                                .neck = 0.42f, .tail = 0.56f, .girth = 0.115f, .slim = 0.62f, .fan = 0.13f, .rise = 0.12f, .beat = 0.62f,
                                .hertz = 3.6f,
                                .back = {0.011f, 0.011f, 0.013f, 1}, .belly = {0.012f, 0.012f, 0.013f, 1},
                                .wing = {0.013f, 0.013f, 0.016f, 1}, .under = {0.022f, 0.022f, 0.024f, 1},
                                .tip = {0.010f, 0.010f, 0.011f, 1}, .head = {0.009f, 0.009f, 0.010f, 1}};
inline constexpr BirdLook kGoose{.half = 0.82f, .chord = 0.30f, .wrist = 0.48f, .swept = 0.24f, .blunt = 0.15f,
                                 .neck = 0.72f, .tail = 0.40f, .girth = 0.115f, .slim = 0.36f, .fan = 0.09f, .rise = 0.05f, .beat = 0.55f,
                                 .hertz = 3.9f,
                                 .back = {0.105f, 0.08f, 0.055f, 1}, .belly = {0.16f, 0.14f, 0.115f, 1},
                                 .wing = {0.08f, 0.062f, 0.044f, 1}, .under = {0.065f, 0.055f, 0.045f, 1},
                                 .tip = {0.035f, 0.03f, 0.026f, 1}, .head = {0.012f, 0.012f, 0.012f, 1}};
inline constexpr BirdLook kSmallBird{.half = 0.25f, .chord = 0.42f, .wrist = 0.42f, .swept = 0.30f, .blunt = 0.12f,
                                     .neck = 0.42f, .tail = 0.60f, .girth = 0.15f, .slim = 0.72f, .fan = 0.10f, .rise = 0.05f,
                                     .beat = 0.95f, .hertz = 7.5f,
                                     .back = {0.05f, 0.042f, 0.034f, 1}, .belly = {0.08f, 0.066f, 0.052f, 1},
                                     .wing = {0.045f, 0.038f, 0.031f, 1}, .under = {0.05f, 0.042f, 0.034f, 1},
                                     .tip = {0.025f, 0.021f, 0.018f, 1}, .head = {0.04f, 0.034f, 0.028f, 1}};
inline constexpr BirdLook kHawk{.half = 0.66f, .chord = 0.44f, .wrist = 0.44f, .swept = 0.08f, .blunt = 0.30f,
                                .neck = 0.34f, .tail = 0.56f, .girth = 0.10f, .slim = 0.68f, .fan = 0.22f, .rise = 0.17f, .beat = 0.5f,
                                .hertz = 2.4f,
                                .back = {0.07f, 0.045f, 0.027f, 1}, .belly = {0.17f, 0.13f, 0.09f, 1},
                                .wing = {0.065f, 0.042f, 0.026f, 1}, .under = {0.13f, 0.10f, 0.07f, 1},
                                .tip = {0.02f, 0.015f, 0.012f, 1}, .head = {0.07f, 0.045f, 0.027f, 1}};

// beat: where its wings are, in radians of the beat. power 0: it glides, 1: it
// beats as hard as it can. simple: a third of the triangles, for what is small in
// the image. 8 or 29 triangles.
inline void DrawBird(Canvas& canvas, const Body& body, const BirdLook& look, float beat, float power, float alpha,
                     bool simple) {
    const float inner = look.rise + power * (look.beat * std::sin(beat) + 0.12f);
    const float outer = inner - 0.10f * (1 - power) + power * look.beat * 0.75f * std::sin(beat - 0.95f);
    // On the way up a wing is half closed.
    const float fold = power * 0.55f * std::max(std::cos(beat), 0.0f);
    const float ci = std::cos(inner), si = std::sin(inner), co = std::cos(outer), so = std::sin(outer);
    const float lift = -0.07f * power * std::sin(beat);  // the body goes the other way
    const float root = look.girth * 0.8f, c = look.chord;
    for (const float side : {-1.0f, 1.0f}) {
        const auto place = [&](float x, float z) {
            x = root + (x - root) * (1 - 0.35f * fold);
            z -= fold * 0.35f * x * x;
            const float in = std::min(x, look.wrist), out = std::max(x - look.wrist, 0.0f);
            return body.Place(side * (in * ci + out * co), lift + in * si + out * so, z + 0.02f);
        };
        const Vec3 rootFront = place(root, c * 0.55f), rootBack = place(root, -c * 0.45f);
        const Vec3 wristFront = place(look.wrist, c * 0.62f - look.swept * 0.1f);
        const Vec3 wristBack = place(look.wrist, -c * 0.42f - look.swept * 0.15f);
        const Vec3 tip = place(1, -look.swept);
        const Vec3 up = body.up * ci - body.right * (side * si);
        const bool below = canvas.FromBelow(body.at, up);
        const Color inside = Shade(below ? look.under : look.wing, 1, alpha);
        const Color outside = Shade(look.tip, below ? 1.6f : 1.0f, alpha);
        canvas.Triangle(rootFront, wristFront, rootBack, inside);
        canvas.Triangle(wristFront, wristBack, rootBack, inside, Lerp(inside, outside, 0.45f), inside);
        if (simple) {
            canvas.Triangle(wristFront, tip, wristBack, inside, outside, Lerp(inside, outside, 0.45f));
            continue;
        }
        const Vec3 tipFront = place(0.86f, c * 0.28f - look.swept * 0.55f);
        const Vec3 tipBack = place(0.86f, -look.blunt - look.swept * 0.75f);
        canvas.Triangle(wristFront, tipFront, wristBack, inside, outside, Lerp(inside, outside, 0.45f));
        canvas.Triangle(tipFront, tipBack, wristBack, outside, outside, Lerp(inside, outside, 0.45f));
        canvas.Triangle(tipFront, tip, tipBack, outside);
    }
    const float g = look.girth;
    const Vec3 beak = body.Place(0, lift - g * 0.1f, look.neck), end = body.Place(0, lift, -look.tail);
    const bool below = canvas.FromBelow(body.at, body.up);
    const Color back = Shade(look.back, 1, alpha), belly = Shade(look.belly, 1, alpha), head = Shade(look.head, 1, alpha);
    if (simple) {
        const Color side = below ? belly : back;
        canvas.Triangle(beak, body.Place(g, lift, 0), body.Place(-look.fan, lift, -look.tail), head, side, side);
        canvas.Triangle(beak, body.Place(0, lift + g, 0), body.Place(0, lift - g, -0.1f), head, back, belly);
        return;
    }
    // Four sides from the beak over the neck to the widest part and on to the tail.
    const auto ring = [&](size_t i, float z, float thick) {
        constexpr float kX[] = {0, 1, 0, -1}, kY[] = {1, 0, -1.1f, 0};
        return body.Place(kX[i] * g * thick, lift + kY[i] * g * thick, z);
    };
    const Color rings[] = {back, Lerp(back, belly, 0.5f), belly, Lerp(back, belly, 0.5f)};
    const Color rear = Lerp(back, belly, 0.3f);
    const float neck = Lerp(0.06f, look.neck, 0.45f), rump = -look.tail * 0.5f;
    for (size_t i = 0; i < 4; ++i) {
        const size_t j = (i + 1) % 4;
        const Vec3 a = ring(i, neck, look.slim), b = ring(j, neck, look.slim);
        const Vec3 c0 = ring(i, 0.06f, 1), c1 = ring(j, 0.06f, 1);
        canvas.Triangle(beak, a, b, head);
        canvas.Triangle(a, c0, c1, head, rings[i], rings[j]);
        canvas.Triangle(a, c1, b, head, rings[j], head);
        canvas.Triangle(c0, c1, body.Place(0, lift, rump - 0.12f), rings[i], rings[j], rear);
    }
    const Color fan = below ? Shade(look.under, 0.8f, alpha) : back;
    const float broad = look.fan;
    const Vec3 left = body.Place(-g * 0.6f, lift, rump), right = body.Place(g * 0.6f, lift, rump);
    canvas.Triangle(left, body.Place(-broad, lift, -look.tail * 0.94f), right, fan);
    canvas.Triangle(right, body.Place(-broad, lift, -look.tail * 0.94f), body.Place(broad, lift, -look.tail * 0.94f), fan);
    canvas.Triangle(body.Place(-broad, lift, -look.tail * 0.94f), end, body.Place(broad, lift, -look.tail * 0.94f), fan);
}

// ---- A bat: skin between long fingers, with a scalloped edge. 20 triangles; size
// is half its wingspan.

inline void DrawBat(Canvas& canvas, const Body& body, float beat, float alpha) {
    constexpr Color kSkin{0.008f, 0.006f, 0.005f, 1}, kFur{0.010f, 0.008f, 0.006f, 1};
    const float arm = 0.15f + 0.85f * std::sin(beat), hand = arm + 0.65f * std::sin(beat - 1.0f);
    const float fold = 0.5f * std::max(std::cos(beat), 0.0f);
    const float lift = -0.10f * std::sin(beat);
    const Color skin = Shade(kSkin, 1, alpha), fur = Shade(kFur, 1, alpha);
    for (const float side : {-1.0f, 1.0f}) {
        const auto place = [&](float x, float z) {
            x = 0.05f + (x - 0.05f) * (1 - 0.4f * fold);
            const float in = std::min(x, 0.42f), out = std::max(x - 0.42f, 0.0f);
            return body.Place(side * (in * std::cos(arm) + out * std::cos(hand)),
                              lift + in * std::sin(arm) + out * std::sin(hand), z - fold * 0.3f * x);
        };
        const Vec3 wrist = place(0.42f, 0.27f);
        const Vec3 edge[] = {place(1.0f, -0.04f), place(0.76f, -0.12f), place(0.68f, -0.36f), place(0.47f, -0.20f),
                             place(0.33f, -0.42f), place(0.18f, -0.24f), place(0.05f, -0.34f)};
        for (size_t i = 0; i + 1 < std::size(edge); ++i) canvas.Triangle(wrist, edge[i], edge[i + 1], skin);
        canvas.Triangle(wrist, edge[6], place(0.05f, 0.12f), skin);
        canvas.Triangle(body.Place(side * 0.02f, lift + 0.05f, 0.18f), body.Place(side * 0.10f, lift + 0.15f, 0.17f),
                        body.Place(side * 0.08f, lift + 0.03f, 0.13f), fur);  // an ear
    }
    canvas.Triangle(body.Place(0, lift, 0.26f), body.Place(0.10f, lift, 0), body.Place(-0.10f, lift, 0), fur);
    canvas.Triangle(body.Place(0, lift, -0.32f), body.Place(0.10f, lift, 0), body.Place(-0.10f, lift, 0), fur);
    canvas.Triangle(body.Place(0, lift, 0.24f), body.Place(0, lift + 0.09f, 0), body.Place(0, lift - 0.09f, -0.05f), fur);
    canvas.Triangle(body.Place(0, lift, -0.30f), body.Place(0, lift + 0.08f, 0), body.Place(0, lift - 0.09f, -0.05f), fur);
}

// ---- A butterfly. 14 triangles; size is the length of a fore wing.

struct ButterflyLook {
    Color inner, outer, body;
};
inline constexpr std::array<ButterflyLook, 5> kButterflies{{
    {{0.95f, 0.78f, 0.05f, 1}, {0.92f, 0.66f, 0.03f, 1}, {0.05f, 0.04f, 0.02f, 1}},     // brimstone
    {{0.92f, 0.92f, 0.86f, 1}, {0.84f, 0.84f, 0.78f, 1}, {0.05f, 0.05f, 0.05f, 1}},     // white
    {{0.95f, 0.34f, 0.02f, 1}, {0.72f, 0.17f, 0.01f, 1}, {0.03f, 0.02f, 0.015f, 1}},    // copper
    {{0.22f, 0.45f, 0.96f, 1}, {0.13f, 0.28f, 0.90f, 1}, {0.04f, 0.04f, 0.06f, 1}},     // blue
    {{0.90f, 0.12f, 0.04f, 1}, {0.95f, 0.72f, 0.38f, 1}, {0.03f, 0.02f, 0.015f, 1}},    // red, with a light edge
}};

// open: radians between a wing and the ground; 0 lies flat, 1.5 stands up.
inline void DrawButterfly(Canvas& canvas, const Body& body, const ButterflyLook& look, float open, float alpha) {
    const float c = std::cos(open), s = std::sin(open);
    const Color inner = Shade(look.inner, 1, alpha), outer = Shade(look.outer, 1, alpha), dark = Shade(look.body, 1, alpha);
    const Color middle = Lerp(inner, outer, 0.25f);
    for (const float side : {-1.0f, 1.0f}) {
        const auto place = [&](float x, float z) { return body.Place(side * x * c, x * s, z); };
        const Vec3 root = place(0.02f, 0.06f);
        // The fore wing, then the rounder one behind it.
        canvas.Triangle(root, place(0.52f, 0.60f), place(0.92f, 0.62f), inner, middle, outer);
        canvas.Triangle(root, place(0.92f, 0.62f), place(0.90f, 0.22f), inner, outer, outer);
        canvas.Triangle(root, place(0.90f, 0.22f), place(0.62f, -0.02f), inner, outer, middle);
        const Vec3 hind = place(0.02f, 0.0f);
        canvas.Triangle(hind, place(0.64f, 0.02f), place(0.74f, -0.34f), inner, middle, outer);
        canvas.Triangle(hind, place(0.74f, -0.34f), place(0.46f, -0.66f), inner, outer, outer);
        canvas.Triangle(hind, place(0.46f, -0.66f), place(0.12f, -0.50f), inner, outer, middle);
    }
    canvas.Triangle(body.Place(0, 0, 0.32f), body.Place(0.045f, 0, -0.1f), body.Place(-0.045f, 0, -0.1f), dark);
    canvas.Triangle(body.Place(0, 0.05f, 0.1f), body.Place(0, -0.05f, 0.1f), body.Place(0, 0, -0.46f), dark);
}

// ---- A dragonfly. 18 triangles; size is its length. The wings beat too fast for
// the eye: each is a blur between two places. It is twice as stout as a real one,
// whose body would be thinner than a pixel.

struct DragonflyLook {
    Color body, tail;
};
inline constexpr std::array<DragonflyLook, 4> kDragonflies{{
    {{0.05f, 0.34f, 0.62f, 1}, {0.05f, 0.46f, 0.96f, 1}},  // blue
    {{0.12f, 0.50f, 0.12f, 1}, {0.16f, 0.80f, 0.20f, 1}},  // green
    {{0.60f, 0.10f, 0.03f, 1}, {0.95f, 0.13f, 0.03f, 1}},  // red
    {{0.62f, 0.38f, 0.05f, 1}, {0.95f, 0.66f, 0.06f, 1}},  // gold
}};

inline void DrawDragonfly(Canvas& canvas, const Body& body, const DragonflyLook& look, float beat, float alpha) {
    const Color thorax = Shade(look.body, 1, alpha), tail = Shade(look.tail, 1, alpha);
    const Color wing{0.85f, 0.90f, 0.93f, 0.48f * alpha}, tip{0.75f, 0.82f, 0.86f, 0.30f * alpha};
    for (int pair = 0; pair < 2; ++pair) {
        const float up = 0.28f * std::sin(beat + 1.6f * static_cast<float>(pair)) + 0.06f, z = pair ? 0.20f : 0.29f;
        for (const float side : {-1.0f, 1.0f}) {
            const auto place = [&](float x, float dz) {
                return body.Place(side * x * std::cos(up), 0.035f + x * std::sin(up), z + dz);
            };
            const float back = pair ? -0.16f : 0.03f;
            const Vec3 root = place(0.03f, 0), front = place(0.60f, back + 0.06f), end = place(0.66f, back - 0.02f);
            canvas.Triangle(root, front, end, wing, tip, tip);
            canvas.Triangle(root, end, place(0.42f, back * 0.7f - (pair ? 0.12f : 0.09f)), wing, tip, wing);
        }
    }
    const auto strip = [&](float x, float y, float from, float to, float wide, float thin, Color a, Color b) {
        const Vec3 p = body.Place(-x * wide, -y * wide, from), q = body.Place(x * wide, y * wide, from);
        const Vec3 r = body.Place(-x * thin, -y * thin, to), t = body.Place(x * thin, y * thin, to);
        canvas.Triangle(p, q, r, a, a, b);
        canvas.Triangle(q, t, r, a, b, b);
    };
    for (int turn = 0; turn < 2; ++turn) {
        const float x = turn ? 0.0f : 1.0f, y = turn ? 1.0f : 0.0f;
        strip(x, y, 0.42f, 0.12f, 0.085f, 0.075f, thorax, thorax);
        strip(x, y, 0.12f, -0.58f, 0.052f, 0.040f, tail, tail);
    }
    canvas.Triangle(body.Place(0, 0.01f, 0.48f), body.Place(0.10f, 0, 0.39f), body.Place(-0.10f, 0, 0.39f), thorax);
    canvas.Triangle(body.Place(0, 0.08f, 0.41f), body.Place(0, -0.08f, 0.41f), body.Place(0, 0, 0.49f), thorax);
}

// ---- A fish out of the water. 31 triangles; size is half its length. bend is how
// far it is curved to one side.

inline void DrawFish(Canvas& canvas, const Body& body, float bend, float alpha) {
    const Color back{0.035f, 0.05f, 0.045f, alpha}, side{0.42f, 0.44f, 0.42f, alpha}, belly{0.68f, 0.68f, 0.64f, alpha};
    const Color fin{0.10f, 0.11f, 0.10f, alpha};
    // Along the fish, from the nose to the root of the tail: where, how high, how thick.
    constexpr float kAt[] = {1.0f, 0.52f, 0.05f, -0.42f, -0.74f};
    constexpr float kHigh[] = {0.0f, 0.20f, 0.25f, 0.15f, 0.055f};
    const auto place = [&](float x, float y, float z) { return body.Place(x + bend * (1 - z) * (1 - z) * 0.18f, y, z); };
    for (size_t i = 0; i + 1 < std::size(kAt); ++i) {
        const float a = kAt[i], b = kAt[i + 1], ha = kHigh[i], hb = kHigh[i + 1];
        for (const float s : {-1.0f, 1.0f}) {
            const Vec3 topA = place(0, ha, a), topB = place(0, hb, b), lowA = place(0, -ha * 0.9f, a), lowB = place(0, -hb * 0.9f, b);
            const Vec3 midA = place(s * ha * 0.42f, 0, a), midB = place(s * hb * 0.42f, 0, b);
            if (i) canvas.Triangle(topA, midA, topB, back, side, back);
            canvas.Triangle(midA, midB, topB, side, side, back);
            if (i) canvas.Triangle(lowA, midA, lowB, belly, side, belly);
            canvas.Triangle(midA, midB, lowB, side, side, belly);
        }
    }
    const Vec3 root = place(0, 0, -0.70f);
    canvas.Triangle(root, place(0, 0.24f, -1.08f), place(0, 0.03f, -0.92f), fin);
    canvas.Triangle(root, place(0, -0.24f, -1.08f), place(0, -0.03f, -0.92f), fin);
    canvas.Triangle(place(0, 0.22f, 0.25f), place(0, 0.38f, -0.02f), place(0, 0.18f, -0.25f), fin);
}

}  // namespace sc::life
