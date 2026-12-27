// star_map.h: the sky of the mod's own.
#include "star_map.h"

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <fstream>

#include "test_framework.h"

using namespace sc;

namespace {
Vec3 Unpack(uint32_t v) {
    const float unit = std::exp2(static_cast<float>(static_cast<int>(v >> 27) - 24));
    return {static_cast<float>(v & 511) * unit, static_cast<float>(v >> 9 & 511) * unit, static_cast<float>(v >> 18 & 511) * unit};
}
}  // namespace

TEST(StarMap_PacksColoursAsTheGraphicsCardReadsThem) {
    for (const Vec3 c : {Vec3{1, 1, 1}, Vec3{0.02f, 0.03f, 0.05f}, Vec3{90, 40, 3}, Vec3{0.9995f, 0, 0}, Vec3{0, 0, 0}}) {
        const Vec3 back = Unpack(starmap::Pack(c.x, c.y, c.z));
        const float most = std::max({c.x, c.y, c.z});
        CHECK(std::fabs(back.x - c.x) <= most / 256 && std::fabs(back.y - c.y) <= most / 256 &&
              std::fabs(back.z - c.z) <= most / 256);
    }
}

TEST(StarMap_TheFacesMeetAtTheirEdges) {
    // The right edge of +Z is the left edge of +X.
    const Vec3 a = starmap::Direction(4, 63.5f, 20, 64), b = starmap::Direction(0, -0.5f, 20, 64);
    CHECK(Distance(a, b) < 1e-4f);
    // The upper edge of +Z is the lower edge of +Y.
    const Vec3 c = starmap::Direction(4, 20, -0.5f, 64), d = starmap::Direction(2, 20, 63.5f, 64);
    CHECK(Distance(c, d) < 1e-4f);
}

TEST(StarMap_IsDarkWithStarsAndABand) {
    constexpr int kSize = 128;
    const std::vector<uint32_t> sky = starmap::Make(kSize);
    REQUIRE(sky.size() == 6u * kSize * kSize);
    CHECK(sky == starmap::Make(kSize));  // the same every time
    size_t dark = 0, stars = 0;
    for (uint32_t p : sky) {
        const Vec3 c = Unpack(p);
        dark += c.y < 0.12f;
        stars += c.y > 1;
    }
    CHECK(dark > sky.size() / 4);
    CHECK(stars > 100 && stars < sky.size() / 8);  // small pixels, so close together
    // For the eyes: SC_STAR_MAP=<file> gets the raw faces in full size.
    size_t n = 0;
    char file[260] = {};
    if (getenv_s(&n, file, "SC_STAR_MAP") == 0 && n) {
        const std::vector<uint32_t> full = starmap::Make(1024);
        std::ofstream(file, std::ios::binary).write(reinterpret_cast<const char*>(full.data()), static_cast<std::streamsize>(full.size() * 4));
    }
}
