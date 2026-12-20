// clock.cpp: the one clock of the server

#include "lib/clock.h"

#include <algorithm>
#include <chrono>
#include <mutex>

double clock_now() {
    static std::mutex           m;
    static double               last = 0;
    std::lock_guard<std::mutex> lock(m);
    using namespace std::chrono;
    last = std::max(last, duration<double, std::milli>(system_clock::now().time_since_epoch()).count());
    return last;
}
