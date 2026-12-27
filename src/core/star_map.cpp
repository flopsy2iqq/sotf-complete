#include "star_map.h"

#include <algorithm>
#include <cmath>
#include <thread>

namespace sc::starmap {
namespace {

// The same numbers on every computer: std::rand and the distributions of <random> are not.
struct Random {
    uint32_t state;
    uint32_t Next() {
        state = state * 747796405u + 2891336453u;
        const uint32_t w = ((state >> ((state >> 28) + 4)) ^ state) * 277803737u;
        return (w >> 22) ^ w;
    }
    float Unit() { return static_cast<float>(Next() >> 8) / 16777216.0f; }
};

float Corner(int x, int y, int z) {
    uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u +
                 static_cast<uint32_t>(z) * 2147483647u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>((h ^ (h >> 16)) >> 8) / 16777216.0f;
}
float Smooth(float t) { return t * t * (3 - 2 * t); }
float Mix(float a, float b, float t) { return a + (b - a) * t; }

float Noise(Vec3 p) {
    const float fx = std::floor(p.x), fy = std::floor(p.y), fz = std::floor(p.z);
    const int x = static_cast<int>(fx), y = static_cast<int>(fy), z = static_cast<int>(fz);
    const float u = Smooth(p.x - fx), v = Smooth(p.y - fy), w = Smooth(p.z - fz);
    const auto row = [&](int dy, int dz) { return Mix(Corner(x, y + dy, z + dz), Corner(x + 1, y + dy, z + dz), u); };
    return Mix(Mix(row(0, 0), row(1, 0), v), Mix(row(0, 1), row(1, 1), v), w);
}
// 0..1, around a half.
float Clouds(Vec3 p, int octaves) {
    float sum = 0, share = 0.5f, all = 0;
    for (int i = 0; i < octaves; ++i) {
        sum += Noise(p) * share;
        all += share;
        share *= 0.55f;
        p = Vec3{p.y * 2.03f + 17.1f, p.z * 2.03f - 5.3f, p.x * 2.03f + 9.7f};
    }
    return sum / all;
}

// The axes of the galaxy: its north pole, and the way to its middle.
const Vec3 kPole = Normalized(Vec3{0.62f, 0.42f, 0.66f});
const Vec3 kMiddle = Normalized(Cross(kPole, Vec3{0.25f, 1.0f, -0.1f}));
const Vec3 kSide = Cross(kPole, kMiddle);

float Clamp(float v) { return std::clamp(v, 0.0f, 1.0f); }

Vec3 Band(Vec3 d) {
    const float height = Dot(d, kPole);  // the sine of the galactic latitude
    const float towards = 0.5f + 0.5f * Dot(d, kMiddle);  // 1 at the middle of the galaxy
    const Vec3 q = d * 3.0f;
    const float bend = (Clouds(q + Vec3{3, 7, 1}, 4) - 0.5f) * 0.16f;
    const float h = height + bend;
    const float core = std::pow(towards, 5.0f);
    const float width = 0.10f + 0.09f * core;
    float light = std::exp(-(h * h) / (width * width));
    const float veil = std::exp(-(h * h) / (0.34f * 0.34f)) * 0.16f;
    light *= 0.30f + 0.70f * std::pow(towards, 1.6f);
    light *= 0.45f + 1.1f * Clouds(d * 7.0f, 5);

    // The dust: threads along the middle of the band, wide open at some places.
    const float threads = 1 - std::fabs(2 * Clouds(d * 5.5f + Vec3{11, 2, 5}, 6) - 1);
    const float lane = std::exp(-((h - 0.012f) * (h - 0.012f)) / (0.055f * 0.055f));
    const float dust = Clamp((threads - 0.70f) * 5.0f) * (0.35f + 0.65f * lane) + lane * Clamp(Clouds(d * 9.0f, 5) * 2.4f - 0.95f);
    light *= 1 - 0.88f * Clamp(dust);

    const float warm = Clamp(core * 1.3f + 0.25f * lane);
    const Vec3 cold{0.62f, 0.74f, 1.00f}, gold{1.00f, 0.83f, 0.62f};
    const Vec3 tone{Mix(cold.x, gold.x, warm), Mix(cold.y, gold.y, warm), Mix(cold.z, gold.z, warm)};
    // A few red clouds of hydrogen in the band.
    const float glow = Clamp((Clouds(d * 13.0f + Vec3{2, 9, 4}, 4) - 0.66f) * 7) * light * 0.35f;
    return Vec3{(light + veil) * tone.x + glow, (light + veil) * tone.y + glow * 0.18f, (light + veil) * tone.z + glow * 0.30f};
}

// Where a direction lies: its face, and the place on it in pixels.
int FaceOf(Vec3 d, int size, float* x, float* y) {
    const float ax = std::fabs(d.x), ay = std::fabs(d.y), az = std::fabs(d.z);
    int face;
    float u, v, m;
    if (ax >= ay && ax >= az) face = d.x > 0 ? 0 : 1, m = ax, u = d.x > 0 ? -d.z : d.z, v = -d.y;
    else if (ay >= az) face = d.y > 0 ? 2 : 3, m = ay, u = d.x, v = d.y > 0 ? d.z : -d.z;
    else face = d.z > 0 ? 4 : 5, m = az, u = d.z > 0 ? d.x : -d.x, v = -d.y;
    *x = (u / m + 1) * 0.5f * static_cast<float>(size) - 0.5f;
    *y = (v / m + 1) * 0.5f * static_cast<float>(size) - 0.5f;
    return face;
}

struct Star {
    Vec3 direction;
    Vec3 light;
};
std::vector<Star> Stars() {
    std::vector<Star> stars;
    stars.reserve(kStars);
    Random r{20180223u};
    while (stars.size() < kStars) {
        const float z = 2 * r.Unit() - 1, a = 6.2831853f * r.Unit();
        const float s = std::sqrt(std::max(0.0f, 1 - z * z));
        const Vec3 d{s * std::cos(a), z, s * std::sin(a)};
        // Three of four that are far from the band are left out.
        const float h = Dot(d, kPole);
        if (r.Unit() > 0.25f + 0.75f * std::exp(-(h * h) / (0.25f * 0.25f))) continue;
        // Two and a half times as many stars with every magnitude: very few are bright.
        const float bright = 0.30f * std::pow(std::max(r.Unit(), 2e-5f), -0.72f);
        const float heat = r.Unit();
        const Vec3 tone = heat < 0.18f   ? Vec3{1.0f, 0.72f, 0.48f}
                          : heat < 0.45f ? Vec3{1.0f, 0.92f, 0.80f}
                          : heat < 0.75f ? Vec3{0.95f, 0.97f, 1.0f}
                                         : Vec3{0.70f, 0.81f, 1.0f};
        stars.push_back({d, tone * std::min(bright, 90.0f)});
    }
    return stars;
}

}  // namespace

Vec3 Direction(int face, float x, float y, int size) {
    const float u = 2 * (x + 0.5f) / static_cast<float>(size) - 1, v = 2 * (y + 0.5f) / static_cast<float>(size) - 1;
    switch (face) {
        case 0: return Normalized(Vec3{1, -v, -u});
        case 1: return Normalized(Vec3{-1, -v, u});
        case 2: return Normalized(Vec3{u, 1, v});
        case 3: return Normalized(Vec3{u, -1, -v});
        case 4: return Normalized(Vec3{u, -v, 1});
        default: return Normalized(Vec3{-u, -v, -1});
    }
}

uint32_t Pack(float r, float g, float b) {
    const auto fit = [](float v) { return std::clamp(v, 0.0f, 65408.0f); };
    r = fit(r), g = fit(g), b = fit(b);
    const float most = std::max({r, g, b});
    if (most < 1e-6f) return 0;
    int power = std::max(-16, static_cast<int>(std::floor(std::log2(most)))) + 16;
    float unit = std::exp2(static_cast<float>(power - 24));
    if (static_cast<int>(most / unit + 0.5f) == 512) unit *= 2, ++power;
    const auto part = [&](float v) { return static_cast<uint32_t>(v / unit + 0.5f); };
    return part(r) | part(g) << 9 | part(b) << 18 | static_cast<uint32_t>(power) << 27;
}

std::vector<uint32_t> Make(int size) {
    const size_t pixels = static_cast<size_t>(size) * static_cast<size_t>(size);
    std::vector<Vec3> light(pixels * 6);
    const auto draw = [&](int face) {
        Vec3* to = light.data() + pixels * static_cast<size_t>(face);
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x)
                *to++ = Band(Direction(face, static_cast<float>(x), static_cast<float>(y), size));
    };
    // Two threads: the game is loading a world at the same time.
    std::thread other([&] { for (int f = 0; f < 3; ++f) draw(f); });
    for (int f = 3; f < 6; ++f) draw(f);
    other.join();

    const float spread = 0.62f * static_cast<float>(size) / 1024;  // pixels
    const int reach = std::max(1, static_cast<int>(std::ceil(spread * 2.5f)));
    for (const Star& s : Stars()) {
        float x, y;
        const int face = FaceOf(s.direction, size, &x, &y);
        const int cx = static_cast<int>(std::lround(x)), cy = static_cast<int>(std::lround(y));
        for (int py = std::max(0, cy - reach); py <= std::min(size - 1, cy + reach); ++py)
            for (int px = std::max(0, cx - reach); px <= std::min(size - 1, cx + reach); ++px) {
                const float dx = static_cast<float>(px) - x, dy = static_cast<float>(py) - y;
                const float share = std::exp(-(dx * dx + dy * dy) / (2 * spread * spread));
                Vec3& p = light[pixels * static_cast<size_t>(face) + static_cast<size_t>(py) * static_cast<size_t>(size) +
                                static_cast<size_t>(px)];
                p = p + s.light * share;
            }
    }
    std::vector<uint32_t> out(light.size());
    std::transform(light.begin(), light.end(), out.begin(), [](Vec3 c) { return Pack(c.x, c.y, c.z); });
    return out;
}

}  // namespace sc::starmap
