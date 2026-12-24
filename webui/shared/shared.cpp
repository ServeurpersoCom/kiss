// shared.cpp: the C++ the page shares with the server, as the page calls it:
// the engine of the CLI, the conversations and the turns of the agent that
// answers in them, the very sources of core/, compiled to WebAssembly; a
// call takes a text and answers a text, JSON unless said. Nothing here
// reaches a network, a clock or a store: the page gives the moment and the
// chance with a call, and does itself the one thing each turn awaits, a
// request sent, a pause, the conversations stored, its own tool run, handing
// back what came of it. The state held from one call to the next is that of
// the server: the configuration that runs, the conversations, their turns,
// and what a batch that waits asked and was answered

#include "engine/complete.h"
#include "engine/engine.h"
#include "engine/keychain.h"
#include "engine/near.h"
#include "engine/parse.h"
#include "engine/run.h"
#include "engine/schema.h"
#include "host.h"
#include "lib/actions.h"
#include "lib/doors.h"
#include "lib/json.h"
#include "lib/library.h"
#include "lib/listing.h"
#include "lib/prompts-page.h"
#include "lib/protocol.h"
#include "lib/turns.h"

#include <algorithm>
#include <map>
#include <set>

// the prompts.json of the page, which the texts a model reads of it come from
static const char PROMPTS[] = {
#embed "../src/prompts.json"
};

// what opens the line of the configuration of the site that stays out, as the
// engine opens the one of the startup-config
static const std::string SITE_SKIPS = "client.conf skips ";

// before the command that fixes what a call refuses, as the page types it
static const char * const FIX = " -> /";

std::string prompts_page_json() {
    return std::string(PROMPTS, sizeof PROMPTS);
}

// what the last call answers, or why it failed
static std::string g_answer;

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

// the source of what the core of the page does, in the log
static const char * const PAGE_SOURCE = "local";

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

static words_t words_of(yyjson_val * list) {
    words_t      out;
    size_t       i, n;
    yyjson_val * word;
    yyjson_arr_foreach(list, i, n, word) {
        out.push_back(json_text(word));
    }
    return out;
}

// what the page declares of its own, as engine_declare takes it: its modules,
// each with its keys, and the items it holds
static void declared(yyjson_val * modules) {
    size_t       i, n, j, m, k, l;
    yyjson_val * module;
    yyjson_val * key;
    yyjson_val * value;
    yyjson_arr_foreach(modules, i, n, module) {
        engine_module declared;
        declared.name       = json_text(yyjson_obj_get(module, "name"));
        const words_t names = words_of(yyjson_obj_get(module, "items"));
        if (!names.empty()) {
            declared.known = [names](const engine_reader &) {
                return std::vector<engine_group>{
                    { "", names, "" }
                };
            };
        }
        declared.help     = json_text(yyjson_obj_get(module, "help"));
        declared.more     = json_text(yyjson_obj_get(module, "more"));
        declared.example  = json_text(yyjson_obj_get(module, "example"));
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
            def.help    = json_text(yyjson_obj_get(key, "help"));
            def.takes   = json_text(yyjson_obj_get(key, "takes"));
            def.item    = json_text(yyjson_obj_get(key, "item"));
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
// name
static void given(yyjson_val * v) {
    std::map<std::string, host_kept> kept;
    size_t                           i, n;
    yyjson_val *                     key;
    yyjson_val *                     value;
    yyjson_obj_foreach(yyjson_obj_get(v, "kept"), i, n, key, value) {
        kept[json_text(key)] = { json_text(yyjson_obj_get(value, "text")),
                                 yyjson_get_num(yyjson_obj_get(value, "date")) };
    }
    host_give(kept);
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
            const std::string key = key_of(m.name, k.name);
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
    json_put(d, one, "module", asked.module);
    json_put(d, one, "server", asked.server);
    snapshot(d, one, reader(asked.at));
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
                                json_text(yyjson_obj_get(c, "reserved")), json_text(yyjson_obj_get(c, "usage")),
                                json_text(yyjson_obj_get(c, "help")), json_text(yyjson_obj_get(c, "more")),
                                json_text(yyjson_obj_get(c, "example")));
        }
        const std::string refused = engine_factory(json_text(yyjson_obj_get(v, "factory")));
        if (!refused.empty()) {
            throw std::runtime_error(refused);
        }
        given(v);
        g_answers = {};
        g_asked.clear();
        words_t out;
        for (const std::string & l : engine_site(json_text(yyjson_obj_get(v, "site")))) {
            out.push_back(SITE_SKIPS + l);
        }
        for (const std::string & l : engine_start("", json_text(yyjson_obj_get(v, "version")))) {
            out.push_back(std::string(STARTUP_CONFIG) + " skips " + l);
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
            g_answers.hosted[words_of(yyjson_obj_get(value, "words"))] = { yyjson_is_true(yyjson_obj_get(value, "ok")),
                                                                           json_text(yyjson_obj_get(value, "text")) };
        }
        yyjson_arr_foreach(yyjson_obj_get(v, "verified"), i, n, value) {
            const auto asked = g_asked.find((int) yyjson_get_int(yyjson_obj_get(value, "id")));
            if (asked != g_asked.end()) {
                g_answers.verified[asked->second.module] = { asked->second.at,
                                                             json_text(yyjson_obj_get(value, "text")) };
                g_asked.erase(asked);
            }
        }
        engine_wants        wants;
        const layer         before       = engine_running();
        const std::string   conversation = json_text(yyjson_obj_get(v, "conversation"));
        const log_scope     scope(conversation.empty() ?
                                      log_context{
                                          { PAGE_SOURCE, 0 }
        } :
                                      turns_actor(conversation));
        const engine_result r =
            engine_attempt(json_text(yyjson_obj_get(v, "lines")), role, typed, conversation, {}, g_answers, wants);
        const host_taken taken = host_take();
        const json_mut   out   = json_new();
        yyjson_mut_doc * d     = out.get();
        yyjson_mut_val * o     = yyjson_mut_obj(d);
        yyjson_mut_doc_set_root(d, o);
        yyjson_mut_obj_add_bool(d, o, "ok", r.ok);
        json_put(d, o, "text", r.text);
        yyjson_mut_obj_add_bool(d, o, "compact", r.compact);
        yyjson_mut_obj_add_bool(d, o, "saved", r.saved);
        yyjson_mut_obj_add_bool(d, o, "unchanged", r.unchanged);
        yyjson_mut_obj_add_uint(d, o, "line", r.line);
        words_put(d, o, "why", r.why);
        words_put(d, o, "forgot", r.forgot);
        yyjson_mut_val * sends = yyjson_mut_obj_add_arr(d, o, "sends");
        for (const engine_message & m : r.sends) {
            yyjson_mut_val * one = yyjson_mut_arr_add_obj(d, sends);
            json_put(d, one, "to", m.to);
            json_put(d, one, "source", m.source);
            yyjson_mut_obj_add_bool(d, one, "copy", m.copy);
            json_put(d, one, "model", m.model);
            json_put(d, one, "text", m.text);
            json_put(d, one, "from", m.from);
            yyjson_mut_obj_add_uint(d, one, "hops", m.hops);
        }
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
            asking(d, tried, { asked.first, "", asked.second });
            yyjson_mut_obj_add_bool(d, yyjson_mut_arr_get_last(tried), "drafted", engine_asks_draft(role));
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
            yyjson_mut_obj_add_str(d, ask, "kind", ENGINE_ASK_KINDS[a.kind]);
            words_put(d, ask, "along", a.along);
            json_put(d, ask, "question", a.question);
            json_put(d, ask, "absent", a.absent);
            json_put(d, ask, "refused", a.refused);
            words_put(d, ask, "shows", a.shows);
        }
        yyjson_mut_val * written = yyjson_mut_obj_add_obj(d, o, "written");
        for (const auto & w : taken.written) {
            yyjson_mut_obj_add(written, yyjson_mut_strncpy(d, w.first.data(), w.first.size()),
                               yyjson_mut_strncpy(d, w.second.data(), w.second.size()));
        }
        words_put(d, o, "erased", taken.erased);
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

// the words that may complete a line being typed
__attribute__((export_name("engine_complete"))) int engine_complete_call(const char * text, size_t size) {
    return answering(text, size, [](const std::string & input) {
        const json_doc doc = json_read(input);
        yyjson_val *   v   = yyjson_doc_get_root(doc.get());
        engine_known   hosted;
        size_t         i, n;
        yyjson_val *   key;
        yyjson_val *   value;
        yyjson_obj_foreach(yyjson_obj_get(v, "hosted"), i, n, key, value) {
            hosted[json_text(key)] = words_of(value);
        }
        const json_mut   out = json_new();
        yyjson_mut_val * o   = yyjson_mut_obj(out.get());
        yyjson_mut_doc_set_root(out.get(), o);
        words_put(out.get(), o, "words",
                  engine_complete(json_text(yyjson_obj_get(v, "text")), hosted,
                                  json_text(yyjson_obj_get(v, "conversation"))));
        return json_write(out.get());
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

// the one tool of the page, its CLI: the page runs its lines itself, so it
// holds nothing to run here
static std::vector<tool> page_tools(const engine_reader &) {
    tool t;
    t.suffix      = TOOL_CONFIG;
    t.description = prompts_page_description(false);
    t.input       = prompts_page_input();
    return { t };
}

SERVER_TOOLS(page_tools);

// a server the page asks outside any turn, as the sources of its modules ask
// it: an endpoint for its models, or an MCP server for its tools or for a
// request read as it is
struct asked_t {
    bool         lists = false;
    models_asked models;
    mcp_asked    mcp;
};

static std::map<int, asked_t> g_servers;
static int                    g_served = 0;

// what the page does for the core, each under a number of its own it hands
// back what came of it by: the one thing a turn awaits, with the number the
// turn awaits it by, or the exchange a server asked outside any turn awaits
struct doing_t {
    std::shared_ptr<turn> t;
    uint64_t              n      = 0;
    int                   server = 0;
};

static std::map<int, doing_t> g_doing;
static int                    g_did = 0;

// the number of what the page does for a turn now, the same while the turn
// awaits the same thing
static int doing_of(const std::shared_ptr<turn> & t) {
    for (const auto & [number, d] : g_doing) {
        if (d.t == t && d.n == t->awaited) {
            return number;
        }
    }
    g_doing[++g_did] = { t, t->awaited, 0 };
    return g_did;
}

// what the page does under a number, nothing once it handed back what came
// of it
static doing_t done_of(int number, bool over) {
    const auto it = g_doing.find(number);
    if (it == g_doing.end()) {
        return {};
    }
    const doing_t d = it->second;
    if (over) {
        g_doing.erase(it);
    }
    return d;
}

// a request as the page sends it: its method, its url, its headers, those a
// browser adds to the ones of a protocol unless named among them, its body,
// and the seconds its server is given to answer
static void request_put(yyjson_mut_doc * d, yyjson_mut_val * o, const remote_request & sent, const protocol * speaks) {
    api_headers h = sent.headers;
    for (const auto & added : speaks ? speaks->browser : api_named{}) {
        if (!h.count(added.first)) {
            h.emplace(added.first, added.second);
        }
    }
    yyjson_mut_val * r = yyjson_mut_obj_add_obj(d, o, "request");
    json_put(d, r, "method", sent.method);
    json_put(d, r, "url", sent.url);
    yyjson_mut_val * headers = yyjson_mut_obj_add_obj(d, r, "headers");
    for (const auto & header : h) {
        yyjson_mut_obj_add(headers, yyjson_mut_strncpy(d, header.first.data(), header.first.size()),
                           yyjson_mut_strncpy(d, header.second.data(), header.second.size()));
    }
    json_put(d, r, "body", sent.body);
    yyjson_mut_obj_add_real(d, r, "timeout", sent.timeout);
}

// the head of an answer as the page hands it: its status, what that status
// says, its headers
static api_headers headers_of(yyjson_val * head) {
    api_headers  h;
    size_t       i, n;
    yyjson_val * name;
    yyjson_val * value;
    yyjson_obj_foreach(yyjson_obj_get(head, "headers"), i, n, name, value) {
        h.emplace(json_text(name), json_text(value));
    }
    return h;
}

static std::string truth(bool b) {
    return b ? "true" : "false";
}

// the conversations the browser kept, each as the file of one, handed to the
// library as the page opens; answers those that do not read, and why
__attribute__((export_name("library_open"))) int library_open(const char * text, size_t size) {
    return answering(text, size, [](const std::string & input) {
        const json_doc            doc = json_read(input);
        std::vector<conversation> found;
        words_t                   skipped;
        size_t                    i, n;
        yyjson_val *              file;
        yyjson_arr_foreach(yyjson_doc_get_root(doc.get()), i, n, file) {
            try {
                std::vector<conversation> held = conversation_parse(json_text(file));
                if (held.size() != 1) {
                    throw std::runtime_error("file.conversations: not one conversation");
                }
                found.push_back(std::move(held[0]));
            } catch (const std::runtime_error & e) {
                skipped.push_back(e.what());
            }
        }
        library_load(std::move(found));
        const json_mut   out = json_new();
        yyjson_mut_val * o   = yyjson_mut_obj(out.get());
        yyjson_mut_doc_set_root(out.get(), o);
        words_put(out.get(), o, "skipped", skipped);
        return json_write(out.get());
    });
}

// what another tab of the browser stored since the page read it: the
// conversations it changed, each as the file of one, and those it erased,
// which the library takes as they stand; answers those that do not read, and
// why, those whose turn goes on, and those that hold more than the other tab
// stored, which the page stores again
__attribute__((export_name("taken"))) int taken(double now, const char * text, size_t size) {
    return answering(text, size, [=](const std::string & input) {
        const json_doc            doc = json_read(input);
        std::vector<conversation> found;
        words_t                   gone, skipped;
        size_t                    i, n;
        yyjson_val *              v;
        yyjson_arr_foreach(yyjson_obj_get(yyjson_doc_get_root(doc.get()), "files"), i, n, v) {
            try {
                std::vector<conversation> held = conversation_parse(json_text(v));
                if (held.size() != 1) {
                    throw std::runtime_error("file.conversations: not one conversation");
                }
                found.push_back(std::move(held[0]));
            } catch (const std::runtime_error & e) {
                skipped.push_back(e.what());
            }
        }
        yyjson_arr_foreach(yyjson_obj_get(yyjson_doc_get_root(doc.get()), "gone"), i, n, v) {
            gone.push_back(json_text(v));
        }
        const library_took took = actions_taken(std::move(found), gone, now);
        const json_mut     out  = json_new();
        yyjson_mut_val *   o    = yyjson_mut_obj(out.get());
        yyjson_mut_doc_set_root(out.get(), o);
        words_put(out.get(), o, "skipped", skipped);
        words_put(out.get(), o, "going", took.going);
        words_put(out.get(), o, "owed", took.owed);
        return json_write(out.get());
    });
}

// the page asks what changed after each thing it does: nothing waits to be told
void library_changed() {}

// what the page holds of the conversations, as a page that follows a server
static library_follower g_page;

// the events the page applies, one JSON object per line, as the stream of a
// server gives them: every conversation when it starts over, then what
// changed since it last asked, nothing when nothing did
__attribute__((export_name("follow"))) int follow(int over, double now) {
    return answering(nullptr, 0, [=](const std::string &) {
        if (over) {
            g_page = {};
        }
        return library_follow(g_page, now);
    });
}

// an action of the user, {"name", "body"}, as lib/actions runs it at the
// moment and with the seed the page gives; answers what it answers, and the
// modules whose keys it changed, a call turned on for good
__attribute__((export_name("act"))) int act(double now, uint64_t seed, const char * text, size_t size) {
    return answering(text, size, [=](const std::string & input) {
        const json_doc    doc     = json_read(input);
        yyjson_val *      v       = yyjson_doc_get_root(doc.get());
        const layer       before  = engine_running();
        static uint64_t   request = 0;
        const log_scope   scope({
            { PAGE_SOURCE, ++request }
        });
        const action_done done =
            actions_run(json_text(yyjson_obj_get(v, "name")), json_write(yyjson_obj_get(v, "body")), now, seed);
        std::set<std::string> modules;
        for (const std::string & s : changed(before, engine_running())) {
            modules.insert(module_of(s));
        }
        const json_mut   out = json_new();
        yyjson_mut_val * o   = yyjson_mut_obj(out.get());
        yyjson_mut_doc_set_root(out.get(), o);
        yyjson_mut_obj_add_int(out.get(), o, "status", done.status);
        json_put(out.get(), o, "why", done.why);
        json_put(out.get(), o, "created", done.created);
        words_put(out.get(), o, "changed", words_t(modules.begin(), modules.end()));
        return json_write(out.get());
    });
}

// what each turn awaits of the page, by its conversation: send, the request
// it awaits the answer of; pause, the seconds it waits; keep, the
// conversations stored; run, the config tool of the page with its arguments,
// the line of the user when it runs alone; each under the number the page hands
// back what came of it by; wait, the answer of the user, which an action
// brings; leave, nothing more, the turn done
__attribute__((export_name("turns"))) int turns_call(double now, const char * text, size_t size) {
    return answering(text, size, [=](const std::string &) {
        const json_mut   out  = json_new();
        yyjson_mut_doc * d    = out.get();
        yyjson_mut_val * list = yyjson_mut_arr(d);
        yyjson_mut_doc_set_root(d, list);
        for (const std::shared_ptr<turn> & t : turns_all()) {
            yyjson_mut_val * o    = yyjson_mut_arr_add_obj(d, list);
            const char *     does = "wait";
            json_put(d, o, "id", t->id);
            switch (t->state) {
                case TURN_LISTING:
                case TURN_CALLING:
                    does = "send";
                    request_put(d, o, turn_sent(*t, now), nullptr);
                    break;
                case TURN_PICKING:
                case TURN_STREAMING:
                    does = "send";
                    request_put(d, o, turn_sent(*t, now), t->set.e.speaks);
                    break;
                case TURN_PAUSING:
                    does = "pause";
                    yyjson_mut_obj_add_real(d, o, "seconds", t->pause);
                    break;
                case TURN_KEEPING:
                    does = "keep";
                    break;
                case TURN_RUNNING:
                    does = "run";
                    json_put(d, o, "args", t->tool.args);
                    yyjson_mut_obj_add_bool(d, o, "line", t->lining);
                    break;
                case TURN_DONE:
                    does = "leave";
                    break;
                default:
                    break;
            }
            yyjson_mut_obj_add_str(d, o, "does", does);
            if (t->state != TURN_DONE && std::string(does) != "wait") {
                yyjson_mut_obj_add_int(d, o, "doing", doing_of(t));
            }
        }
        return json_write(d);
    });
}

// the conversations a batch erased, ["id"], go as lib/actions lets them go
__attribute__((export_name("erased"))) int erased(double now, const char * text, size_t size) {
    return answering(text, size, [=](const std::string & input) {
        const json_doc doc = json_read(input);
        words_t        ids;
        size_t         i, n;
        yyjson_val *   id;
        yyjson_arr_foreach(yyjson_doc_get_root(doc.get()), i, n, id) {
            ids.push_back(json_text(id));
        }
        actions_erased(ids, now);
        return std::string();
    });
}

// a message a batch sends, as engine_attempt gives it, enters its conversation
// as lib/actions has it; whether it did, and the line that tells it
__attribute__((export_name("sent"))) int sent(double now, uint64_t seed, const char * text, size_t size) {
    return answering(text, size, [=](const std::string & input) {
        const json_doc doc = json_read(input);
        yyjson_val *   v   = yyjson_doc_get_root(doc.get());
        engine_message m;
        m.to                   = json_text(yyjson_obj_get(v, "to"));
        m.source               = json_text(yyjson_obj_get(v, "source"));
        m.copy                 = yyjson_is_true(yyjson_obj_get(v, "copy"));
        m.model                = json_text(yyjson_obj_get(v, "model"));
        m.text                 = json_text(yyjson_obj_get(v, "text"));
        m.from                 = json_text(yyjson_obj_get(v, "from"));
        m.hops                 = (size_t) yyjson_get_num(yyjson_obj_get(v, "hops"));
        const engine_told told = actions_sent(m, now, seed);
        const json_mut    out  = json_new();
        yyjson_mut_val *  o    = yyjson_mut_obj(out.get());
        yyjson_mut_doc_set_root(out.get(), o);
        yyjson_mut_obj_add_bool(out.get(), o, "ok", told.first);
        json_put(out.get(), o, "text", told.second);
        return json_write(out.get());
    });
}

// the page does nothing more for the turn of a conversation, which is done
__attribute__((export_name("leave"))) int leave(const char * text, size_t size) {
    return answering(text, size, [](const std::string & id) {
        turns_leave(id);
        return std::string();
    });
}

// a server asked outside any turn as it stands: the exchange it awaits, under
// the number the page hands back what comes of it by, with its request; or
// what came of it, once: the models an endpoint lists, by id; the tools an
// MCP server serves, by name, what it says of itself and the result of the
// request read; or why it fails, with the status it answered and the tools it
// listed last
// a server as the source of a module names it: its group and its items, why
// it failed going by the error of the answer
static void source_put(yyjson_mut_doc * d, yyjson_mut_val * o, const engine_group & g) {
    json_put(d, o, "group", g.group);
    words_put(d, o, "items", g.names);
}

static std::string served_json(int id, const std::string * failed) {
    asked_t &        a   = g_servers.at(id);
    const json_mut   out = json_new();
    yyjson_mut_doc * d   = out.get();
    yyjson_mut_val * o   = yyjson_mut_obj(d);
    yyjson_mut_doc_set_root(d, o);
    if (!failed && (a.lists || a.mcp.state != MCP_DONE)) {
        g_doing[++g_did] = { nullptr, 0, id };
        yyjson_mut_obj_add_int(d, o, "doing", g_did);
        request_put(d, o, a.lists ? a.models.sent : a.mcp.exchange.sent, a.lists ? a.models.asked.speaks : nullptr);
        return json_write(d);
    }
    if (failed) {
        json_put(d, o, "error", *failed);
        yyjson_mut_obj_add_int(d, o, "status", a.lists ? a.models.status : a.mcp.exchange.status);
    }
    if (a.lists) {
        // an endpoint that failed, as the source of the models module names it
        source_put(d, o, models_group(a.models.asked.server.name, {}, failed ? *failed : ""));
    } else {
        json_put(d, o, "signature", remote_signature(a.mcp.server));
        const std::vector<mcp_tool> & listed = failed ? mcp_kept(a.mcp.server) : a.mcp.tools;
        words_t                       names;
        for (const mcp_tool & t : listed) {
            names.push_back(t.name);
        }
        words_put(d, o, "tools", names);
        // and as the source of the tools module names it
        source_put(d, o, mcp_group(a.mcp.server.name, listed, failed ? *failed : ""));
        if (!a.mcp.session.says.empty()) {
            yyjson_mut_obj_add_val(d, o, "says", json_value(d, a.mcp.session.says));
        }
        if (!a.mcp.result.empty()) {
            yyjson_mut_obj_add_val(d, o, "result", json_value(d, a.mcp.result));
        }
    }
    g_servers.erase(id);
    return json_write(d);
}

// what went wrong, with the command that fixes it when the endpoint is the
// cause, as the page types it
static std::string explained(const std::exception & e) {
    const api_error * a = dynamic_cast<const api_error *>(&e);
    return e.what() + (a && !a->fix.empty() ? FIX + a->fix : "");
}

// a configuration read: the one a batch asked the page of, by the number it
// was asked under, else the one that runs
template <typename F> static void configured(yyjson_val * of, F && read) {
    if (!of) {
        engine_with(read);
        return;
    }
    const auto asked = g_asked.find((int) yyjson_get_int(of));
    if (asked == g_asked.end()) {
        throw std::runtime_error("the batch that asked is gone");
    }
    read(reader(asked->second.at));
}

// a server the page asks outside any turn: {"models": endpoint}, the models
// it lists; {"tools": server}, the tools an MCP server serves, listed again
// with "again"; {"read": server, "method"}, a request of one
// read as it is; of the configuration a batch asked the page of when "of"
// numbers it, else of the one that runs; answers the server as it stands
__attribute__((export_name("ask"))) int ask(const char * text, size_t size) {
    return answering(text, size, [](const std::string & input) {
        const json_doc doc   = json_read(input);
        yyjson_val *   v     = yyjson_doc_get_root(doc.get());
        yyjson_val *   lists = yyjson_obj_get(v, "models");
        yyjson_val *   read  = yyjson_obj_get(v, "read");
        asked_t        a;
        configured(yyjson_obj_get(v, "of"), [&](const engine_reader & config) {
            const std::vector<endpoint> all = models_endpoints(config);
            if (lists) {
                for (const endpoint & e : all) {
                    if (e.server.name == json_text(lists)) {
                        a.lists  = true;
                        a.models = models_ask(e);
                    }
                }
                if (!a.lists) {
                    throw std::runtime_error("no endpoint " + json_text(lists));
                }
                return;
            }
            const remote server = remote_of(config, "mcp", json_text(read ? read : yyjson_obj_get(v, "tools")), BEARER);
            a.mcp               = read ? mcp_read(server, json_text(yyjson_obj_get(v, "method"))) :
                                  yyjson_is_true(yyjson_obj_get(v, "again")) ? mcp_list(server) :
                                                                               mcp_ask(server);
        });
        g_servers[++g_served] = a;
        return served_json(g_served, nullptr);
    });
}

// the servers of the running configuration that have not listed what they
// serve, as lib/listing tells them, those that failed too with {"failed": true}
__attribute__((export_name("due"))) int due(const char * text, size_t size) {
    return answering(text, size, [](const std::string & input) {
        const json_doc       doc = json_read(input);
        std::vector<listing> all;
        engine_with([&](const engine_reader & config) {
            all = listing_due(config, yyjson_is_true(yyjson_obj_get(yyjson_doc_get_root(doc.get()), "failed")));
        });
        const json_mut   out  = json_new();
        yyjson_mut_doc * d    = out.get();
        yyjson_mut_val * list = yyjson_mut_arr(d);
        yyjson_mut_doc_set_root(d, list);
        for (const listing & l : all) {
            yyjson_mut_val * one = yyjson_mut_arr_add_obj(d, list);
            json_put(d, one, "module", l.module);
            json_put(d, one, "server", l.server);
            json_put(d, one, "signature", l.signature);
            json_put(d, one, "why", l.why);
        }
        return json_write(d);
    });
}

// what a save warns of the model set, from what its endpoint listed: none a turn
// would find, or one its endpoint does not serve; empty when it goes, when no
// endpoint is named, and when that one listed nothing, which is its own warning
__attribute__((export_name("warns"))) int warns(const char *, size_t) {
    return answering(nullptr, 0, [](const std::string &) {
        std::string why;
        engine_with([&](const engine_reader & config) {
            const std::vector<endpoint> all = models_endpoints(config);
            if (all.empty()) {
                return;
            }
            try {
                const auto [e, model] = models_pick(all, config.get(DEFAULT_MODEL).value_or(""));
                if (models_why(e).value_or(ENGINE_UNASKED).empty()) {
                    api_named listed;
                    for (const std::string & id : models_kept(e)) {
                        listed.emplace_back(id, "");
                    }
                    const std::string served = model.empty() ? models_only(listed) : model;
                    const bool        serves =
                        std::any_of(listed.begin(), listed.end(), [&](const auto & l) { return l.first == served; });
                    why = serves ? "" : e.server.name + " does not serve " + served + FIX + "show models";
                }
            } catch (const std::exception & e) {
                why = explained(e);
            }
        });
        return why;
    });
}

// why an item does not go through the proxy it names, as lib/remote tells
// it: {"module", "name", "proxy", "keyed", "result"}, the result the resources
// the server of the proxy lists; empty when it goes
__attribute__((export_name("routed"))) int routed(const char * text, size_t size) {
    return answering(text, size, [](const std::string & input) {
        const json_doc doc = json_read(input);
        yyjson_val *   v   = yyjson_doc_get_root(doc.get());
        return remote_routed(json_text(yyjson_obj_get(v, "module")), json_text(yyjson_obj_get(v, "name")),
                             json_text(yyjson_obj_get(v, "proxy")), yyjson_is_true(yyjson_obj_get(v, "keyed")),
                             json_write(yyjson_obj_get(v, "result")));
    });
}

// the items of a module a batch sends through a proxy it did not go through
// before, [{"name", "proxy", "keyed"}], as lib/remote tells them: {"module",
// "of", "source"}, the configuration the batch writes and the one whose
// servers are asked, each as a batch asked the page of it, else the one that
// runs
__attribute__((export_name("rerouted"))) int rerouted(const char * text, size_t size) {
    return answering(text, size, [](const std::string & input) {
        const json_doc   doc = json_read(input);
        yyjson_val *     v   = yyjson_doc_get_root(doc.get());
        const json_mut   out = json_new();
        yyjson_mut_val * all = yyjson_mut_arr(out.get());
        yyjson_mut_doc_set_root(out.get(), all);
        // each configuration read in its turn, none inside another
        words_t servers;
        configured(yyjson_obj_get(v, "source"), [&](const engine_reader & source) { servers = source.names("mcp"); });
        const layer  running = engine_running();
        const reader before(running);
        configured(yyjson_obj_get(v, "of"), [&](const engine_reader & config) {
            for (const remote_route & r :
                 remote_rerouted(json_text(yyjson_obj_get(v, "module")), config, before, servers)) {
                yyjson_mut_val * one = yyjson_mut_arr_add_obj(out.get(), all);
                json_put(out.get(), one, "name", r.name);
                json_put(out.get(), one, "proxy", r.proxy);
                yyjson_mut_obj_add_bool(out.get(), one, "keyed", r.keyed);
            }
        });
        return json_write(out.get());
    });
}

// a value as a line writes it, bare when it reads back so
__attribute__((export_name("quote"))) int quoted(const char * text, size_t size) {
    return answering(text, size, [](const std::string & value) { return quote(value); });
}

// what a page that unlocks its MCP servers does next, as lib/doors tells it:
// {"of", "given", "typed", "answered": [{"server", "signature", "status",
// "failed"}]}, each server as it answered the ask of its tools; answers
// {"again", "locked", "ask", "why", "keep"}
__attribute__((export_name("doors"))) int doors(const char * text, size_t size) {
    return answering(text, size, [](const std::string & input) {
        const json_doc doc  = json_read(input);
        yyjson_val *   v    = yyjson_doc_get_root(doc.get());
        const auto     list = [&](const char * key) {
            words_t      out;
            size_t       i, n;
            yyjson_val * one;
            yyjson_arr_foreach(yyjson_obj_get(v, key), i, n, one) {
                out.push_back(json_text(one));
            }
            return out;
        };
        std::vector<door> answered;
        size_t            i, n;
        yyjson_val *      one;
        yyjson_arr_foreach(yyjson_obj_get(v, "answered"), i, n, one) {
            answered.push_back({ json_text(yyjson_obj_get(one, "server")), json_text(yyjson_obj_get(one, "signature")),
                                 (int) yyjson_get_int(yyjson_obj_get(one, "status")),
                                 yyjson_is_true(yyjson_obj_get(one, "failed")) });
        }
        doors_step step;
        configured(yyjson_obj_get(v, "of"), [&](const engine_reader & config) {
            step = doors_next(config, answered, list("given"), list("typed"));
        });
        const json_mut   out = json_new();
        yyjson_mut_val * o   = yyjson_mut_obj(out.get());
        yyjson_mut_doc_set_root(out.get(), o);
        yyjson_mut_obj_add_bool(out.get(), o, "again", step.again);
        yyjson_mut_obj_add_bool(out.get(), o, "locked", step.locked);
        json_put(out.get(), o, "ask", step.ask);
        json_put(out.get(), o, "why", step.why);
        words_put(out.get(), o, "keep", step.keep);
        return json_write(out.get());
    });
}

// the head of the answer to what the page sends under a number, {"status",
// "said", "headers"}; answers whether its body is worth reading
__attribute__((export_name("head"))) int head(int doing, double now, const char * text, size_t size) {
    return answering(text, size, [=](const std::string & input) {
        const json_doc    doc     = json_read(input);
        yyjson_val *      v       = yyjson_doc_get_root(doc.get());
        const int         status  = (int) yyjson_get_int(yyjson_obj_get(v, "status"));
        const std::string said    = json_text(yyjson_obj_get(v, "said"));
        const api_headers headers = headers_of(v);
        const doing_t     d       = done_of(doing, false);
        if (d.t) {
            return truth(turn_head(*d.t, d.n, now, status, said, headers));
        }
        const auto a = g_servers.find(d.server);
        if (a == g_servers.end()) {
            return truth(false);
        }
        if (a->second.lists) {
            models_head(a->second.models, status, said, headers);
            return truth(true);
        }
        return truth(mcp_head(a->second.mcp, status, said, headers));
    });
}

// a piece of the body of that answer, at the moment it came; answers whether
// the rest is worth reading
__attribute__((export_name("piece"))) int piece(int doing, double now, const char * text, size_t size) {
    return answering(nullptr, 0, [=](const std::string &) {
        const doing_t d = done_of(doing, false);
        if (d.t) {
            return truth(turn_piece(*d.t, d.n, now, text, size));
        }
        const auto a = g_servers.find(d.server);
        if (a == g_servers.end()) {
            return truth(false);
        }
        if (a->second.lists) {
            models_piece(a->second.models, text, size);
            return truth(true);
        }
        return truth(mcp_piece(a->second.mcp, text, size, nullptr));
    });
}

// that answer ended, the text telling why when no head came; a server asked
// outside any turn answers as it stands then
__attribute__((export_name("ended"))) int ended(int doing, double now, const char * text, size_t size) {
    return answering(text, size, [=](const std::string & unanswered) {
        const doing_t d = done_of(doing, true);
        if (d.t) {
            turn_ended(*d.t, d.n, now, unanswered);
            return std::string();
        }
        const auto a = g_servers.find(d.server);
        if (a == g_servers.end()) {
            return std::string();
        }
        try {
            if (!a->second.lists) {
                mcp_end(a->second.mcp, unanswered);
                return served_json(d.server, nullptr);
            }
            const api_named list = models_end(a->second.models, unanswered);
            words_t         ids;
            for (const auto & listed : list) {
                ids.push_back(listed.first);
            }
            const json_mut   out = json_new();
            yyjson_mut_val * o   = yyjson_mut_obj(out.get());
            yyjson_mut_doc_set_root(out.get(), o);
            words_put(out.get(), o, "models", ids);
            source_put(out.get(), o, models_group(a->second.models.asked.server.name, ids, ""));
            g_servers.erase(a);
            return json_write(out.get());
        } catch (const std::exception & e) {
            const std::string why = explained(e);
            return served_json(d.server, &why);
        }
    });
}

// the pause a turn awaits is over
__attribute__((export_name("woken"))) int woken(int doing, double now) {
    return answering(nullptr, 0, [=](const std::string &) {
        const doing_t d = done_of(doing, true);
        if (d.t) {
            turn_woken(*d.t, d.n, now);
        }
        return std::string();
    });
}

// the conversations are stored as a turn awaits them
__attribute__((export_name("kept"))) int kept(int doing, double now) {
    return answering(nullptr, 0, [=](const std::string &) {
        const doing_t d = done_of(doing, true);
        if (d.t) {
            turn_kept(*d.t, d.n, now);
        }
        return std::string();
    });
}

// the time the user took on what the page asked them itself while it ran its
// tool for a turn, in milliseconds
__attribute__((export_name("held"))) int held(int doing, double ms) {
    return answering(nullptr, 0, [=](const std::string &) {
        const doing_t d = done_of(doing, false);
        if (d.t) {
            turn_held(*d.t, d.n, ms);
        }
        return std::string();
    });
}

// what the tool of the page answered a turn, {"ok", "text", "compact"}
__attribute__((export_name("ran"))) int ran(int doing, double now, const char * text, size_t size) {
    return answering(text, size, [=](const std::string & input) {
        const doing_t d = done_of(doing, true);
        if (d.t) {
            const json_doc doc = json_read(input);
            yyjson_val *   v   = yyjson_doc_get_root(doc.get());
            tool_outcome   out(yyjson_is_true(yyjson_obj_get(v, "ok")), json_text(yyjson_obj_get(v, "text")));
            out.compact = yyjson_is_true(yyjson_obj_get(v, "compact"));
            turn_ran(*d.t, d.n, now, out);
        }
        return std::string();
    });
}

// the files the library owes, [{"id", "text"}], each the file of one
// conversation as the server writes it, its text null once the conversation
// is gone, taken: the page stores them
__attribute__((export_name("owed"))) int owed(const char * text, size_t size) {
    return answering(text, size, [](const std::string &) {
        const json_mut   out  = json_new();
        yyjson_mut_doc * d    = out.get();
        yyjson_mut_val * list = yyjson_mut_arr(d);
        yyjson_mut_doc_set_root(d, list);
        for (const library_file & f : library_owed()) {
            yyjson_mut_val * o = yyjson_mut_arr_add_obj(d, list);
            json_put(d, o, "id", f.id);
            if (f.text) {
                json_put(d, o, "text", *f.text);
            } else {
                yyjson_mut_obj_add_null(d, o, "text");
            }
        }
        return json_write(d);
    });
}

// how the page stored the file of a conversation, {"id", "why"}, why empty
// once it holds it
__attribute__((export_name("written"))) int written(const char * text, size_t size) {
    return answering(text, size, [](const std::string & input) {
        const json_doc doc = json_read(input);
        yyjson_val *   v   = yyjson_doc_get_root(doc.get());
        library_written(json_text(yyjson_obj_get(v, "id")), json_text(yyjson_obj_get(v, "why")));
        return std::string();
    });
}

// a conversation as a line names it: its id and its title
static void named_put(yyjson_mut_doc * d, yyjson_mut_val * list, const conversation & c) {
    yyjson_mut_val * o = yyjson_mut_arr_add_obj(d, list);
    json_put(d, o, "id", c.id);
    json_put(d, o, "title", c.title);
}

// the conversations of the page, newest first, each by its id and its title
__attribute__((export_name("conversations"))) int conversations(const char * text, size_t size) {
    return answering(text, size, [](const std::string &) {
        const json_mut   out  = json_new();
        yyjson_mut_val * list = yyjson_mut_arr(out.get());
        yyjson_mut_doc_set_root(out.get(), list);
        library_each([&](const conversation & c) { named_put(out.get(), list, c); });
        return json_write(out.get());
    });
}

// the conversations the ids name as one file, as they settled:
// what export offers
__attribute__((export_name("pack"))) int pack(const char * text, size_t size) {
    return answering(text, size, [](const std::string & input) {
        const json_doc                    doc = json_read(input);
        const words_t                     ids = words_of(yyjson_doc_get_root(doc.get()));
        // a page has no thread: what the library holds stands until the file
        // is written
        std::vector<const conversation *> packed;
        library_each([&](const conversation & c) {
            if (std::find(ids.begin(), ids.end(), c.id) != ids.end()) {
                packed.push_back(&c);
            }
        });
        return conversation_file(packed);
    });
}

// a file of conversations read whole, or refused with where it goes wrong,
// those of its conversations whose id is new entering the library, those
// already here skipped; answers both, {"added", "skipped"}
__attribute__((export_name("unpack"))) int unpack(const char * text, size_t size) {
    return answering(text, size, [](const std::string & file) {
        std::set<std::string> here;
        library_each([&](const conversation & c) { here.insert(c.id); });
        const json_mut   out     = json_new();
        yyjson_mut_doc * d       = out.get();
        yyjson_mut_val * o       = yyjson_mut_obj(d);
        yyjson_mut_val * added   = yyjson_mut_obj_add_arr(d, o, "added");
        yyjson_mut_val * skipped = yyjson_mut_obj_add_arr(d, o, "skipped");
        yyjson_mut_doc_set_root(d, o);
        for (const conversation & c : conversation_parse(file)) {
            if (here.count(c.id)) {
                named_put(d, skipped, c);
                continue;
            }
            library_create(c);
            named_put(d, added, c);
        }
        return json_write(d);
    });
}

// an MCP server as a request of the page reaches it now, {"name"}: its url,
// the route of its name on the server its proxy names when it has one, and
// the headers the request carries, its key among them; null when no item
// has that name
__attribute__((export_name("reach"))) int reach(const char * text, size_t size) {
    return answering(text, size, [](const std::string & input) {
        const json_doc    doc  = json_read(input);
        const std::string name = json_text(yyjson_obj_get(yyjson_doc_get_root(doc.get()), "name"));
        std::string       out  = "null";
        engine_with([&](const engine_reader & config) {
            const words_t names = config.names("mcp");
            if (std::find(names.begin(), names.end(), name) == names.end()) {
                return;
            }
            const remote     server = remote_of(config, "mcp", name, BEARER);
            const json_mut   made   = json_new();
            yyjson_mut_val * o      = yyjson_mut_obj(made.get());
            yyjson_mut_doc_set_root(made.get(), o);
            json_put(made.get(), o, "url", server.url);
            yyjson_mut_val * headers = yyjson_mut_obj_add_obj(made.get(), o, "headers");
            for (const auto & [header, value] : remote_carried(server)) {
                yyjson_mut_obj_add(headers, yyjson_mut_strcpy(made.get(), header.c_str()),
                                   yyjson_mut_strcpy(made.get(), value.c_str()));
            }
            out = json_write(made);
        });
        return out;
    });
}

// the tools a model of the page sees under a configuration, from what each
// of its MCP servers listed last: those of the page by name, then each tool
// of a server with the name it is served under, none once left out, and the
// item of tools that sets it; of the configuration a batch asked the page of
// when the text numbers it, else of the one that runs
__attribute__((export_name("served"))) int served(const char * text, size_t size) {
    return answering(text, size, [](const std::string & input) {
        const json_doc   of  = json_read(input);
        const json_mut   out = json_new();
        yyjson_mut_doc * d   = out.get();
        yyjson_mut_val * o   = yyjson_mut_obj(d);
        yyjson_mut_doc_set_root(d, o);
        configured(of ? yyjson_doc_get_root(of.get()) : nullptr, [&](const engine_reader & config) {
            std::set<std::string> taken = { AGENT_CLIENT_TOOL };
            words_t               own;
            for (const tool & t : tools_list(config)) {
                taken.insert(t.suffix);
                own.push_back(t.suffix);
            }
            words_put(d, o, "own", own);
            words_t says;
            for (const std::string & server : config.names("mcp")) {
                const json_doc said = json_read(mcp_said(remote_of(config, "mcp", server, BEARER)));
                yyjson_val *   v    = said ? yyjson_doc_get_root(said.get()) : nullptr;
                if (json_text(yyjson_obj_get(v, "title")) == ENGINE_SYSTEM) {
                    says.push_back(json_text(yyjson_obj_get(v, "description")));
                }
            }
            words_put(d, o, "says", says);
            yyjson_mut_val * list = yyjson_mut_obj_add_arr(d, o, "tools");
            for (const std::string & server : config.names("mcp")) {
                for (const mcp_tool & t : mcp_kept(remote_of(config, "mcp", server, BEARER))) {
                    yyjson_mut_val * one = yyjson_mut_arr_add_obj(d, list);
                    json_put(d, one, "server", server);
                    json_put(d, one, "name", t.name);
                    const std::string served = mcp_unique(taken, server, t.name);
                    json_put(d, one, "served", served);
                    json_put(d, one, "item", mcp_item(server, t.name));
                    // a tool left out, as the user reads it
                    json_put(d, one, "problem",
                             served.empty() ? "mcp " + server + ": " + mcp_left_out(server, t.name) : "");
                }
            }
        });
        return json_write(d);
    });
}
