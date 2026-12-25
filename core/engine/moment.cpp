// moment.cpp: the moments of a schedule

#include "engine/moment.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

static const double MINUTE_MS = 60000;
static const double HOUR_MS   = 60 * MINUTE_MS;
static const double DAY_MS    = 24 * HOUR_MS;

// the longest delay, a year
static const double DELAY_MAX_MS = 366 * DAY_MS;

std::string moment_of(double ms) {
    const double minutes = std::floor(ms / MINUTE_MS);
    const double days    = std::floor(minutes / (24 * 60));
    const int    minute  = (int) (minutes - days * 24 * 60);
    // the date so many days after 1970-01-01
    const double z       = days + 719468;
    const double era     = std::floor(z / 146097);
    const int    doe     = (int) (z - era * 146097);
    const int    yoe     = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int    doy     = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const int    mp      = (5 * doy + 2) / 153;
    const int    month   = mp < 10 ? mp + 3 : mp - 9;
    char         buf[64];
    snprintf(buf, sizeof(buf), "%04d-%02d-%02dT%02d:%02dZ", (int) (era * 400) + yoe + (month <= 2), month,
             doy - (153 * mp + 2) / 5 + 1, minute / 60, minute % 60);
    return buf;
}

// the milliseconds of a delay, +1h30m, none for a word of another form
static double delay_of(const std::string & word) {
    double ms = 0, count = 0;
    bool   counted = false;
    for (size_t i = 1; i < word.size(); i++) {
        const char c = word[i];
        if (c >= '0' && c <= '9') {
            count   = std::min(count * 10 + (c - '0'), DELAY_MAX_MS);
            counted = true;
            continue;
        }
        const double unit = c == 'm' ? MINUTE_MS : c == 'h' ? HOUR_MS : c == 'd' ? DAY_MS : 0;
        if (!counted || unit == 0) {
            return 0;
        }
        ms += count * unit;
        count   = 0;
        counted = false;
    }
    return counted ? 0 : ms;
}

std::string moment_read(const std::string & word, double now) {
    const double ms = !word.empty() && word[0] == '+' ? delay_of(word) : 0;
    if (ms > DELAY_MAX_MS) {
        fail("\"" + word + "\" is more than a year away");
    }
    if (ms <= 0) {
        fail("\"" + word + "\" is no delay -> " + DELAY_FORMS);
    }
    return moment_of(std::round((now + ms) / MINUTE_MS) * MINUTE_MS);
}
