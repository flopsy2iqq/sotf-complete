// Looks into the game's banks and mixes events offline. See bench.h.
//
//   fmod_bench list [text]        events and snapshots whose path contains text
//   fmod_bench buses              the paths of all buses
//   fmod_bench play <event>... [options]
//       --seconds 10              how long
//       --wav .work\out.wav       write the mix (only below .work)
//       --set wind=0.8            a global parameter; may be repeated
//       --lowpass <bus>=900       a low-pass filter on a bus, in Hz
//       --gain <bus>=-9           the volume of a bus, in dB
//       --meter <bus>             print the loudness of a bus every half second
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

#include "bench.h"
#include "diag_util.h"
#include "fmod.h"

namespace {

using namespace sc;

int Fail(const std::string& what) {
    std::fprintf(stderr, "fmod_bench: %s\n", what.c_str());
    return 1;
}

int List(const std::string& text) {
    std::vector<std::string> paths;
    for (const fmod::Event& e : fmod::AllEvents()) {
        const std::string path = e.Path();
        if (path.find(text) != std::string::npos) paths.push_back(path + (e.Is3D() ? "  3D" : ""));
    }
    std::sort(paths.begin(), paths.end());
    for (const std::string& p : paths) std::puts(p.c_str());
    return 0;
}

int Play(bench::Bench& bench, const std::vector<std::string>& args) {
    std::vector<std::string> events;
    std::map<std::string, float> set, lowpass, gain;
    std::vector<std::string> meters;
    float seconds = 10;
    for (size_t i = 0; i < args.size(); ++i) {
        const std::string& a = args[i];
        if (a.rfind("--", 0) != 0) {
            events.push_back(a);
            continue;
        }
        if (i + 1 >= args.size()) return Fail(a + " needs a value");
        const std::string& v = args[++i];
        const size_t eq = v.rfind('=');
        const float number = static_cast<float>(std::atof(v.substr(eq == std::string::npos ? 0 : eq + 1).c_str()));
        if (a == "--seconds") seconds = number;
        else if (a == "--set") set[v.substr(0, eq)] = number;
        else if (a == "--lowpass") lowpass[v.substr(0, eq)] = number;
        else if (a == "--gain") gain[v.substr(0, eq)] = number;
        else if (a == "--meter") meters.push_back(v);
        else if (a != "--wav") return Fail("unknown option " + a);
    }
    for (const auto& [name, value] : set)
        if (!fmod::SetGlobal(name.c_str(), value)) return Fail(name + ": " + fmod::LastError());
    std::vector<fmod::Filter> filters(lowpass.size());
    size_t at = 0;
    for (const auto& [bus, hz] : lowpass) {
        filters[at].On(fmod::FindBus(bus.c_str()));
        filters[at++].SetBand(0, fmod::Band::kLowPass12, hz);
    }
    for (const auto& [bus, db] : gain)
        if (!fmod::FindBus(bus.c_str()).SetVolume(DbToGain(db))) return Fail(bus + ": " + fmod::LastError());
    for (const std::string& path : events)
        if (!fmod::PlayOnce(fmod::Find(path.c_str()), {})) return Fail(path + ": " + fmod::LastError());
    bench.Settle();
    for (float t = 0; t < seconds; t += 0.5f) {
        for (fmod::Filter& f : filters) f.Update();
        bench.Seconds(0.5f);
        for (const std::string& m : meters)
            std::printf("%5.1f s  %s  %.1f dB\n", t + 0.5f, m.c_str(), fmod::LevelDb(fmod::FindBus(m.c_str())));
    }
    for (fmod::Filter& f : filters) f.Remove();
    return 0;
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    std::vector<std::string> args;
    for (int i = 1; i < argc; ++i) args.push_back(ToUtf8(argv[i]));
    if (args.empty()) return Fail("list [text] | buses | play <event>... (see tools/fmod_bench/main.cpp)");
    std::wstring wav;
    for (size_t i = 0; i + 1 < args.size(); ++i)
        if (args[i] == "--wav") wav = ToWide(args[i + 1]);
    bench::Bench bench;
    std::string error;
    if (!bench.Open(&error, wav)) return Fail(error);
    const std::string command = args[0];
    args.erase(args.begin());
    if (command == "list") return List(args.empty() ? "" : args[0]);
    if (command == "buses") {
        for (const std::string& b : bench.BusPaths()) std::puts(b.c_str());
        return 0;
    }
    if (command == "play") return Play(bench, args);
    return Fail("unknown command " + command);
}
