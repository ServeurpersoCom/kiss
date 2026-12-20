// shared.cpp: the C++ the page shares with the server, as the page calls it:
// the engine of the CLI, the protocols an endpoint speaks, the compaction of
// a history, the conversations as a file and the output of a tool within its
// budget, the very sources of server/, compiled to WebAssembly; a call takes
// a text and answers a text, JSON unless said. The engine holds its state
// from one call to the next: the configuration that runs, what the page
// declared, and what a batch that waits asked and was answered; the rest
// holds nothing but the reader of a stream, from the call that opens it to
// the one that closes it

#include "engine/complete.h"
#include "engine/engine.h"
#include "engine/near.h"
#include "engine/parse.h"
#include "engine/run.h"
#include "engine/schema.h"
#include "host.h"
#include "lib/compaction.h"
#include "lib/json.h"
#include "lib/output.h"
#include "lib/prompts.h"
#include "lib/protocol.h"

#include <map>
#include <set>

// the prompts.json of the page, which the compaction reads its texts from
static const char PROMPTS[] = {
#embed "../src/prompts.json"
};

// what opens the line of the configuration of the site that stays out, as the
// engine opens the one of the startup-config
static const std::string SITE_SKIPS = "client.conf skips ";

// before the command that fixes what a call refuses, as the page types it
static const char * const FIX = " -> /";

std::string prompts_compaction(const std::string & name) {
    static const json_doc doc = json_read(std::string(PROMPTS, sizeof PROMPTS));
    return json_text(yyjson_obj_get(yyjson_obj_get(yyjson_doc_get_root(doc.get()), "compaction"), name.c_str()));
}

// what the last call answers, or why it failed
static std::string g_answer;

// the readers of the streams being read, each under the number that opened it
static std::map<int, std::function<std::optional<api_delta>(const std::string &)>> g_readers;
static int                                                                         g_opened = 0;

// a call answers what run makes of its text, 1, or why run threw, 0
template <typename F> static int answering(const char * text, size_t size, F && run) {
    try {
        g_answer = run(std::string(text, size));
        return 1;
    } catch (const api_error & e) {
        g_answer = e.what() + (e.fix.empty() ? "" : FIX + e.fix);
    } catch (const std::exception & e) {
        g_answer = e.what();
    }
    return 0;
}

// a request as the page writes it: its messages as a conversation holds
// them, its tools, the parameters of its model, what its endpoint lists of it
static api_request request_of(yyjson_val * v) {
    api_request r;
    r.model    = json_text(yyjson_obj_get(v, "model"));
    r.system   = json_text(yyjson_obj_get(v, "system"));
    r.messages = conversation_entries(yyjson_obj_get(v, "messages"));
    r.info     = json_write(yyjson_obj_get(v, "info"));
    size_t       i, n;
    yyjson_val * x;
    yyjson_val * value;
    yyjson_arr_foreach(yyjson_obj_get(v, "tools"), i, n, x) {
        r.tools.push_back({ json_text(yyjson_obj_get(x, "name")), json_text(yyjson_obj_get(x, "description")),
                            json_write(yyjson_obj_get(x, "input")) });
    }
    yyjson_obj_foreach(yyjson_obj_get(v, "parameters"), i, n, x, value) {
        r.parameters.emplace_back(json_text(x), json_write(value));
    }
    return r;
}

// what one event of a stream tells, as the page reads it: only what it holds
static std::string delta_json(const api_delta & delta) {
    const json_mut   doc = json_new();
    yyjson_mut_doc * d   = doc.get();
    yyjson_mut_val * o   = yyjson_mut_obj(d);
    yyjson_mut_doc_set_root(d, o);
    if (!delta.content.empty()) {
        json_put(d, o, "content", delta.content);
    }
    if (!delta.reasoning.empty()) {
        json_put(d, o, "reasoning", delta.reasoning);
    }
    if (!delta.calls.empty()) {
        yyjson_mut_val * calls = yyjson_mut_obj_add_arr(d, o, "calls");
        for (const api_call_piece & piece : delta.calls) {
            yyjson_mut_val * c = yyjson_mut_arr_add_obj(d, calls);
            yyjson_mut_obj_add_int(d, c, "index", piece.index);
            if (!piece.id.empty()) {
                json_put(d, c, "id", piece.id);
            }
            if (!piece.name.empty()) {
                json_put(d, c, "name", piece.name);
            }
            if (!piece.args.empty()) {
                json_put(d, c, "args", piece.args);
            }
        }
    }
    if (!delta.opaque.empty()) {
        yyjson_mut_obj_add_val(d, o, "opaque", json_value(d, delta.opaque));
    }
    if (delta.usage) {
        yyjson_mut_obj_add_real(d, o, "usage", *delta.usage);
    }
    if (delta.context) {
        yyjson_mut_obj_add_real(d, o, "context", *delta.context);
    }
    if (delta.cut) {
        yyjson_mut_obj_add_true(d, o, "cut");
    }
    if (delta.end) {
        yyjson_mut_obj_add_true(d, o, "end");
    }
    if (delta.error) {
        json_put(d, o, "error", *delta.error);
    }
    return json_write(d);
}

// where the answer of the last call sits, and its bytes
__attribute__((export_name("answer"))) const char * answer() {
    return g_answer.data();
}

__attribute__((export_name("answered"))) size_t answered() {
    return g_answer.size();
}

// whether the browser takes a value for a CSS property, asked of the page as
// the call runs
__attribute__((import_module("page"), import_name("css_supports"))) int css_supports(const char * property,
                                                                                     size_t       property_size,
                                                                                     const char * value,
                                                                                     size_t       value_size);

// the kinds a key of the page names, css one the engine reads as a string the
// browser checks
static const std::string CSS = "css";

static const std::map<std::string, engine_kind> KINDS = {
    { "string", ENGINE_STRING },
    { "number", ENGINE_NUMBER },
    { "enum",   ENGINE_ENUM   },
    { "secret", ENGINE_SECRET },
    { "url",    ENGINE_URL    },
    { CSS,      ENGINE_STRING }
};

// what the page declares of its own, as engine_declare takes it: its modules,
// each with its keys, and whether the page serves its items
static void declared(yyjson_val * modules) {
    size_t       i, n, j, m, k, l;
    yyjson_val * module;
    yyjson_val * key;
    yyjson_val * value;
    yyjson_arr_foreach(modules, i, n, module) {
        engine_module declared;
        declared.name = json_text(yyjson_obj_get(module, "name"));
        if (yyjson_is_true(yyjson_obj_get(module, "sourced"))) {
            declared.items = host_sourced;
        }
        declared.verified = yyjson_is_true(yyjson_obj_get(module, "verified"));
        yyjson_arr_foreach(yyjson_obj_get(module, "keys"), j, m, key) {
            const std::string kind = json_text(yyjson_obj_get(key, "kind"));
            const auto        it   = KINDS.find(kind);
            if (it == KINDS.end()) {
                throw std::runtime_error("unknown kind \"" + kind + "\"");
            }
            engine_key def(json_text(yyjson_obj_get(key, "name")), it->second);
            def.named   = yyjson_is_true(yyjson_obj_get(key, "named"));
            def.guard   = yyjson_is_true(yyjson_obj_get(key, "guard"));
            def.integer = yyjson_is_true(yyjson_obj_get(key, "integer"));
            def.of      = json_text(yyjson_obj_get(key, "of"));
            yyjson_arr_foreach(yyjson_obj_get(key, "values"), k, l, value) {
                def.values.push_back(json_text(value));
            }
            if (yyjson_val * v = yyjson_obj_get(key, "default")) {
                def.reset = json_text(v);
            }
            if (yyjson_val * v = yyjson_obj_get(key, "min")) {
                def.min = yyjson_get_num(v);
            }
            if (yyjson_val * v = yyjson_obj_get(key, "max")) {
                def.max = yyjson_get_num(v);
            }
            const std::string property = json_text(yyjson_obj_get(key, "property"));
            if (kind == CSS) {
                def.check = [property](const std::string & raw) {
                    return css_supports(property.data(), property.size(), raw.data(), raw.size()) ?
                               std::string() :
                               "\"" + raw + "\" is not a " + property;
                };
            }
            declared.keys.push_back(def);
        }
        engine_declare(declared);
    }
}

// what the attempts asked the page and it has not answered yet, each under a
// number of its own, so the answers of two batches that wait together never
// cross: a module and the configuration it is asked of, for its sources or
// for what the page finds of it before a batch applies
static std::map<int, engine_asked> g_asked;
static int                         g_asking = 0;

// the answers the sources of the page gave so far, with the configuration
// they were asked of
static engine_answers g_answers;

// what the page keeps, as it gives it with a call: its configurations by
// name, its conversations, newest first
static void given(yyjson_val * v) {
    std::map<std::string, host_kept> kept;
    std::vector<conversation>        conversations;
    size_t                           i, n;
    yyjson_val *                     key;
    yyjson_val *                     value;
    yyjson_obj_foreach(yyjson_obj_get(v, "kept"), i, n, key, value) {
        kept[json_text(key)] = { json_text(yyjson_obj_get(value, "text")),
                                 yyjson_get_num(yyjson_obj_get(value, "date")) };
    }
    yyjson_arr_foreach(yyjson_obj_get(v, "conversations"), i, n, value) {
        conversation c;
        c.id      = json_text(yyjson_obj_get(value, "id"));
        c.title   = json_text(yyjson_obj_get(value, "title"));
        c.updated = yyjson_get_num(yyjson_obj_get(value, "updated"));
        c.pinned  = yyjson_is_true(yyjson_obj_get(value, "pinned"));
        conversations.push_back(c);
    }
    host_give(kept, conversations);
}

static words_t words_of(yyjson_val * list) {
    words_t      out;
    size_t       i, n;
    yyjson_val * word;
    yyjson_arr_foreach(list, i, n, word) {
        out.push_back(json_text(word));
    }
    return out;
}

static void words_put(yyjson_mut_doc * d, yyjson_mut_val * o, const char * key, const words_t & words) {
    yyjson_mut_val * list = yyjson_mut_obj_add_arr(d, o, key);
    for (const std::string & w : words) {
        yyjson_mut_arr_add_strncpy(d, list, w.data(), w.size());
    }
}

// a configuration as the page reads it: the value in force of every key of
// every module, by stored key, a secret as it is, the items of each module,
// and the reset value of each key that has one
static void snapshot(yyjson_mut_doc * d, yyjson_mut_val * o, const engine_reader & config) {
    yyjson_mut_val * values = yyjson_mut_obj_add_obj(d, o, "values");
    yyjson_mut_val * names  = yyjson_mut_obj_add_obj(d, o, "names");
    yyjson_mut_val * resets = yyjson_mut_obj_add_obj(d, o, "resets");
    for (const engine_module & m : schema_modules()) {
        const words_t items = config.names(m.name);
        words_put(d, names, m.name.c_str(), items);
        for (const engine_key & k : m.keys) {
            const std::string key = m.name + " " + k.name;
            if (k.reset) {
                yyjson_mut_obj_add(resets, yyjson_mut_strncpy(d, key.data(), key.size()),
                                   yyjson_mut_strncpy(d, k.reset->data(), k.reset->size()));
            }
            for (const std::string & item : k.named ? items : words_t{ "" }) {
                const auto value = config.reveal(key, item);
                if (value) {
                    const std::string held = stored(key, item);
                    yyjson_mut_obj_add(values, yyjson_mut_strncpy(d, held.data(), held.size()),
                                       yyjson_mut_strncpy(d, value->data(), value->size()));
                }
            }
        }
    }
}

// what the page is asked, under a number it answers by
static void asking(yyjson_mut_doc * d, yyjson_mut_val * list, const engine_asked & asked) {
    yyjson_mut_val * one = yyjson_mut_arr_add_obj(d, list);
    yyjson_mut_obj_add_int(d, one, "id", ++g_asking);
    json_put(d, one, "module", asked.first);
    snapshot(d, one, reader(asked.second));
    g_asked[g_asking] = asked;
}

// the engine starts: what the page declares of its own, its factory
// configuration, set lines, then the configuration of the site, then the
// startup-config the page keeps; fails on
// what the factory configuration refuses, and answers each line and block of
// the two others that stays out, and why
__attribute__((export_name("engine_boot"))) int engine_boot(const char * text, size_t size) {
    return answering(text, size, [](const std::string & input) {
        const json_doc doc = json_read(input);
        yyjson_val *   v   = yyjson_doc_get_root(doc.get());
        engine_undeclare();
        declared(yyjson_obj_get(v, "modules"));
        engine_host_commands_clear();
        size_t       i, n;
        yyjson_val * c;
        yyjson_arr_foreach(yyjson_obj_get(v, "commands"), i, n, c) {
            engine_host_command(words_of(yyjson_obj_get(c, "path")), yyjson_is_true(yyjson_obj_get(c, "alone")),
                                json_text(yyjson_obj_get(c, "reserved")));
        }
        const std::string refused = engine_factory(json_text(yyjson_obj_get(v, "factory")));
        if (!refused.empty()) {
            throw std::runtime_error(refused);
        }
        given(v);
        g_answers = {};
        g_asked.clear();
        host_logged();
        words_t out;
        for (const std::string & l : engine_site(json_text(yyjson_obj_get(v, "site")))) {
            out.push_back(SITE_SKIPS + l);
        }
        engine_start("", json_text(yyjson_obj_get(v, "version")));
        for (const std::string & l : host_logged()) {
            out.push_back(l);
        }
        const json_mut   d = json_new();
        yyjson_mut_val * o = yyjson_mut_obj(d.get());
        yyjson_mut_doc_set_root(d.get(), o);
        words_put(d.get(), o, "skipped", out);
        return json_write(d.get());
    });
}

// one attempt of a batch, as engine_attempt takes it: whether it is the first
// of its batch, its lines, who sends them, admin or mcp, what the user typed,
// the conversation it runs in, what the page keeps, and what the page
// answered the attempt before: the items its sources serve, in the order they
// were asked, what its own commands said of their words, what it found of the
// modules it verifies. Answers what the batch says, the questions it asks the
// user, what it waits for of the page, the sources of a module with the
// configuration they are asked of, the commands of the page by their words,
// the modules to verify with the configuration the batch writes, then the
// modules whose keys it changed, which the page applies, and what the page is
// to store of it
__attribute__((export_name("engine_attempt"))) int engine_attempt_call(const char * text, size_t size) {
    return answering(text, size, [](const std::string & input) {
        const json_doc doc = json_read(input);
        yyjson_val *   v   = yyjson_doc_get_root(doc.get());
        given(v);
        // a batch starts on no answer of the sources and on nothing verified:
        // what the network answered another batch may no longer hold
        if (yyjson_is_true(yyjson_obj_get(v, "first"))) {
            g_answers.groups.clear();
            g_answers.verified.clear();
        }
        engine_typed typed;
        size_t       i, n, j, m;
        yyjson_val * key;
        yyjson_val * value;
        yyjson_val * x;
        yyjson_obj_foreach(yyjson_obj_get(v, "typed"), i, n, key, value) {
            typed[json_text(key)] = json_text(value);
        }
        // what the sources answered, each by the number it was asked under
        yyjson_arr_foreach(yyjson_obj_get(v, "answers"), i, n, value) {
            const auto asked = g_asked.find((int) yyjson_get_int(yyjson_obj_get(value, "id")));
            if (asked == g_asked.end()) {
                continue;
            }
            std::vector<engine_group> groups;
            yyjson_arr_foreach(yyjson_obj_get(value, "groups"), j, m, x) {
                engine_group g;
                g.group = json_text(yyjson_obj_get(x, "group"));
                g.error = json_text(yyjson_obj_get(x, "error"));
                size_t       k, l;
                yyjson_val * name;
                yyjson_arr_foreach(yyjson_obj_get(x, "names"), k, l, name) {
                    g.names.push_back(json_text(name));
                }
                groups.push_back(g);
            }
            g_answers.groups[asked->second] = groups;
            g_asked.erase(asked);
        }
        const engine_role role = json_text(yyjson_obj_get(v, "role")) == "mcp" ? ENGINE_MCP : ENGINE_ADMIN;
        g_answers.hosted.clear();
        yyjson_arr_foreach(yyjson_obj_get(v, "hosted"), i, n, value) {
            g_answers.hosted[words_of(yyjson_obj_get(value, "words"))] = {
                yyjson_is_true(yyjson_obj_get(value, "ok")), json_text(yyjson_obj_get(value, "text")),
                yyjson_is_true(yyjson_obj_get(value, "misses"))
            };
        }
        yyjson_arr_foreach(yyjson_obj_get(v, "verified"), i, n, value) {
            const auto asked = g_asked.find((int) yyjson_get_int(yyjson_obj_get(value, "id")));
            if (asked != g_asked.end()) {
                g_answers.verified[asked->second.first] = { asked->second.second,
                                                            json_text(yyjson_obj_get(value, "text")) };
                g_asked.erase(asked);
            }
        }
        engine_wants        wants;
        const layer         before = engine_running();
        const engine_result r      = engine_attempt(json_text(yyjson_obj_get(v, "lines")), role, typed,
                                                    json_text(yyjson_obj_get(v, "conversation")), {}, g_answers, wants);
        const host_taken    taken  = host_take();
        const json_mut      out    = json_new();
        yyjson_mut_doc *    d      = out.get();
        yyjson_mut_val *    o      = yyjson_mut_obj(d);
        yyjson_mut_doc_set_root(d, o);
        yyjson_mut_obj_add_bool(d, o, "ok", r.ok);
        json_put(d, o, "text", r.text);
        yyjson_mut_obj_add_bool(d, o, "compact", r.compact);
        yyjson_mut_val * wanted = yyjson_mut_obj_add_arr(d, o, "wants");
        for (const engine_asked & asked : wants.sources) {
            asking(d, wanted, asked);
        }
        yyjson_mut_val * calls = yyjson_mut_obj_add_arr(d, o, "calls");
        for (const words_t & words : wants.commands) {
            yyjson_mut_val * call = yyjson_mut_arr_add_arr(d, calls);
            for (const std::string & w : words) {
                yyjson_mut_arr_add_strncpy(d, call, w.data(), w.size());
            }
        }
        yyjson_mut_val * tried = yyjson_mut_obj_add_arr(d, o, "verifies");
        for (const auto & asked : wants.verifies) {
            asking(d, tried, asked);
        }
        std::set<std::string> modules;
        for (const std::string & s : changed(before, engine_running())) {
            modules.insert(module_of(s));
        }
        words_put(d, o, "changed", words_t(modules.begin(), modules.end()));
        yyjson_mut_val * asks = yyjson_mut_obj_add_arr(d, o, "asks");
        for (const engine_ask & a : r.asks) {
            yyjson_mut_val * ask = yyjson_mut_arr_add_obj(d, asks);
            json_put(d, ask, "key", a.key);
            json_put(d, ask, "to", a.to);
            yyjson_mut_obj_add_bool(d, ask, "yes", a.yes);
            words_put(d, ask, "along", a.along);
            json_put(d, ask, "question", a.question);
        }
        yyjson_mut_val * written = yyjson_mut_obj_add_obj(d, o, "written");
        for (const auto & w : taken.written) {
            yyjson_mut_obj_add(written, yyjson_mut_strncpy(d, w.first.data(), w.first.size()),
                               yyjson_mut_strncpy(d, w.second.data(), w.second.size()));
        }
        words_put(d, o, "erased", taken.erased);
        words_put(d, o, "forgotten", taken.forgotten);
        return json_write(d);
    });
}

// the running configuration as the page reads it between two batches: every
// key of every module with the value in force, a secret as it is, the page
// holding its own in clear anyway, a key of a collection by item, and the
// items of each module, a key no layer gives a value left out, and the reset
// value of each key that has one, which an item not set yet reads
__attribute__((export_name("engine_values"))) int engine_values(const char * text, size_t size) {
    return answering(text, size, [](const std::string &) {
        const json_mut   out = json_new();
        yyjson_mut_doc * d   = out.get();
        yyjson_mut_val * o   = yyjson_mut_obj(d);
        yyjson_mut_doc_set_root(d, o);
        snapshot(d, o, reader(engine_running()));
        return json_write(d);
    });
}

// every key the engine reads, those the page declared among them, as the page
// reads its own declarations: its module, its name, its kind, a css key
// reading as the string it is kept as, and what bounds its value
__attribute__((export_name("engine_keys"))) int engine_keys(const char * text, size_t size) {
    return answering(text, size, [](const std::string &) {
        const json_mut   out  = json_new();
        yyjson_mut_doc * d    = out.get();
        yyjson_mut_val * list = yyjson_mut_arr(d);
        yyjson_mut_doc_set_root(d, list);
        for (const engine_module & m : schema_modules()) {
            for (const engine_key & k : m.keys) {
                yyjson_mut_val * key = yyjson_mut_arr_add_obj(d, list);
                json_put(d, key, "module", m.name);
                json_put(d, key, "name", k.name);
                for (const auto & [name, kind] : KINDS) {
                    if (kind == k.kind && name != CSS) {
                        json_put(d, key, "kind", name);
                    }
                }
                yyjson_mut_obj_add_bool(d, key, "named", k.named);
                words_put(d, key, "values", k.values);
                if (k.reset) {
                    json_put(d, key, "default", *k.reset);
                }
                if (k.min) {
                    yyjson_mut_obj_add_real(d, key, "min", *k.min);
                }
                if (k.max) {
                    yyjson_mut_obj_add_real(d, key, "max", *k.max);
                }
            }
        }
        return json_write(d);
    });
}

// the lines that set a configuration as it runs, over the factory
// configuration, those of the site among them, its secrets as they are: the
// running-config, the startup-config or a save by its name, what the page
// offers as a file
__attribute__((export_name("engine_lines"))) int engine_lines(const char * text, size_t size) {
    return answering(text, size, [](const std::string & name) {
        const layer l = name == RUNNING_CONFIG ? engine_running() :
                        name == STARTUP_CONFIG ? startup_layer() :
                                                 saved_layer(name);
        return join(layer_lines(over_factory(l), true), "\n");
    });
}

// the lines of a model as the page keeps them, the value of every secret they
// write removed
__attribute__((export_name("engine_redact"))) int engine_redact_call(const char * text, size_t size) {
    return answering(text, size, [](const std::string & input) { return engine_redact(input); });
}

// the words that may complete a line being typed, from the items the page
// knows its modules serve, by module
__attribute__((export_name("engine_complete"))) int engine_complete_call(const char * text, size_t size) {
    return answering(text, size, [](const std::string & input) {
        const json_doc doc = json_read(input);
        yyjson_val *   v   = yyjson_doc_get_root(doc.get());
        engine_known   known;
        engine_known   hosted;
        size_t         i, n;
        yyjson_val *   key;
        yyjson_val *   value;
        yyjson_obj_foreach(yyjson_obj_get(v, "known"), i, n, key, value) {
            known[json_text(key)] = words_of(value);
        }
        yyjson_obj_foreach(yyjson_obj_get(v, "hosted"), i, n, key, value) {
            hosted[json_text(key)] = words_of(value);
        }
        const json_mut   out = json_new();
        yyjson_mut_val * o   = yyjson_mut_obj(out.get());
        yyjson_mut_doc_set_root(out.get(), o);
        words_put(out.get(), o, "words", engine_complete(json_text(yyjson_obj_get(v, "text")), known, hosted));
        return json_write(out.get());
    });
}

// a text as a tool returns it within a budget of bytes, as the server cuts
// the output of its own
__attribute__((export_name("bounded"))) int bounded(int budget, const char * text, size_t size) {
    return answering(text, size,
                     [budget](const std::string & whole) { return output_bounded(whole, (size_t) budget); });
}

// a file of conversations read as the server reads one, whole or refused with
// where it goes wrong: every conversation once, each a tree
__attribute__((export_name("conversations"))) int conversations(const char * text, size_t size) {
    return answering(text, size, [](const std::string & file) {
        conversation_parse(file);
        return std::string();
    });
}

// what a batch asked the page and will never be answered, by the numbers it
// was asked under: a batch stopped while the network answered
__attribute__((export_name("engine_forget"))) int engine_forget(const char * text, size_t size) {
    return answering(text, size, [](const std::string & input) {
        const json_doc doc = json_read(input);
        size_t         i, n;
        yyjson_val *   id;
        yyjson_arr_foreach(yyjson_doc_get_root(doc.get()), i, n, id) {
            g_asked.erase((int) yyjson_get_int(id));
        }
        return std::string();
    });
}

// the line completed as far as the words that may follow it agree
__attribute__((export_name("engine_extend"))) int engine_extend(const char * text, size_t size) {
    return answering(text, size, [](const std::string & input) {
        const json_doc doc = json_read(input);
        yyjson_val *   v   = yyjson_doc_get_root(doc.get());
        return extend_line(json_text(yyjson_obj_get(v, "text")), words_of(yyjson_obj_get(v, "found")));
    });
}

// the word a typed word names among those given, a start of it being enough,
// or why it names none
__attribute__((export_name("engine_choose"))) int engine_choose(const char * text, size_t size) {
    return answering(text, size, [](const std::string & input) {
        const json_doc doc = json_read(input);
        yyjson_val *   v   = yyjson_doc_get_root(doc.get());
        return choose(json_text(yyjson_obj_get(v, "word")), words_of(yyjson_obj_get(v, "words")),
                      json_text(yyjson_obj_get(v, "what")));
    });
}

// the path of the command a line spells, each word a start of its own being
// enough, none when it spells none
__attribute__((export_name("engine_path"))) int engine_path(const char * text, size_t size) {
    return answering(text, size, [](const std::string & line) {
        const json_mut   out  = json_new();
        yyjson_mut_val * path = yyjson_mut_arr(out.get());
        yyjson_mut_doc_set_root(out.get(), path);
        try {
            for (const std::string & word : resolve(tokenize(line)).first->path) {
                yyjson_mut_arr_add_strncpy(out.get(), path, word.data(), word.size());
            }
        } catch (...) {
            // a line that spells no command, or stops short of one, has no path
        }
        return json_write(out.get());
    });
}

// what the shared code names: every protocol, the first the one an endpoint
// speaks unless set, and the keys of a model the compaction reads
__attribute__((export_name("names"))) int names(const char * text, size_t size) {
    return answering(text, size, [](const std::string &) {
        const json_mut   doc  = json_new();
        yyjson_mut_doc * d    = doc.get();
        yyjson_mut_val * root = yyjson_mut_obj(d);
        yyjson_mut_doc_set_root(d, root);
        yyjson_mut_val * protocols = yyjson_mut_obj_add_arr(d, root, "protocols");
        for (const protocol * p : api_protocols()) {
            yyjson_mut_val * o = yyjson_mut_arr_add_obj(d, protocols);
            yyjson_mut_obj_add_str(d, o, "name", p->name);
            yyjson_mut_obj_add_str(d, o, "path", p->path);
            yyjson_mut_obj_add_str(d, o, "models", p->models);
            yyjson_mut_obj_add_bool(d, o, "described", p->described);
            yyjson_mut_obj_add_str(d, o, "key", p->key);
            yyjson_mut_obj_add_str(d, o, "last", p->last);
        }
        yyjson_mut_val * compaction = yyjson_mut_obj_add_obj(d, root, "compaction");
        yyjson_mut_obj_add_str(d, compaction, "trigger", COMPACTION_TRIGGER);
        yyjson_mut_obj_add_str(d, compaction, "preserve", COMPACTION_PRESERVE);
        return json_write(d);
    });
}

// the headers of a request, {"protocol", "headers"}: those of the endpoint
// with those of its protocol, and those a browser adds unless named
__attribute__((export_name("headers"))) int headers(const char * text, size_t size) {
    return answering(text, size, [](const std::string & asked) {
        const json_doc   in   = json_read(asked);
        yyjson_val *     root = yyjson_doc_get_root(in.get());
        const protocol * p    = api_protocol(json_text(yyjson_obj_get(root, "protocol")));
        api_headers      h;
        size_t           i, n;
        yyjson_val *     name;
        yyjson_val *     value;
        yyjson_obj_foreach(yyjson_obj_get(root, "headers"), i, n, name, value) {
            h.emplace(json_text(name), json_text(value));
        }
        p->headers(h);
        for (const auto & added : p->browser) {
            if (!h.count(added.first)) {
                h.emplace(added.first, added.second);
            }
        }
        const json_mut   doc = json_new();
        yyjson_mut_val * out = yyjson_mut_obj(doc.get());
        yyjson_mut_doc_set_root(doc.get(), out);
        for (const auto & header : h) {
            yyjson_mut_obj_add(out, yyjson_mut_strncpy(doc.get(), header.first.data(), header.first.size()),
                               yyjson_mut_strncpy(doc.get(), header.second.data(), header.second.size()));
        }
        return json_write(doc);
    });
}

// the body of a request, {"protocol", "request"}
__attribute__((export_name("body"))) int body(const char * text, size_t size) {
    return answering(text, size, [](const std::string & asked) {
        const json_doc in   = json_read(asked);
        yyjson_val *   root = yyjson_doc_get_root(in.get());
        return api_protocol(json_text(yyjson_obj_get(root, "protocol")))
            ->body(request_of(yyjson_obj_get(root, "request")));
    });
}

// a reader of the stream of a protocol, by its name: the number it reads
// under until closed
__attribute__((export_name("reader_open"))) int reader_open(const char * text, size_t size) {
    g_readers[++g_opened] = api_protocol(std::string(text, size))->reader();
    return g_opened;
}

// what the data of an event adds, a delta, nothing for an event that adds
// none
__attribute__((export_name("reader_read"))) int reader_read(int reader, const char * text, size_t size) {
    return answering(text, size, [reader](const std::string & data) {
        const std::optional<api_delta> delta = g_readers.at(reader)(data);
        return delta ? delta_json(*delta) : std::string();
    });
}

__attribute__((export_name("reader_close"))) void reader_close(int reader) {
    g_readers.erase(reader);
}

// the history as the model reads it, from its messages
__attribute__((export_name("compacted"))) int compacted(const char * text, size_t size) {
    return answering(text, size, [](const std::string & asked) {
        const json_doc in  = json_read(asked);
        const json_mut doc = json_new();
        yyjson_mut_doc_set_root(
            doc.get(), conversation_messages_val(
                           doc.get(), compaction_compacted(conversation_entries(yyjson_doc_get_root(in.get())))));
        return json_write(doc);
    });
}

// the summary a history asks for, {"messages", "preserve"}: the messages that
// ask it and the steps it keeps, null when it folds none
__attribute__((export_name("folding"))) int folding(const char * text, size_t size) {
    return answering(text, size, [](const std::string & asked) {
        const json_doc in   = json_read(asked);
        yyjson_val *   root = yyjson_doc_get_root(in.get());
        const auto     fold = compaction_folding(conversation_entries(yyjson_obj_get(root, "messages")),
                                                 (int) yyjson_get_num(yyjson_obj_get(root, "preserve")));
        if (!fold) {
            return std::string("null");
        }
        const json_mut   doc = json_new();
        yyjson_mut_val * out = yyjson_mut_obj(doc.get());
        yyjson_mut_doc_set_root(doc.get(), out);
        yyjson_mut_obj_add_val(doc.get(), out, "messages", conversation_messages_val(doc.get(), fold->messages));
        yyjson_mut_obj_add_int(doc.get(), out, "kept", fold->kept);
        return json_write(doc);
    });
}
