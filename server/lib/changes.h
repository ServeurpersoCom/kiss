#pragma once
// changes.h: the wait of the threads that follow the library, which itself
// waits for nothing

#include <cstdint>

// how many times the library changed, once that is no more seen, or after
// wait_ms; a thread that reads the library after each wait misses no change,
// one that comes while it reads ending the next wait at once
uint64_t changes_wait(uint64_t seen, int wait_ms);
