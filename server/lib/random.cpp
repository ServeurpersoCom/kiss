// random.cpp: the chance of the server

#include "lib/random.h"

#include "lib/conversation.h"

#include <mutex>
#include <random>

uint64_t random_seed() {
    static std::mutex           m;
    static std::mt19937_64      rng{ std::random_device{}() };
    std::lock_guard<std::mutex> lock(m);
    return rng();
}

std::string random_uuid() {
    const uint64_t high = random_seed();
    return conversation_uuid(high, random_seed());
}
