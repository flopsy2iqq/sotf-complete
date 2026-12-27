// Looking around in the inventory without waiting for the camera.
//
// The camera glides to where the cursor points, and the game lets that take up
// to 1.5 s for the way across the mat and 1 s for the tilt. Both times are made
// shorter. The game's own option "Inventory Speed Sensitivity" is applied to
// them afterwards, so it keeps its meaning.
#include "feature.h"

namespace sc {
namespace {

SC_BINDINGS("inventory_camera");
SC_CLASS(InventoryCamera, "Sons.Inventory", "InventoryCameraController");
SC_FIELD(PanTime, InventoryCamera, "System.Single _panSmoothTime", float);
SC_FIELD(TiltTime, InventoryCamera, "System.Single _tiltSmoothTime", float);
SC_CLASS(LocalPlayer, "TheForest.Utils", "LocalPlayer");
SC_FIELD(PlayerItems, LocalPlayer, "static TheForest.Items.Inventory.PlayerInventory <Inventory>k__BackingField", Obj*);
SC_CLASS(Inventory, "TheForest.Items.Inventory", "PlayerInventory");
SC_METHOD(CameraOf, Inventory, "Sons.Inventory.InventoryCameraController get_CameraController()", Obj*(Obj*));

class FasterInventoryCamera final : public Feature {
public:
    FasterInventoryCamera()
        : Feature({.id = "inventory_camera",
                   .section = "interface",
                   .title = {"Quicker inventory camera", "Быстрая камера инвентаря"},
                   .help = {"The view in the inventory follows the cursor without the long glide",
                            "Взгляд в инвентаре следует за курсором без долгого скольжения"},
                   .bindings = &sc_bindings,
                   .yields = {compat::kFasterInventoryPanning}}) {}

    Option<float> speed{this, "speed", 2.0f, 1.0f, 5.0f, {"Speed", "Скорость"}, 0.25f};

    void Tick(const Frame& frame) override {
        if (!frame.inInventory) {
            missed_ = false;
            return;
        }
        Obj* camera = camera_.Get();
        if (!unity::Alive(camera)) {
            if (missed_) return;  // once each time the inventory opens
            pan_.Forget();
            tilt_.Forget();
            Obj* items = PlayerItems.Get();
            camera = unity::Alive(items) ? unity::OrNull(CameraOf(items)) : nullptr;
            camera_.Set(camera);
            if (!camera) {
                missed_ = true;
                LOGW("inventory_camera: the inventory has no camera of the known kind; nothing is changed");
                return;
            }
            LOGI("inventory_camera: the way across takes %.2f s instead of %.2f s, the tilt %.2f s instead of %.2f s",
                 PanTime.Get(camera) / speed, PanTime.Get(camera), TiltTime.Get(camera) / speed, TiltTime.Get(camera));
        }
        const auto quicker = [this](float time) { return time / speed; };
        pan_.Update(PanTime.Get(camera), quicker, [&](float v) { PanTime.Set(camera, v); });
        tilt_.Update(TiltTime.Get(camera), quicker, [&](float v) { TiltTime.Set(camera, v); });
    }

    void Reset() override {
        if (Obj* camera = unity::OrNull(camera_.Get())) {
            pan_.Restore(PanTime.Get(camera), [&](float v) { PanTime.Set(camera, v); });
            tilt_.Restore(TiltTime.Get(camera), [&](float v) { TiltTime.Set(camera, v); });
        }
        pan_.Forget();
        tilt_.Forget();
        camera_.Reset();
        missed_ = false;
    }

private:
    ManagedRef camera_;
    Borrowed<float> pan_, tilt_;
    bool missed_ = false;
};

SC_FEATURE(FasterInventoryCamera);

}  // namespace
}  // namespace sc
