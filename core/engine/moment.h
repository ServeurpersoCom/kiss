#pragma once
// moment.h: a moment to the minute. A key holds it in UTC, 2026-12-23T22:30Z,
// and a line shows it so: moments sort as text and stand whatever the time
// zone of the machine does. A line sets one by a delay from now

#include "engine/text.h"

#include <string>

// the forms a line writes a delay in
constexpr const char * DELAY_FORMS = "+30m, +2h, +1d, +1h30m";

// the minute a time in milliseconds since the epoch stands in
std::string moment_of(double ms);

// the moment a delay leads to from now on, as a key holds it, to the nearest
// minute; fails on a word that is no delay, and on one of more than a year
std::string moment_read(const std::string & word, double now);
