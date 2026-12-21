#pragma once
// laws.h: the laws a test holds: each one counted, the first broken ones
// told, and the count the test ends on; a test that holds tells that one
// line, what it logs kept aside and told only when a law breaks

#include <cstddef>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

// the broken laws a test tells one by one, the others only counted
constexpr size_t LAWS_TOLD = 8;

inline const char *          g_test  = "";
inline size_t                g_laws  = 0;
inline size_t                g_fails = 0;
// where the test logs while it runs, in the temporary directory, by its name:
// a test that dies before its count leaves its log there
inline std::filesystem::path g_log;
// where a log goes to be lost
#if defined(_WIN32)
constexpr const char * LAWS_NOWHERE = "NUL";
#else
constexpr const char * LAWS_NOWHERE = "/dev/null";
#endif

// the test the laws to come are those of, by the name of its target
inline void laws_of(const char * test) {
    g_test = test;
    g_log  = std::filesystem::temp_directory_path() / (std::string(test) + ".log");
    if (!freopen(g_log.string().c_str(), "w", stderr)) {
        printf("[Laws] %s: its log is not kept aside\n", test);
    }
}

inline void law(bool kept, const std::string & what) {
    g_laws++;
    if (!kept && g_fails++ < LAWS_TOLD) {
        fprintf(stderr, "[Laws] %s broken: %s\n", g_test, what.c_str());
    }
}

// the count the test ends on, and the code it exits with
inline int laws_told() {
    // the log leaves the file before the file is read, then goes
    if (freopen(LAWS_NOWHERE, "w", stderr) && g_fails) {
        std::ifstream     in(g_log, std::ios::binary);
        const std::string log((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        fwrite(log.data(), 1, log.size(), stdout);
    }
    std::error_code ec;
    std::filesystem::remove(g_log, ec);
    printf("[Laws] %s: %zu laws, %zu broken\n", g_test, g_laws, g_fails);
    return g_fails ? 1 : 0;
}
