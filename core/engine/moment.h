#pragma once
// moment.h: a moment to the minute as a line writes it and as a key holds it,
// 2026-12-23T23:30, in the time of the machine, so moments sort as text

#include "engine/text.h"

#include <string>

// the forms a line writes a moment in
constexpr const char * MOMENT_FORMS = "HH:MM, YYYY-MM-DDTHH:MM, +30m, +2h, +1d, +1h30m";

// the minute a time in milliseconds since the epoch stands in
std::string moment_of(double ms);

// the moment a word names from now on: the next HH:MM, a date, or a delay
// after +, to the nearest minute; fails on a word of no such form, and on a
// date that is past
std::string moment_read(const std::string & word, double now);

// the moment a word names among those held: one whole or a prefix that names
// it alone, else the first at HH:MM; fails when it names none
std::string moment_among(const std::string & word, const words_t & held);
