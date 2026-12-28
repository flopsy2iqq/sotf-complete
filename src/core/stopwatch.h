#pragma once
// Time that has passed, and how much of it this thread did not run. It waits
// when a page of code or data has to come from the disk, some 10 ms each on a
// hard disk, for a lock, or because others have all the cores.
#include <cstdint>
#include <string>

namespace sc {

class Stopwatch {
public:
    Stopwatch() { Restart(); }
    void Restart();
    double Ms() const;
    double WaitedMs() const;  // 0 where the system does not say
    std::string Text() const;  // "19.6 ms, 17.2 of them waiting"

private:
    int64_t start_ = 0;
    uint64_t clock_ = 0, ran_ = 0;  // cycles
};

}  // namespace sc
