// keychain.cpp: the placement of a key and the check of a key presented

#include "engine/keychain.h"

#include "engine/schema.h"

#include <cstring>
#include <optional>

// a character of a header name or of a scheme, a token of HTTP
static bool tchar(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
           std::strchr("!#$%&'*+-.^_`|~", c) != nullptr;
}

static bool token(const std::string & s) {
    for (char c : s) {
        if (!tchar(c)) {
            return false;
        }
    }
    return !s.empty();
}

bool placement(const std::string & auth, std::string & name, std::string & scheme) {
    const size_t colon = auth.find(':');
    name               = trim(auth.substr(0, colon));
    scheme             = colon == std::string::npos ? "" : trim(auth.substr(colon + 1));
    return token(name) && (scheme.empty() || token(scheme));
}

bool credential(const engine_reader & config,
                const std::string &   auth,
                const std::string &   module,
                const std::string &   item,
                std::string &         header,
                std::string &         value) {
    std::string scheme;
    const auto  key = config.reveal(module + " key", item);
    if (!key || key->empty() || !placement(auth, header, scheme)) {
        return false;
    }
    value = scheme.empty() ? *key : scheme + " " + *key;
    return true;
}

bool keychain_admits(const std::string & presented) {
    std::optional<std::string> key;
    engine_with([&](const engine_reader & config) { key = config.reveal("server key"); });
    if (!key) {
        return false;
    }
    unsigned char diff = (unsigned char) (presented.size() != key->size());
    for (size_t i = 0; i < presented.size() || i < key->size(); i++) {
        diff |= (unsigned char) ((i < presented.size() ? presented[i] : 0) ^ (i < key->size() ? (*key)[i] : 0));
    }
    return diff == 0;
}
