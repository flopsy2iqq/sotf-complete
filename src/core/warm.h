#pragma once
// The code of the game, the engine and the mod, in memory before it is needed.
//
// Windows brings a DLL in piece by piece, each piece when it is used for the
// first time. On a hard disk that is some 10 ms for every piece, on whatever
// frame it happens: the first tick of a feature, the first rain, the first time
// the player opens the book. Loading a world also pushes out what was there
// before. The files together are 160 MB, read in one go they take a second.
#include <string>
#include <vector>

namespace sc::warm {

// On a thread of its own, after everything else that wants the disk: this DLL,
// GameAssembly.dll with its metadata, and UnityPlayer.dll. For the start of a
// world, while the screen is still black.
void Start();

// What Start does, for the tests. Brings the whole module, as it lies in
// memory, in; returns its bytes, 0 when it is none.
size_t BringIn(void* module);
// Reads a file, so that a mapped view of it finds its pages in memory.
size_t ReadThrough(const std::wstring& path);

}  // namespace sc::warm
