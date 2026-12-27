// hardware.h: which preset suits which computer.
#include "hardware.h"

#include "test_framework.h"

using namespace sc;
using namespace sc::hardware;

namespace {

// A usual computer around the card.
Computer With(const char* card, int cardMemory, int width = 1920, int height = 1080) {
    return {.card = card, .cardMemory = cardMemory, .processor = "", .threads = 12, .memory = 16000, .width = width, .height = height};
}

}  // namespace

TEST(Hardware_APresetForEveryCard) {
    struct Case {
        const char* card;
        int memory;
        Tier suits;  // in 1920 x 1080
    };
    const Case cases[] = {
        {"NVIDIA GeForce GTX 750 Ti", 2019, Tier::kLow},
        {"NVIDIA GeForce GTX 960", 4026, Tier::kLow},
        {"NVIDIA GeForce GTX 1050 Ti", 4018, Tier::kLow},
        {"NVIDIA GeForce GTX 1060 6GB", 6052, Tier::kLow},
        {"NVIDIA GeForce GTX 1070", 8088, Tier::kMedium},
        {"NVIDIA GeForce GTX 1080 Ti", 11127, Tier::kHigh},
        {"NVIDIA GeForce GTX 1650", 3937, Tier::kLow},
        {"NVIDIA GeForce GTX 1660 SUPER", 5966, Tier::kMedium},
        {"NVIDIA GeForce RTX 2060", 5980, Tier::kMedium},
        {"NVIDIA GeForce RTX 2070 SUPER", 8019, Tier::kHigh},
        {"NVIDIA GeForce RTX 3050 Ti Laptop GPU", 3962, Tier::kLow},
        {"NVIDIA GeForce RTX 3060", 12084, Tier::kHigh},
        {"NVIDIA GeForce RTX 3060 Laptop GPU", 5996, Tier::kMedium},
        {"NVIDIA GeForce RTX 3080", 10053, Tier::kUltra},
        {"NVIDIA GeForce RTX 4060", 7956, Tier::kHigh},
        {"NVIDIA GeForce RTX 4070", 11994, Tier::kUltra},
        {"NVIDIA GeForce RTX 5060", 7899, Tier::kHigh},
        {"NVIDIA GeForce RTX 5070 Ti", 15922, Tier::kUltra},
        {"NVIDIA GeForce MX450", 1963, Tier::kLow},
        {"NVIDIA GeForce GT 1030", 1996, Tier::kLow},
        {"AMD Radeon RX 580", 8159, Tier::kLow},
        {"Radeon RX 570 Series", 4062, Tier::kLow},
        {"AMD Radeon RX 5700 XT", 8151, Tier::kHigh},
        {"AMD Radeon RX 6500 XT", 4058, Tier::kLow},
        {"AMD Radeon RX 6600", 8151, Tier::kHigh},
        {"AMD Radeon RX 6700 XT", 12235, Tier::kHigh},
        {"AMD Radeon RX 6800 XT", 16315, Tier::kUltra},
        {"AMD Radeon RX 7600", 8151, Tier::kHigh},
        {"AMD Radeon RX 7900 XTX", 24457, Tier::kUltra},
        {"AMD Radeon RX 9070 XT", 16304, Tier::kUltra},
        {"AMD Radeon RX 6700 XT (RADV NAVI22)", 12272, Tier::kHigh},  // through Proton
        {"AMD Radeon(TM) Graphics", 8108, Tier::kLow},                // a part of the processor
        {"AMD Radeon 780M Graphics", 8108, Tier::kLow},
        {"AMD Custom GPU 0405 (RADV VANGOGH)", 8192, Tier::kLow},     // the Steam Deck
        {"Intel(R) UHD Graphics 770", 8105, Tier::kLow},
        {"Intel(R) Iris(R) Xe Graphics", 8105, Tier::kLow},
        {"Intel(R) Arc(TM) A770 Graphics", 16256, Tier::kMedium},
        {"Intel(R) Arc(TM) B580 Graphics", 12216, Tier::kHigh},
        {"Intel(R) Arc(TM) Graphics", 8105, Tier::kLow},
    };
    for (const Case& c : cases) {
        const Tier got = Suits(With(c.card, c.memory));
        if (got != c.suits)
            sc_test::Fail(__FILE__, __LINE__, std::string(c.card) + ": " + ByTier(got, "low", "medium", "high", "ultra") + " with " +
                                         std::to_string(Strength(c.card, c.memory)));
    }
}

TEST(Hardware_NewerAndBiggerIsNeverWeaker) {
    const char* const order[] = {"NVIDIA GeForce GTX 1050", "NVIDIA GeForce GTX 1060 6GB", "NVIDIA GeForce GTX 1070",
                                 "NVIDIA GeForce RTX 2070", "NVIDIA GeForce RTX 3070", "NVIDIA GeForce RTX 4070",
                                 "NVIDIA GeForce RTX 4080", "NVIDIA GeForce RTX 5080", "NVIDIA GeForce RTX 5090"};
    for (size_t i = 1; i < std::size(order); ++i) CHECK(Strength(order[i], 0) > Strength(order[i - 1], 0));
    CHECK(Strength("NVIDIA GeForce RTX 3080 Laptop GPU", 0) < Strength("NVIDIA GeForce RTX 3080", 0));
    CHECK(Strength("NVIDIA GeForce RTX 3080 Ti", 0) > Strength("NVIDIA GeForce RTX 3080", 0));
    CHECK(Strength("AMD Radeon RX 6600M", 0) < Strength("AMD Radeon RX 6600", 0));
}

TEST(Hardware_ALargerPictureNeedsAStrongerCard) {
    CHECK(Suits(With("NVIDIA GeForce RTX 3080", 10053, 2560, 1440)) == Tier::kHigh);
    CHECK(Suits(With("NVIDIA GeForce RTX 3080", 10053, 3840, 2160)) == Tier::kMedium);
    CHECK(Suits(With("NVIDIA GeForce RTX 4090", 24142, 2560, 1440)) == Tier::kUltra);
    CHECK(Suits(With("NVIDIA GeForce RTX 2060", 6052, 3840, 2160)) == Tier::kLow);
    // A smaller one helps a little.
    CHECK(Suits(With("NVIDIA GeForce GTX 1060 6GB", 6052, 1280, 720)) == Tier::kMedium);
    CHECK(Suits(With("NVIDIA GeForce GTX 1050", 4018, 1280, 720)) == Tier::kLow);
}

TEST(Hardware_LittleMemoryAndFewThreadsEachSetALimit) {
    Computer c = With("NVIDIA GeForce RTX 4080", 16000);
    CHECK(Suits(c) == Tier::kUltra && Limit(c) == Tier::kUltra);
    c.threads = 8;
    CHECK(Suits(c) == Tier::kHigh && Limit(c) == Tier::kHigh);
    c.threads = 6;
    CHECK(Suits(c) == Tier::kMedium);
    c.threads = 4;
    CHECK(Suits(c) == Tier::kLow);
    c.threads = 16;
    c.memory = 8100;
    CHECK(Suits(c) == Tier::kMedium);
    c.memory = 32000;
    c.cardMemory = 6000;
    CHECK(Suits(c) == Tier::kHigh);
    c.cardMemory = 2000;
    CHECK(Suits(c) == Tier::kLow);
}

TEST(Hardware_WhatNobodyKnowsIsMedium) {
    CHECK(Suits({}) == Tier::kMedium);
    CHECK(Limit({}) == Tier::kUltra);
    // A name of tomorrow: its memory says enough.
    CHECK(Suits(With("Moore Threads MTT S80", 16000)) == Tier::kUltra);
    CHECK(Suits(With("NVIDIA RTX A2000", 6000)) == Tier::kMedium);
}

TEST(Hardware_NamesAsAPersonWouldSayThem) {
    CHECK(ShortName("NVIDIA GeForce RTX 3080") == "GeForce RTX 3080");
    CHECK(ShortName("Intel(R) CC150 CPU @ 3.50GHz") == "Intel CC150");
    CHECK(ShortName("11th Gen Intel(R) Core(TM) i7-11800H @ 2.30GHz") == "11th Gen Intel Core i7-11800H");
    CHECK(ShortName("AMD Ryzen 5 5600X 6-Core Processor             ") == "AMD Ryzen 5 5600X");
    CHECK(ShortName("AMD Ryzen 7 5800H with Radeon Graphics        ") == "AMD Ryzen 7 5800H");
    CHECK(ShortName("") == "");
    CHECK_EQ(Gigabytes(10053), 10);
    CHECK_EQ(Gigabytes(16334), 16);
    CHECK_EQ(Gigabytes(3962), 4);
}
