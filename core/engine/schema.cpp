// schema.cpp: the keys every module declares

#include "engine/schema.h"

#include "engine/moment.h"
#include "engine/near.h"
#include "engine/parse.h"
#include "engine/values.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <stdexcept>

std::string stored(const std::string & key, const std::string & item) {
    return item.empty() ? key : key + " " + item;
}

std::pair<std::string, std::string> unstore(const std::string & s) {
    const words_t         w    = split(s, ' ');
    const engine_module * m    = find_module(w[0]);
    const size_t          item = m && flat(*m) ? 1 : 2;
    return { join(words_t(w.begin(), w.begin() + (long) item), " "), w.size() > item ? w[item] : "" };
}

std::string module_of(const std::string & key) {
    return key.substr(0, key.find(' '));
}

bool flat(const engine_module & m) {
    return m.keys.size() == 1 && m.keys[0].name.empty();
}

std::string key_of(const std::string & module, const std::string & name) {
    return name.empty() ? module : module + " " + name;
}

bool owns(const std::string & module, const std::string & key) {
    return module_of(key) == module;
}

// the modules, sorted by name once every file registered its own
static std::vector<engine_module> & registry() {
    static std::vector<engine_module> modules;
    return modules;
}

// the sources registered so far, by module, what asks the items and what
// remembers them: a module and its sources register in no order, so each takes
// the other once both are there
using items_t = std::vector<engine_group> (*)(const engine_reader &, const std::string &);
using known_t = std::vector<engine_group> (*)(const engine_reader &);

static std::map<std::string, std::pair<items_t, known_t>> & sources() {
    static std::map<std::string, std::pair<items_t, known_t>> items;
    return items;
}

bool engine_register(engine_module (*make)()) {
    engine_module m  = make();
    const auto    it = sources().find(m.name);
    if (it != sources().end()) {
        m.items = it->second.first;
        m.known = it->second.second;
    }
    std::vector<engine_module> & list = registry();
    list.push_back(m);
    std::sort(list.begin(), list.end(),
              [](const engine_module & a, const engine_module & b) { return a.name < b.name; });
    return true;
}

bool engine_source(const char * module, items_t items, known_t known) {
    sources()[module] = { items, known };
    for (engine_module & m : registry()) {
        if (m.name == module) {
            m.items = items;
            m.known = known;
        }
    }
    return true;
}

// what a host declared: the modules it added, the keys it added to those the
// engine had, by module, and those of them it verifies
static std::vector<std::string> & declared_modules() {
    static std::vector<std::string> names;
    return names;
}

static std::vector<std::pair<std::string, std::string>> & declared_keys() {
    static std::vector<std::pair<std::string, std::string>> keys;
    return keys;
}

static std::vector<std::string> & declared_verified() {
    static std::vector<std::string> names;
    return names;
}

static void drop_key(engine_module & m, const std::string & name) {
    m.keys.erase(std::remove_if(m.keys.begin(), m.keys.end(), [&](const engine_key & k) { return k.name == name; }),
                 m.keys.end());
}

void engine_declare(const engine_module & m) {
    for (engine_module & had : registry()) {
        if (had.name != m.name) {
            continue;
        }
        for (const engine_key & k : m.keys) {
            const bool own =
                std::any_of(had.keys.begin(), had.keys.end(), [&](const engine_key & x) { return x.name == k.name; });
            if (!own) {
                had.keys.push_back(k);
                declared_keys().push_back({ m.name, k.name });
            }
        }
        if (m.verified && !had.verified) {
            had.verified = true;
            declared_verified().push_back(m.name);
        }
        return;
    }
    registry().push_back(m);
    declared_modules().push_back(m.name);
}

void engine_undeclare() {
    for (const auto & k : declared_keys()) {
        for (engine_module & m : registry()) {
            if (m.name == k.first) {
                drop_key(m, k.second);
            }
        }
    }
    for (const std::string & name : declared_modules()) {
        registry().erase(std::remove_if(registry().begin(), registry().end(),
                                        [&](const engine_module & m) { return m.name == name; }),
                         registry().end());
    }
    for (const std::string & name : declared_verified()) {
        for (engine_module & m : registry()) {
            m.verified = m.verified && m.name != name;
        }
    }
    declared_keys().clear();
    declared_modules().clear();
    declared_verified().clear();
}

const engine_module * find_module(const std::string & name) {
    for (const engine_module & m : registry()) {
        if (m.name == name) {
            return &m;
        }
    }
    return nullptr;
}

const engine_key * find_key(const std::string & key) {
    const engine_module * m = find_module(module_of(key));
    if (!m) {
        return nullptr;
    }
    for (const engine_key & k : m->keys) {
        if (key_of(m->name, k.name) == key) {
            return &k;
        }
    }
    return nullptr;
}

words_t module_names() {
    words_t names;
    for (const engine_module & m : registry()) {
        names.push_back(m.name);
    }
    std::sort(names.begin(), names.end());
    return names;
}

static words_t key_names(const std::string & module) {
    words_t names;
    for (const engine_key & k : find_module(module)->keys) {
        names.push_back(k.name);
    }
    std::sort(names.begin(), names.end());
    return names;
}

words_t item_keys(const std::string & module, const std::string & item) {
    words_t keys;
    for (const engine_key & k : find_module(module)->keys) {
        if (k.named) {
            keys.push_back(stored(key_of(module, k.name), item));
        }
    }
    return keys;
}

bool collection(const std::string & module) {
    for (const engine_key & k : find_module(module)->keys) {
        if (k.named) {
            return true;
        }
    }
    return false;
}

std::string schema_module(const std::string & word) {
    const words_t     names  = module_names();
    const std::string module = pick(word, names, "key");
    // a key written with dots, tools.use, is the key with blanks
    if (word.find('.') != std::string::npos) {
        std::string spaced = word;
        std::replace(spaced.begin(), spaced.end(), '.', ' ');
        fail("unknown key \"" + word + "\", did you mean " + spaced);
    }
    if (module.empty()) {
        fail("unknown key \"" + word + "\"" + did_you_mean(word, names));
    }
    return module;
}

static std::string schema_key(const std::string & module, const std::string & word) {
    return pick(word, key_names(module), module + " key");
}

std::string schema_key_after(const std::string & module, const std::string & word, bool followed) {
    const std::string key = schema_key(module, word);
    if (key.empty() || key == word || followed || !collection(module) || !find_key(key_of(module, key))->named) {
        return key;
    }
    return "";
}

// a number as it reads back: a whole number in all its digits, as JavaScript
// writes it below 1e21, any other in the shortest digits that give it back
static std::string number(double n) {
    char buf[32];
    if (n == std::floor(n) && std::fabs(n) < 1e21) {
        snprintf(buf, sizeof(buf), "%.0f", n);
        return buf;
    }
    for (int precision = 1; precision <= 17; precision++) {
        snprintf(buf, sizeof(buf), "%.*g", precision, n);
        if (strtod(buf, nullptr) == n) {
            break;
        }
    }
    return buf;
}

// the schemes a url takes
static const char * const URL_SCHEMES[] = { "http://", "https://" };

// a url as a key keeps it, the slashes it ends on left out, so what is kept
// reads back the same: http or https in small letters, as a request reads it,
// with a host after it; one that names no scheme is relative to the site of
// the host, for a host that has one, and kept as typed, so it follows the site
// wherever it is served. None holds a blank or a control character
static std::string url(const std::string & raw) {
    const std::string kept     = raw.substr(0, raw.find_last_not_of('/') + 1);
    const bool        spelled  = std::none_of(kept.begin(), kept.end(), [](unsigned char c) { return c <= ' '; });
    const size_t      colon    = kept.find(':');
    const bool        relative = colon == std::string::npos || colon == 0 || kept.find('/') < colon;
    if (kept.empty() || !spelled || (relative && !site_given())) {
        fail("\"" + raw + "\" is not a URL");
    }
    if (relative) {
        return kept;
    }
    for (const char * scheme : URL_SCHEMES) {
        const std::string s = scheme;
        if (!starts_with(raw, s)) {
            continue;
        }
        // a host follows the scheme
        if (raw.size() == s.size() || raw.find_first_of("/?#", s.size()) == s.size()) {
            fail("\"" + raw + "\" is not a URL");
        }
        return kept;
    }
    fail("\"" + raw + "\" is not http or https");
}

// the value a key takes from what a line writes
static std::string check(const engine_key & def, const std::string & raw) {
    switch (def.kind) {
        case ENGINE_STRING:
            return raw;
        case ENGINE_URL:
            return url(raw);
        case ENGINE_SECRET:
            if (raw.empty()) {
                fail("a secret is never empty");
            }
            if (raw == REMOVED) {
                fail("\"" + std::string(REMOVED) +
                     "\" masks a secret, it is not a value -> the line without a value asks the user");
            }
            return raw;
        case ENGINE_NUMBER:
            {
                char *       end = nullptr;
                const double n   = strtod(raw.c_str(), &end);
                if (trim(raw).empty() || *end || !std::isfinite(n)) {
                    fail("\"" + raw + "\" is not a number");
                }
                if (def.integer && n != std::floor(n)) {
                    fail("\"" + raw + "\" is not a whole number");
                }
                if (def.min && n < *def.min) {
                    fail("\"" + raw + "\" is below " + number(*def.min));
                }
                // a whole number is one an int holds, as whatever reads it
                // takes it
                const std::optional<double> max = def.max || !def.integer ? def.max : std::optional<double>(INT_MAX);
                if (max && n > *max) {
                    fail("\"" + raw + "\" is above " + number(*max));
                }
                return number(n);
            }
        case ENGINE_ENUM:
            {
                // a value may be any prefix that names one value only, as IOS
                // reads it, and is kept whole
                const std::string value = raw.empty() ? "" : pick(raw, def.values, "value");
                if (value.empty()) {
                    fail("\"" + raw + "\" is not one of " + join(def.values, " "));
                }
                return value;
            }
    }
    fail("unknown kind");
}

std::string schema_parse(const std::string & key, const std::string & raw) {
    try {
        const engine_key & def   = *find_key(key);
        const std::string  value = check(def, raw);
        const std::string  why   = def.check ? def.check(value) : "";
        if (!why.empty()) {
            fail(why);
        }
        return value;
    } catch (const std::runtime_error & e) {
        fail(key + ": " + e.what());
    }
}

key_words schema_read(const words_t & words) {
    if (words.empty()) {
        throw incomplete();
    }
    const std::string module = schema_module(words[0]);
    // how many words name the key
    const size_t      named  = flat(*find_module(module)) ? 1 : 2;
    if (words.size() < named) {
        throw incomplete();
    }
    const std::string word = named == 1 ? "" : schema_key(module, words[1]);
    if (named == 2 && word.empty()) {
        fail("unknown key \"" + module + " " + words[1] + "\"" +
             did_you_mean(words[1], key_names(module), module + " "));
    }
    const std::string  key  = key_of(module, word);
    const engine_key * def  = find_key(key);
    const auto         rest = words.begin() + (long) named;
    if (!def->named) {
        return { key, def, module, "", words_t(rest, words.end()) };
    }
    if (rest == words.end()) {
        throw incomplete();
    }
    if (rest->empty() || (!def->moment && !item_name(*rest))) {
        fail("\"" + *rest + "\" is not a " + module + " name");
    }
    return { key, def, module, *rest, words_t(rest + 1, words.end()) };
}

words_t schema_next(const engine_reader & config,
                    const words_t &       words,
                    bool                  value,
                    bool                  items,
                    const engine_known &  known) {
    // the items of a module, those set then those its sources know
    const auto all = [&](const std::string & module) {
        words_t    out = config.names(module);
        const auto it  = known.find(module);
        if (it != known.end()) {
            for (const std::string & n : it->second) {
                if (std::find(out.begin(), out.end(), n) == out.end()) {
                    out.push_back(n);
                }
            }
        }
        return out;
    };
    try {
        if (words.empty()) {
            return module_names();
        }
        const std::string module = schema_module(words[0]);
        words_t           keys   = key_names(module);
        const size_t      named  = flat(*find_module(module)) ? 1 : 2;
        if (words.size() < named) {
            if (items && collection(module)) {
                for (const std::string & n : all(module)) {
                    keys.push_back(n);
                }
            }
            return keys;
        }
        const std::string word = named == 1 ? "" : schema_key(module, words[1]);
        if (named == 2 && word.empty()) {
            return {};
        }
        const std::string  key = key_of(module, word);
        const engine_key * def = find_key(key);
        if (def->named && words.size() == named) {
            // a moment is set by a delay
            if (def->moment && value) {
                return { hint(DELAY_FORMS) };
            }
            words_t names = all(module);
            if (value) {
                names.push_back(hint("name"));
            }
            return names;
        }
        if (!value || words.size() != named + (def->named ? 1 : 0)) {
            return {};
        }
        if (def->kind == ENGINE_ENUM) {
            return def->values;
        }
        static const char * const kinds[] = { "string", "number", "enum", "secret", "url" };
        words_t                   next;
        const auto                current =
            def->kind == ENGINE_SECRET ? std::nullopt : config.get(key, def->named ? words[named] : "");
        if (current && !current->empty()) {
            next.push_back(quote(*current));
        }
        if (!def->of.empty()) {
            for (const std::string & n : all(def->of)) {
                if (std::find(next.begin(), next.end(), n) == next.end()) {
                    next.push_back(n);
                }
            }
        }
        next.push_back(hint(kinds[def->kind]));
        return next;
    } catch (const std::runtime_error &) {
        return {};
    }
}

bool secret(const std::string & s) {
    const engine_key * def = find_key(unstore(s).first);
    return def && def->kind == ENGINE_SECRET;
}

std::string set_line(const std::string & s, const std::string & v) {
    return std::string(SET) + " " + s + " " + quote(v);
}

std::string show_line(const std::string & s, const std::string & v) {
    return secret(s) ? comment(s + " is set") : set_line(s, v);
}

std::string no_line(const std::string & s) {
    return std::string(NO) + " " + s;
}

std::string schema_validate(const engine_reader & config) {
    words_t broken;
    for (const engine_module & m : schema_modules()) {
        const std::string reason = m.validate ? m.validate(config) : "";
        if (!reason.empty()) {
            broken.push_back(m.name + ": " + reason);
        }
    }
    return join(broken, "\n");
}

const std::vector<engine_module> & schema_modules() {
    return registry();
}
