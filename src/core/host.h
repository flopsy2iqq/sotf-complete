#pragma once
// Gets the mod into the game and runs it.
//
// hid.dll's DllMain calls Start, which only starts a thread, and only in the
// game. The thread waits for GameAssembly.dll and the game's window, and then
// has the window's own thread (Unity's main thread) do the rest, through a
// WH_GETMESSAGE hook: find the names, and place the one hook every frame comes
// through, on FMOD_StudioSystem.Update. That function runs once per frame, in
// the menu too, and is small and stable. After that the message hook and the
// thread are gone.
//
// On the first tick the settings are read and the other mods are listed. Then,
// each tick: world::Fill, quality::Update, runner::Tick.
#include <windows.h>

#include <string>
#include <vector>

namespace sc::host {

void Start(HMODULE self);  // from DllMain

// Work that need not wait for the game: half a minute passes before the first
// tick. A static object of this type has it done on the mod's own thread, when
// GameDir is known and the log is open. No settings are read yet, and there is
// no runtime to call. Tests take the functions from All.
struct Early {
    explicit Early(void (*work)());
    static std::vector<void (*)()>& All();
};

enum class Attach { kNotYet, kDone, kFailed };
// One attempt on the calling (main) thread.
Attach TryAttach(HMODULE gameAssembly);

// The game's folder, without a backslash at the end, and the mod's in it.
const std::wstring& GameDir();
std::wstring ModDir();

uint64_t Ticks();

// Tests: another program and window class instead of the game's.
struct Config {
    const wchar_t* exe = L"SonsOfTheForest.exe";
    const wchar_t* windowClass = L"UnityWndClass";
};
void StartForTest(const Config& config);
void ForgetForTest();  // takes the hook out

}  // namespace sc::host
