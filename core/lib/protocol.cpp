// protocol.cpp: the protocols an endpoint speaks, each a file of protocols/

#include "lib/protocol.h"

#include <algorithm>
#include <cctype>

const protocol & protocol_chat();
const protocol & protocol_messages();
const protocol & protocol_responses();

bool api_caseless::operator()(const std::string & a, const std::string & b) const {
    return std::lexicographical_compare(a.begin(), a.end(), b.begin(), b.end(), [](unsigned char x, unsigned char y) {
        return std::tolower(x) < std::tolower(y);
    });
}

const std::vector<const protocol *> & api_protocols() {
    static const std::vector<const protocol *> all = { &protocol_chat(), &protocol_messages(), &protocol_responses() };
    return all;
}

const protocol * api_protocol(const std::string & name) {
    for (const protocol * p : api_protocols()) {
        if (name == p->name) {
            return p;
        }
    }
    return api_protocols()[0];
}
