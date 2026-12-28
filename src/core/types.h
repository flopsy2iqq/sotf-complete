#pragma once
// Unity's value types as the game lays them out in memory, and the little
// maths features need. All are plain aggregates without constructors: they are
// passed to and returned from compiled C# functions by value, and only then
// does the compiler pass them the same way.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>
#include <type_traits>

namespace sc {

struct Vec2 {
    float x, y;
};
struct Vec3 {
    float x, y, z;
};
struct Vec4 {
    float x, y, z, w;
};
struct Quat {
    float x, y, z, w;
};
struct Color {
    float r, g, b, a;
};
struct Vec3Int {
    int32_t x, y, z;
};
struct Bounds {
    Vec3 center, extents;
};
struct Rect {
    float x, y, width, height;
};
struct Ray {
    Vec3 origin, direction;
};
struct Matrix4x4 {
    float m[16];  // column by column
};
struct LayerMask {
    int32_t mask;
};
struct RaycastHit {
    Vec3 point;
    Vec3 normal;
    uint32_t face;
    float distance;
    Vec2 uv;
    int32_t collider;  // instance id; unity::HitCollider gives the object
};

// ---- Which C# type a C++ type stands for. bind.h refuses a signature whose
// C++ side does not match, and tools/check_bindings.py compares the size with
// the dump. A feature that passes another struct by value declares it the same
// way, in namespace sc, before its bindings:
//     struct TimeOfDay { int32_t day, hour, min, sec, ms, pad; int64_t ticks; };
//     SC_VALUE_TYPE(TimeOfDay, "Sons.Environment.TimeOfDay", 32);
template <class T>
struct ValueTypeName {
    static constexpr std::string_view value{};
};
#define SC_VALUE_TYPE(CppType, il2cppName, size)                                             \
    template <>                                                                              \
    struct ValueTypeName<CppType> {                                                          \
        static constexpr std::string_view value{il2cppName};                                 \
    };                                                                                       \
    static_assert(sizeof(CppType) == (size), #CppType " has the wrong size");                \
    static_assert(std::is_aggregate_v<CppType> && std::is_trivial_v<CppType>,                \
                  #CppType " must be a plain struct without constructors or initialisers")

SC_VALUE_TYPE(Vec2, "UnityEngine.Vector2", 8);
SC_VALUE_TYPE(Vec3, "UnityEngine.Vector3", 12);
SC_VALUE_TYPE(Vec4, "UnityEngine.Vector4", 16);
SC_VALUE_TYPE(Quat, "UnityEngine.Quaternion", 16);
SC_VALUE_TYPE(Color, "UnityEngine.Color", 16);
SC_VALUE_TYPE(Vec3Int, "UnityEngine.Vector3Int", 12);
SC_VALUE_TYPE(Bounds, "UnityEngine.Bounds", 24);
SC_VALUE_TYPE(Rect, "UnityEngine.Rect", 16);
SC_VALUE_TYPE(Ray, "UnityEngine.Ray", 24);
SC_VALUE_TYPE(Matrix4x4, "UnityEngine.Matrix4x4", 64);
SC_VALUE_TYPE(LayerMask, "UnityEngine.LayerMask", 4);
SC_VALUE_TYPE(RaycastHit, "UnityEngine.RaycastHit", 44);

// ---- Vectors

constexpr Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
constexpr Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
constexpr Vec3 operator*(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
constexpr float Dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
constexpr Vec3 Cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float Length(Vec3 a) { return std::sqrt(Dot(a, a)); }
inline float Distance(Vec3 a, Vec3 b) { return Length(a - b); }
constexpr float SqrDistance(Vec3 a, Vec3 b) { return Dot(a - b, a - b); }
inline Vec3 Normalized(Vec3 a) {
    const float l = Length(a);
    return l > 1e-6f ? a * (1.0f / l) : Vec3{0, 0, 0};
}
constexpr Vec3 Rotate(Quat q, Vec3 v) {
    const Vec3 u{q.x, q.y, q.z};
    const Vec3 t = Cross(u, v) * 2.0f;
    return v + t * q.w + Cross(u, t);
}
// The axes of a rotation in Unity's left-handed space.
constexpr Vec3 Forward(Quat q) { return Rotate(q, {0, 0, 1}); }
constexpr Vec3 Up(Quat q) { return Rotate(q, {0, 1, 0}); }
constexpr Vec3 Right(Quat q) { return Rotate(q, {1, 0, 0}); }
constexpr Quat kIdentity{0, 0, 0, 1};

// ---- Numbers

constexpr float Clamp01(float v) { return v < 0 ? 0.0f : v > 1 ? 1.0f : v; }
constexpr float Lerp(float a, float b, float t) { return a + (b - a) * Clamp01(t); }
constexpr Vec3 Lerp(Vec3 a, Vec3 b, float t) { return a + (b - a) * Clamp01(t); }
constexpr Color Lerp(Color a, Color b, float t) {
    return {Lerp(a.r, b.r, t), Lerp(a.g, b.g, t), Lerp(a.b, b.b, t), Lerp(a.a, b.a, t)};
}
// Where v lies between a and b, 0..1; 0 when a == b.
constexpr float InverseLerp(float a, float b, float v) { return a == b ? 0.0f : Clamp01((v - a) / (b - a)); }
constexpr float SmoothStep(float t) {
    t = Clamp01(t);
    return t * t * (3 - 2 * t);
}
constexpr float MoveTowards(float from, float to, float step) {
    return from < to ? (from + step < to ? from + step : to) : (from - step > to ? from - step : to);
}
// Approaches to by itself at the same speed at any frame rate: after seconds,
// 95 % of the way is done.
inline float Glide(float from, float to, float seconds, float dt) {
    return seconds <= 0 ? to : to + (from - to) * std::exp(-3.0f * dt / seconds);
}
// The engine takes the numbers of a colour as a screen's (sRGB) and turns them
// into light itself: those of a Light, and those of a material wherever its
// shader does not say [HDR]. ToLinear is what the engine does, above 1 as well;
// ToGamma gives the number to write for a wanted light.
inline float ToLinear(float v) {
    return v <= 0.04045f ? v / 12.92f : v < 1 ? std::pow((v + 0.055f) / 1.055f, 2.4f) : std::pow(v, 2.2f);
}
inline float ToGamma(float v) {
    return v <= 0.0031308f ? v * 12.92f : v < 1 ? 1.055f * std::pow(v, 1 / 2.4f) - 0.055f : std::pow(v, 1 / 2.2f);
}
inline float DbToGain(float db) { return std::pow(10.0f, db / 20.0f); }
inline float GainToDb(float gain) { return gain > 1e-5f ? 20.0f * std::log10(gain) : -100.0f; }

}  // namespace sc
