#pragma once
// The night sky as a cube map: the Milky Way with its dust, and some forty
// thousand stars. Made by a formula, always the same, on any thread.
#include <cstdint>
#include <vector>

#include "types.h"

namespace sc::starmap {

constexpr size_t kStars = 42000;

// The direction the middle of a pixel looks at: faces +X -X +Y -Y +Z -Z, rows
// from the top, as Direct3D has them.
Vec3 Direction(int face, float x, float y, int size);

// Three floats packed as Direct3D's R9G9B9E5.
uint32_t Pack(float r, float g, float b);

// All six faces one after another, size * size pixels each. A band of 1 is the
// brightest part of the Milky Way; stars reach far above that.
std::vector<uint32_t> Make(int size);

}  // namespace sc::starmap
