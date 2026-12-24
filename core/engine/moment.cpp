// moment.cpp: the moments of a schedule

#include "engine/moment.h"

#include "engine/near.h"

#include <algorithm>
#include <cmath>

static const double MINUTE_MS = 60000;
static const double HOUR_MS   = 60 * MINUTE_MS;
static const double DAY_MS    = 24 * HOUR_MS;

// the longest delay, a year
static const double DELAY_MAX_MS = 366 * DAY_MS;

// how many characters of a moment its date takes
static const size_t DATE_SIZE = 10;

// what keeps the date of a moment from its time
static const char TIME_MARK = 'T';

std::string moment_of(double ms) {
    std::string at = local_time(ms);
    at[DATE_SIZE]  = TIME_MARK;
    return at;
}

// whether a word has the form of another, a digit where that one holds 0,
// else the same character
static bool shaped(const std::string & word, const std::string & form) {
    return word.size() == form.size() && std::equal(word.begin(), word.end(), form.begin(), [](char c, char f) {
               return f == '0' ? c >= '0' && c <= '9' : c == f;
           });
}

// HH:MM as a moment holds it, empty for a word of another form
static std::string time_of(const std::string & word) {
    const std::string at = shaped(word, "0:00") ? "0" + word : word;
    return shaped(at, "00:00") && at < "24:00" && at[3] < '6' ? at : "";
}

// whether a date stands in the calendar
static bool dated(const std::string & date) {
    if (!shaped(date, "0000-00-00")) {
        return false;
    }
    const int year  = std::stoi(date.substr(0, 4));
    const int month = std::stoi(date.substr(5, 2));
    const int day   = std::stoi(date.substr(8, 2));
    if (month < 1 || month > 12) {
        return false;
    }
    static const int DAYS[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    const bool       leap   = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
    return day >= 1 && day <= DAYS[month - 1] + (month == 2 && leap ? 1 : 0);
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
    const std::string here = moment_of(now);
    if (!word.empty() && word[0] == '+') {
        const double ms = delay_of(word);
        if (ms > DELAY_MAX_MS) {
            fail("\"" + word + "\" is more than a year away");
        }
        if (ms > 0) {
            return moment_of(std::round((now + ms) / MINUTE_MS) * MINUTE_MS);
        }
    }
    const std::string time = time_of(word);
    if (!time.empty()) {
        // the day after, however many hours this one has
        double day = now;
        while (moment_of(day).substr(0, DATE_SIZE) + TIME_MARK + time <= here) {
            day += HOUR_MS;
        }
        return moment_of(day).substr(0, DATE_SIZE) + TIME_MARK + time;
    }
    if (word.size() > DATE_SIZE + 1 && word[DATE_SIZE] == TIME_MARK && dated(word.substr(0, DATE_SIZE)) &&
        time_of(word.substr(DATE_SIZE + 1)) == word.substr(DATE_SIZE + 1)) {
        if (word <= here) {
            fail(word + " is past, it is " + here);
        }
        return word;
    }
    fail("\"" + word + "\" is no moment -> " + MOMENT_FORMS);
}

std::string moment_among(const std::string & word, const words_t & held) {
    const std::string time = time_of(word);
    const auto        at   = std::find_if(held.begin(), held.end(), [&](const std::string & m) {
        return !time.empty() && m.substr(DATE_SIZE + 1) == time;
    });
    return at != held.end() ? *at : choose(word, held, "moment");
}
