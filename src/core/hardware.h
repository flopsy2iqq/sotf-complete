#pragma once
// What the computer is made of, and which quality preset suits it.
//
// The name of the graphics card says how strong it is, the size of the picture
// how much it has to do. Little memory on it, few threads of the processor and
// little memory in the computer each set a limit. All of this is a first guess
// and only has to be right within one step: quality.h watches the times
// afterwards, and the player has the last word.
#include <string>

#include "frame.h"

namespace sc::hardware {

struct Computer {  // "" or 0: nobody says
    std::string card;           // "NVIDIA GeForce RTX 3080"
    int cardMemory = 0;         // MB
    std::string processor;      // "Intel(R) CC150 CPU @ 3.50GHz"
    int threads = 0;
    int memory = 0;             // MB
    int width = 0, height = 0;  // the picture
};

// What the engine knows. False with the reason when it does not say.
bool Ready(std::string* error);
Computer Look();

// How strong a card is. A GTX 1060 has 60, a 1070 has 70, and ten more are
// about half as many frames again. Without a name that is known the memory
// has to do.
int Strength(const std::string& card, int memoryMb);
// The best preset that the memory and the threads leave room for, and the one
// to start with, which is never above it.
Tier Limit(const Computer& computer);
Tier Suits(const Computer& computer);

// Without the "(R)" and "@ 3.50GHz" of the makers: "Intel CC150".
std::string ShortName(std::string name);
// 10053 MB are 10 GB to everybody.
int Gigabytes(int mb);

}  // namespace sc::hardware
