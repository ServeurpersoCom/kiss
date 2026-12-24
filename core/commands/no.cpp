// no.cpp: no <module> <key> [name], no <module> <name>

#include "engine/moment.h"
#include "engine/near.h"
#include "engine/registry.h"
#include "engine/run.h"
#include "engine/schema.h"

#include <set>

// the items set alone, as no takes back nothing else
static words_t next_key_or_item(const completing & c) {
    return schema_next(c.config, c.args, false, true, {});
}

// the value the draft sets for a key leaves it, the layers below giving their
// own again, as IOS goes back to the default; a key the draft sets nothing
// for that a layer below holds is taken back by a line of its own, so the
// reset value applies, as IOS keeps no ip http server
static void take_back(layer & draft, const std::string & s) {
    const auto it = draft.find(s);
    if ((it == draft.end() || !it->second) && below_holds(s)) {
        draft[s] = std::nullopt;
    } else {
        draft.erase(s);
    }
}

// no server listen-port names a key, no shells zsh an item of a collection, an
// item one the configuration holds through its layers, a prefix being enough;
// a key takes the line show running-config writes, whatever value follows it
static step_t compile_no(const words_t & args) {
    if (args.size() == 2) {
        const std::string module = schema_module(args[0]);
        if (collection(module) && schema_key_after(module, args[1], false).empty()) {
            const std::string word = args[1];
            return [module, word](context & ctx) {
                layer &                    draft = engine_layer(ctx, module);
                const std::string          item  = choose(word, reader(draft).names(module), module);
                std::set<std::string>      keys;
                std::vector<const layer *> layers = { &draft };
                for (const layer & l : layers_below()) {
                    layers.push_back(&l);
                }
                for (const layer * l : layers) {
                    for (const auto & kv : *l) {
                        const auto [key, name] = unstore(kv.first);
                        if (name == item && starts_with(key, module + " ")) {
                            keys.insert(kv.first);
                        }
                    }
                }
                for (const std::string & s : keys) {
                    take_back(draft, s);
                }
                return std::string();
            };
        }
    }
    const key_words kw = schema_read(args);
    return [kw](context & ctx) {
        layer &       draft = engine_layer(ctx, kw.module);
        const words_t names = reader(draft).names(kw.module);
        take_back(draft, stored(kw.key, kw.item.empty() ? "" :
                                        kw.def->moment  ? moment_among(kw.item, names) :
                                                          choose(kw.item, names, kw.module)));
        return std::string();
    };
}

static command make_no() {
    return { { NO }, true, compile_no, next_key_or_item };
}

ENGINE_COMMAND(make_no);
