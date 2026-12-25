#pragma once
// schema.h: the keys every module declares, how a line names one, and the
// line that writes one back

#include "engine/engine.h"
#include "engine/text.h"

#include <utility>

// a stored key is the key, then the item name for a named key
std::string                         stored(const std::string & key, const std::string & item);
// the key and the item name of a stored key
std::pair<std::string, std::string> unstore(const std::string & s);
// the module of a key, its first word
std::string                         module_of(const std::string & key);
// whether a module is itself a key, model, its one key having no name
bool                                flat(const engine_module & m);
// the key a module names so, a module that is one being the key whole
std::string                         key_of(const std::string & module, const std::string & name);
// whether a key, stored or not, is one of a module
bool                                owns(const std::string & module, const std::string & key);

// what the rules of the modules refuse together, empty when all hold
std::string schema_validate(const engine_reader & config);

const std::vector<engine_module> & schema_modules();
const engine_module *              find_module(const std::string & name);
const engine_key *                 find_key(const std::string & key);
words_t                            module_names();
bool                               collection(const std::string & module);
// the stored keys an item can have, whether set or not
words_t                            item_keys(const std::string & module, const std::string & item);
std::string                        schema_module(const std::string & word);

// the key the word after a module names where an item may stand too: a key
// written whole, or a prefix of one taking no item or followed by its item;
// empty when the word names an item of a collection
std::string schema_key_after(const std::string & module, const std::string & word, bool followed);

// the value a key takes from what a line writes, checked against its kind
std::string schema_parse(const std::string & key, const std::string & raw);

struct key_words {
    std::string        key;
    const engine_key * def;
    std::string        module;
    std::string        item;
    words_t            rest;
};

// the key the words name, its item for a named key, and the words after it
key_words schema_read(const words_t & words);

// what may follow the words of a key: modules, keys, items, those set and those
// the sources know, and with a value its current one, a secret aside, and the
// items of the module it names
words_t schema_next(const engine_reader & config,
                    const words_t &       words,
                    bool                  value,
                    bool                  items,
                    const engine_known &  known);

bool        secret(const std::string & s);
// the line that sets a key, a secret with its value
std::string set_line(const std::string & s, const std::string & v);
// the line that shows a key, a secret out of view
std::string show_line(const std::string & s, const std::string & v);
// the line that takes a key back to its reset value
std::string no_line(const std::string & s);
