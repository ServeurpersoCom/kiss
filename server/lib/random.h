#pragma once
// random.h: the chance of the server, which its host alone draws: the seed a
// turn derives the ids of its entries from, and the id of what enters
// outside a turn

#include <cstdint>
#include <string>

// 64 random bits
uint64_t random_seed();

// a random UUID, version 4 of RFC 9562
std::string random_uuid();
