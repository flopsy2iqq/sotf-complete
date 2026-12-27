#pragma once
// Hearing what a sound feature does: the game's own banks (tools/fmod_bench)
// under a FakeGame, rendered to a file in .work that is deleted at the end, and
// levels measured in that file. Metering a bus would miss thunder and the wind
// in the trees, which leave the mix before the buses.
//
//     SoundWorld w;
//     if (!w.Open()) return;                      // the game is not installed
//     w.game.Only("indoor_muffle");
//     fmod::OwnEvent rain; rain.Start(...);
//     w.Run(12);
//     const Levels before = w.Listen(2);
#include <windows.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "../tools/fmod_bench/bench.h"
#include "fake_game.h"
#include "fmod.h"
#include "runner.h"
#include "settings.h"
#include "test_framework.h"

namespace sc_test {

struct Levels {  // dB, full scale; -120 is silence
    float all = -120;
    std::array<float, 4> band{-120, -120, -120, -120};  // below 250 Hz, 250-1000, 1000-4000, above 4000
    float Low() const { return band[0]; }
    float High() const { return band[3]; }
    void Print(const char* what) const {
        std::printf("  %-34s %6.1f dB | <250 %6.1f  <1k %6.1f  <4k %6.1f  >4k %6.1f\n", what, all, band[0], band[1],
                    band[2], band[3]);
    }
};

class SoundWorld {
    struct File {  // deleted when the bench has closed it
        std::filesystem::path path;
        ~File() {
            std::error_code ec;
            if (!path.empty()) std::filesystem::remove(path, ec);
        }
    };

public:
    FakeGame game;

private:
    File file_;  // before the bench, which has to close it first

public:
    sc::bench::Bench bench;

    ~SoundWorld() {
        // The features first, while the system they work on is still there.
        for (sc::Feature* f : sc::Feature::All()) sc::settings::SetMode(*f, sc::Mode::kOff);
        sc::runner::SettingsChanged();
        game.Ticks(1);
    }

    bool Open() {
        if (!sc::bench::Bench::Available()) {
            std::printf("  the game is not installed: skipped\n");
            return false;
        }
        namespace fs = std::filesystem;
        const fs::path dir = fs::path(SC_SOURCE_DIR) / L".work" / L"sound_test";
        std::error_code ec;
        fs::create_directories(dir, ec);
        static int counter = 0;
        file_.path = dir / (std::to_wstring(GetCurrentProcessId()) + L"_" + std::to_wstring(counter++) + L".wav");
        std::string error;
        const bool ok = bench.Open(&error, file_.path.wstring());
        if (!ok) std::printf("  %s\n", error.c_str());
        REQUIRE(ok);
        const HMODULE dll = GetModuleHandleW(L"fmodstudio.dll");
        master_ = reinterpret_cast<Master>(reinterpret_cast<void*>(GetProcAddress(dll, "FMOD_System_GetMasterChannelGroup")));
        clock_ = reinterpret_cast<Clock>(reinterpret_cast<void*>(GetProcAddress(dll, "FMOD_ChannelGroup_GetDSPClock")));
        REQUIRE(master_ && clock_);
        sc::fmod::SetGlobal("Seasons", 1);
        sc::fmod::SetGlobal("wind", 0.3f);
        sc::fmod::SetGlobal("time", 13);
        game.EnterWorld();
        game.frame.cameraPos = {0, 0, 0};  // where the bench has its listener
        game.frame.playerPos = {0, -1.7f, 0};
        return true;
    }

    // The game and the sound go on for so long, some 23 ticks per second.
    void Run(float seconds) {
        const float tick = 2 * 1024 / 48000.0f;
        for (float t = 0; t < seconds; t += tick) {
            game.Ticks(1, tick);
            bench.Update(2);
        }
    }
    void Settle() { bench.Settle(); }
    // Keeps the recordings of an event in memory. The bench runs many times
    // faster than the disk: a short sound would be over before it is read.
    void Preload(const char* path) {
        const sc::fmod::Instance i = sc::fmod::Find(path).Create();
        REQUIRE(i);
        i.SetVolume(0);
        i.Start();
        i.SetPaused(true);
        for (int n = 0; n < 3; ++n) {
            bench.Settle();
            Sleep(30);
        }
        // Left paused: it goes with the system.
    }

    // The loudness of the next seconds.
    Levels Listen(float seconds) {
        const unsigned long long from = Now();
        Run(seconds);
        return Measure(from, Now());
    }
    unsigned long long Now() const {
        void* group = nullptr;
        unsigned long long own = 0, parent = 0;
        master_(sc::fmod::CoreSystem(), &group);
        clock_(group, &own, &parent);
        return own;
    }
    Levels Measure(unsigned long long from, unsigned long long to) {
        bench.Update(12);  // pushes what is still in the writer's buffer to the file
        return Analyse(Read(from, to));
    }
    // The loudest tenth of a second in what comes next, each band for itself: for
    // shots, blows and beats, which Listen would leave out as clicks.
    Levels Peak(float seconds) {
        const unsigned long long from = Now();
        Run(seconds);
        const unsigned long long to = Now();
        bench.Update(12);
        return Analyse(Read(from, to), true);
    }

private:
    using Master = int(__stdcall*)(void*, void**);
    using Clock = int(__stdcall*)(void*, unsigned long long*, unsigned long long*);

    // Mono.
    std::vector<float> Read(unsigned long long from, unsigned long long to) const {
        const HANDLE h = CreateFileW(file_.path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                     nullptr, OPEN_EXISTING, 0, nullptr);
        REQUIRE(h != INVALID_HANDLE_VALUE);
        std::vector<uint8_t> head(4096);
        DWORD n = 0;
        ReadFile(h, head.data(), static_cast<DWORD>(head.size()), &n, nullptr);
        uint16_t channels = 0, bits = 0;
        size_t at = 12;
        while (at + 8 <= n && std::memcmp(&head[at], "data", 4) != 0) {
            if (std::memcmp(&head[at], "fmt ", 4) == 0) {
                std::memcpy(&channels, &head[at + 10], 2);
                std::memcpy(&bits, &head[at + 22], 2);
            }
            uint32_t size = 0;
            std::memcpy(&size, &head[at + 4], 4);
            at += 8 + size + (size & 1);
        }
        at += 8;
        std::vector<float> out;
        const size_t frame = channels * bits / 8u;
        if (frame && (bits == 16 || bits == 32) && to > from) {
            std::vector<uint8_t> raw(static_cast<size_t>(to - from) * frame);
            LARGE_INTEGER seek;
            seek.QuadPart = static_cast<LONGLONG>(at + from * frame);
            SetFilePointerEx(h, seek, nullptr, FILE_BEGIN);
            ReadFile(h, raw.data(), static_cast<DWORD>(raw.size()), &n, nullptr);
            for (size_t i = 0; i + frame <= n; i += frame) {
                float sum = 0;
                for (size_t c = 0; c < channels; ++c) {
                    if (bits == 16) {
                        int16_t v;
                        std::memcpy(&v, &raw[i + c * 2], 2);
                        sum += static_cast<float>(v) / 32768.0f;
                    } else {
                        float v;
                        std::memcpy(&v, &raw[i + c * 4], 4);
                        sum += v;
                    }
                }
                out.push_back(sum / static_cast<float>(channels));
            }
        }
        CloseHandle(h);
        REQUIRE(!out.empty());
        return out;
    }

    static void Fft(std::vector<std::complex<float>>& a) {
        const size_t n = a.size();
        for (size_t i = 1, j = 0; i < n; ++i) {
            size_t bit = n >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) std::swap(a[i], a[j]);
        }
        for (size_t len = 2; len <= n; len <<= 1) {
            const std::complex<float> step = std::polar(1.0f, -6.2831853f / static_cast<float>(len));
            for (size_t i = 0; i < n; i += len) {
                std::complex<float> w = 1;
                for (size_t k = 0; k < len / 2; ++k, w *= step) {
                    const auto u = a[i + k], v = a[i + k + len / 2] * w;
                    a[i + k] = u + v;
                    a[i + k + len / 2] = u - v;
                }
            }
        }
    }

    // Power in each band. A stream the bench read too late clicks: blocks far
    // above the usual are left out, unless silence is the usual.
    static Levels Analyse(const std::vector<float>& x, bool peak = false) {
        constexpr size_t kSize = 4096;
        std::vector<std::array<double, 4>> blocks;
        for (size_t at = 0; at + kSize <= x.size(); at += kSize / 2) {
            std::vector<std::complex<float>> a(kSize);
            for (size_t i = 0; i < kSize; ++i)
                a[i] = x[at + i] * (0.5f - 0.5f * std::cos(6.2831853f * static_cast<float>(i) / kSize));
            Fft(a);
            std::array<double, 4> p{};
            for (size_t k = 1; k < kSize / 2; ++k) {
                const double hz = 48000.0 * static_cast<double>(k) / kSize;
                const size_t band = hz < 250 ? 0u : hz < 1000 ? 1u : hz < 4000 ? 2u : 3u;
                p[band] += static_cast<double>(std::norm(a[k])) * 2 / (0.375 * kSize * kSize);
            }
            blocks.push_back(p);
        }
        const auto db = [](double v) { return static_cast<float>(10 * std::log10(v + 1e-12)); };
        if (peak) {
            Levels out;
            for (const auto& p : blocks) {
                for (size_t b = 0; b < 4; ++b) out.band[b] = std::max(out.band[b], db(p[b]));
                out.all = std::max(out.all, db(p[0] + p[1] + p[2] + p[3]));
            }
            return out;
        }
        std::vector<double> total;
        for (const auto& p : blocks) total.push_back(p[0] + p[1] + p[2] + p[3]);
        std::vector<double> sorted = total;
        std::sort(sorted.begin(), sorted.end());
        const double limit = sorted.empty() || sorted[sorted.size() / 2] < 1e-9 ? 1e9 : sorted[sorted.size() / 2] * 30;
        std::array<double, 4> sum{};
        double count = 0;
        for (size_t i = 0; i < blocks.size(); ++i) {
            if (total[i] > limit) continue;
            for (size_t b = 0; b < 4; ++b) sum[b] += blocks[i][b];
            count += 1;
        }
        Levels out;
        count = std::max(count, 1.0);
        for (size_t b = 0; b < 4; ++b) out.band[b] = db(sum[b] / count);
        out.all = db((sum[0] + sum[1] + sum[2] + sum[3]) / count);
        return out;
    }

    Master master_ = nullptr;
    Clock clock_ = nullptr;
};

}  // namespace sc_test
