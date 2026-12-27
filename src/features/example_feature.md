# Features

One `.cpp` file per feature, found by CMake without any list to edit. The commented example is
[`tests/example_feature.cpp`](../../tests/example_feature.cpp), its test
[`tests/test_example.cpp`](../../tests/test_example.cpp), and the guide
[`docs/DEVELOPING.md`](../../docs/DEVELOPING.md). The example is compiled and checked with everything else, but is not
part of the mod.

The shape of a file:

```cpp
#include "feature.h"

namespace sc {
namespace {

SC_BINDINGS("my_feature");
SC_CLASS(Light, "UnityEngine", "Light");

class MyFeature final : public Feature {
public:
    MyFeature() : Feature({.id = "my_feature",          // = file name = key in the ini
                           .section = "light",          // sound, light, particles, world, interface, speed, cinema
                           .kind = Kind::kLocal,
                           .mode = Mode::kOn,           // the default; or .from = Tier::kHigh: goes by the preset
                           .title = {"...", "..."},     // English, Russian
                           .help = {"...", "..."},
                           .interval = 0.1f,            // seconds; 0 = every frame
                           .bindings = &sc_bindings,
                           .needs = {hdrp::Ready},      // or fmod::Ready, particles::Ready
                           .yields = {}}) {}            // compat::kRealFog, ...
    Option<float> strength{this, "strength", 0.5f, 0, 1, {"...", "..."}};
    void Tick(const Frame& frame) override;
    void Reset() override;                              // everything back, from any state
};
SC_FEATURE(MyFeature);

}  // namespace
}  // namespace sc
```
