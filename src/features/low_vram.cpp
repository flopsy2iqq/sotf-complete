// Textures give way before the graphics card is full.
//
// The game streams its textures within a budget, but a component of its own,
// TextureMemoryMonitor, raises that budget to whatever the textures would like
// to have, so on a card with 4 GB nothing holds them back. When the memory
// runs out, Windows moves things to main memory and back, and that is a hitch
// of many milliseconds. The feature watches the numbers of Windows itself. As
// long as there is room it does nothing at all. When the card is nearly full
// it stops the monitor and lowers the budget in steps, and gives it back when
// there is room again.
#include "feature.h"

#include <dxgi1_4.h>
#include <windows.h>
#include <wrl/client.h>

#include <atomic>

#include "speed_rules.h"
#include "speed_video_memory.h"

namespace sc {
namespace speed {
namespace {

std::atomic<bool (*)(VideoMemory*)> g_readForTest{nullptr};

// The card with the most memory of its own: the game runs on that one.
Microsoft::WRL::ComPtr<IDXGIAdapter3> FindCard() {
    // By its full path: a dxgi.dll in the game's folder belongs to another mod.
    wchar_t dir[MAX_PATH] = {};
    const UINT n = GetSystemDirectoryW(dir, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return nullptr;
    const HMODULE dxgi = LoadLibraryW((std::wstring(dir, n) + L"\\dxgi.dll").c_str());
    if (!dxgi) return nullptr;
    using Create = HRESULT(WINAPI*)(REFIID, void**);
    const auto create = reinterpret_cast<Create>(reinterpret_cast<void*>(GetProcAddress(dxgi, "CreateDXGIFactory1")));
    Microsoft::WRL::ComPtr<IDXGIFactory1> factory;
    if (!create || FAILED(create(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(factory.GetAddressOf())))) return nullptr;
    Microsoft::WRL::ComPtr<IDXGIAdapter3> best;
    SIZE_T most = 0;
    Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
    for (UINT i = 0; factory->EnumAdapters1(i, adapter.ReleaseAndGetAddressOf()) == S_OK; ++i) {
        DXGI_ADAPTER_DESC1 desc{};
        Microsoft::WRL::ComPtr<IDXGIAdapter3> card;
        if (FAILED(adapter->GetDesc1(&desc)) || (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) ||
            desc.DedicatedVideoMemory <= most || FAILED(adapter.As(&card)))
            continue;
        most = desc.DedicatedVideoMemory;
        best = card;
    }
    return best;
}

}  // namespace

void SetVideoMemoryForTest(bool (*read)(VideoMemory*)) { g_readForTest = read; }

bool ReadVideoMemory(VideoMemory* out) {
    if (const auto read = g_readForTest.load()) return read(out);
    static const auto* card = new Microsoft::WRL::ComPtr<IDXGIAdapter3>(FindCard());  // for the life of the game
    DXGI_QUERY_VIDEO_MEMORY_INFO info{};
    if (!*card || FAILED((*card)->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &info)) || info.Budget == 0)
        return false;
    out->usedMb = static_cast<float>(info.CurrentUsage) / (1024.0f * 1024.0f);
    out->allowedMb = static_cast<float>(info.Budget) / (1024.0f * 1024.0f);
    return true;
}

}  // namespace speed

namespace {

SC_BINDINGS("low_vram");
SC_CLASS(Quality, "UnityEngine", "QualitySettings");
SC_METHOD(Budget, Quality, "static System.Single get_streamingMipmapsMemoryBudget()", float());
SC_METHOD(SetBudget, Quality, "static System.Void set_streamingMipmapsMemoryBudget(System.Single)", void(float));
SC_CLASS(Monitor, "Sons.Settings", "TextureMemoryMonitor");

class LowVram final : public Feature {
public:
    LowVram()
        : Feature({.id = "low_vram",
                   .section = "speed",
                   .kind = Kind::kLocal,
                   .title = {"Room on the graphics card", "Запас видеопамяти"},
                   .help = {"When the memory of the graphics card is nearly full, distant textures become coarser "
                            "instead of the game stuttering. Does nothing while there is room",
                            "Когда видеопамять почти полна, дальние текстуры становятся грубее, и игра не "
                            "дёргается. Пока место есть, ничего не меняет"},
                   .interval = 1,
                   .bindings = &sc_bindings}) {}

    void Tick(const Frame& frame) override {
        // One object of the settings, there from the start; no manager leads to
        // it, so it is looked for while the world comes up.
        Obj* monitor = search_.First();
        speed::VideoMemory card;
        if (!speed::ReadVideoMemory(&card)) {
            LOG_LIMITED(Warn, 1, "low_vram: Windows does not say how full the graphics card is");
            return;
        }
        if (!told_) {
            told_ = true;
            LOGI("low_vram: %.0f of %.0f MB in use, textures may take %.0f MB", static_cast<double>(card.usedMb),
                 static_cast<double>(card.allowedMb), static_cast<double>(Budget()));
        }
        // The player chose another texture quality meanwhile: start over from it.
        if (held_ && !SameValue(Budget(), written_)) {
            Wake();
            held_ = false;
            rule_ = {};
        }
        const float before = rule_.Limit();
        const float limit = rule_.Update(frame.now, card.usedMb, card.allowedMb, held_ ? base_ : Budget());
        if (limit == before) return;
        if (limit == 0) {
            GiveBack();
            LOGI("low_vram: room again, textures may take %.0f MB", static_cast<double>(base_));
            return;
        }
        if (!held_) {
            base_ = Budget();
            held_ = true;
        }
        if (monitor && monitor != monitor_.Get()) {
            monitor_.Set(monitor);
            unity::SetEnabled(monitor, false);
        }
        SetBudget(limit);
        written_ = limit;
        LOG_LIMITED(Info, 20, "low_vram: %.0f of %.0f MB in use, textures may take %.0f instead of %.0f MB",
                    static_cast<double>(card.usedMb), static_cast<double>(card.allowedMb), static_cast<double>(limit),
                    static_cast<double>(base_));
    }

    void Reset() override {
        if (held_) GiveBack();
        rule_ = {};
    }

private:
    void Wake() {
        Obj* monitor = monitor_.Get();
        if (unity::Alive(monitor)) unity::SetEnabled(monitor, true);
        monitor_.Set(nullptr);
    }
    void GiveBack() {
        if (SameValue(Budget(), written_)) SetBudget(base_);
        Wake();
        held_ = false;
    }

    speed::TextureBudget rule_;
    unity::ScriptSearch search_{Monitor};
    ManagedRef monitor_;  // the one that is stopped
    float base_ = 0, written_ = 0;
    bool held_ = false, told_ = false;
};
SC_FEATURE(LowVram);

}  // namespace
}  // namespace sc
