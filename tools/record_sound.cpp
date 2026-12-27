// record_sound <file.wav> <seconds>
//
// A developer's tool: writes what the default speakers play into a WAV file
// (WASAPI loopback, 32-bit float), to check the sound features and to give the
// films of the autopilot their sound. Prints the local time at which the first
// sample was taken, in the format of sotf-complete.log, so that both can be laid
// over each other. Silence is written as silence: loopback delivers no packets
// while nothing plays, and the gaps are filled by the clock.
//
// Not part of the mod and not shipped. Nothing is sent anywhere.
#include <windows.h>

#include <audioclient.h>
#include <mmdeviceapi.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

#pragma comment(lib, "ole32.lib")

namespace {

[[noreturn]] void Die(const char* what, HRESULT hr) {
    std::fprintf(stderr, "record_sound: %s failed, 0x%08lX\n", what, static_cast<unsigned long>(hr));
    std::exit(1);
}
void Need(const char* what, HRESULT hr) {
    if (FAILED(hr)) Die(what, hr);
}

struct WavHeader {
    char riff[4] = {'R', 'I', 'F', 'F'};
    uint32_t size = 0;
    char wave[8] = {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '};
    uint32_t formatSize = 16;
    uint16_t format = 3;  // IEEE float
    uint16_t channels = 0;
    uint32_t rate = 0, bytesPerSecond = 0;
    uint16_t block = 0, bits = 32;
    char data[4] = {'d', 'a', 't', 'a'};
    uint32_t dataSize = 0;
};
static_assert(sizeof(WavHeader) == 44);

double Seconds() {
    LARGE_INTEGER t, f;
    QueryPerformanceCounter(&t);
    QueryPerformanceFrequency(&f);
    return static_cast<double>(t.QuadPart) / static_cast<double>(f.QuadPart);
}

}  // namespace

int main(int argc, char** argv) {
    const double seconds = argc == 3 ? std::atof(argv[2]) : 0;
    if (seconds <= 0 || seconds > 1800) {
        std::fprintf(stderr, "usage: record_sound <file.wav> <seconds, at most 1800>\n");
        return 2;
    }
    Need("CoInitializeEx", CoInitializeEx(nullptr, COINIT_MULTITHREADED));
    IMMDeviceEnumerator* devices = nullptr;
    Need("the device list", CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices)));
    IMMDevice* device = nullptr;
    Need("the default speakers", devices->GetDefaultAudioEndpoint(eRender, eConsole, &device));
    IAudioClient* client = nullptr;
    Need("the audio client", device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(&client)));
    WAVEFORMATEX* mix = nullptr;
    Need("the mix format", client->GetMixFormat(&mix));
    if (mix->wBitsPerSample != 32) Die("a mix of 32-bit floats", E_NOTIMPL);
    Need("the loopback", client->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK, 10'000'000, 0, mix, nullptr));
    IAudioCaptureClient* capture = nullptr;
    Need("the capture client", client->GetService(IID_PPV_ARGS(&capture)));

    std::FILE* file = nullptr;
    if (fopen_s(&file, argv[1], "wb") != 0 || !file) Die("opening the file", E_ACCESSDENIED);
    WavHeader header;
    header.channels = mix->nChannels;
    header.rate = mix->nSamplesPerSec;
    header.block = static_cast<uint16_t>(mix->nChannels * 4);
    header.bytesPerSecond = header.rate * header.block;
    std::fwrite(&header, sizeof(header), 1, file);

    Need("the start", client->Start());
    SYSTEMTIME at;
    GetLocalTime(&at);
    const double start = Seconds();
    std::printf("%02u:%02u:%02u.%03u start, %u Hz, %u channels\n", at.wHour, at.wMinute, at.wSecond, at.wMilliseconds,
                static_cast<unsigned>(header.rate), static_cast<unsigned>(header.channels));
    std::fflush(stdout);

    uint64_t written = 0;  // frames
    std::vector<uint8_t> silence;
    const auto fill = [&](uint64_t frames) {
        if (frames == 0) return;
        silence.assign(static_cast<size_t>(frames * header.block), 0);
        std::fwrite(silence.data(), 1, silence.size(), file);
        written += frames;
    };
    const auto due = [&] { return static_cast<uint64_t>((Seconds() - start) * header.rate); };
    const uint64_t wanted = static_cast<uint64_t>(seconds * header.rate);
    while (written < wanted && Seconds() - start < seconds + 2) {
        Sleep(5);
        UINT32 packet = 0;
        Need("reading", capture->GetNextPacketSize(&packet));
        // Nothing came for a fifth of a second: the speakers were silent.
        if (packet == 0) {
            const uint64_t late = header.rate / 5;
            if (due() > written + late) fill(due() - written - late / 2);
            continue;
        }
        while (packet > 0) {
            BYTE* data = nullptr;
            UINT32 frames = 0;
            DWORD flags = 0;
            Need("reading", capture->GetBuffer(&data, &frames, &flags, nullptr, nullptr));
            if (flags & AUDCLNT_BUFFERFLAGS_SILENT) {
                fill(frames);
            } else {
                std::fwrite(data, header.block, frames, file);
                written += frames;
            }
            Need("reading", capture->ReleaseBuffer(frames));
            Need("reading", capture->GetNextPacketSize(&packet));
        }
    }
    client->Stop();
    header.dataSize = static_cast<uint32_t>(std::min<uint64_t>(written * header.block, 0xFFFFFF00u));
    header.size = header.dataSize + 36;
    std::fseek(file, 0, SEEK_SET);
    std::fwrite(&header, sizeof(header), 1, file);
    std::fclose(file);
    std::printf("%.2f s written\n", static_cast<double>(written) / header.rate);
    return 0;
}
