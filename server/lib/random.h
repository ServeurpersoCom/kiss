#pragma once
// random.h: the chance of the server, which its host alone draws: the seed a
// turn derives the ids of its entries from

#include <cstdint>
#include <string>

// 64 random bits
uint64_t random_seed();
