// messages.cpp: the Messages API of Anthropic: content blocks streamed by
// index, thinking summarized and signed, sent back as it came; the prompt
// cached up to its last block, the cache moving with the conversation; what
// the model lists of itself sets the tokens it may write and whether it
// thinks; a signed block is bound to the system, the tools and the messages
// before it, so a block the configuration changed since is dropped by the
// API, never refused

#include "lib/json.h"
#include "lib/protocol.h"

#include <map>

static const char * const NAME      = "messages";
static const char * const VERSION   = "2023-06-01";
// the parameters of models sent as they are named
static const char * const CARRIED[] = { "temperature", "top_p", "top_k" };
static const char * const BETA      = "anthropic-beta";
static const char * const BINDING   = "thinking-binding-controls-2026-08-01";
static const char * const THINKING =
    R"({"type":"adaptive","display":"summarized","block_binding":{"prefix_mismatch_behavior":"drop_block"}})";
// an hour, so a user who takes their time finds the prompt still cached
static const char * const CACHE      = R"({"type":"ephemeral","ttl":"1h"})";
// the field of the list that holds the most tokens a model writes
static const char * const MAX_TOKENS = "max_tokens";

// the arguments of a call as an object, none when they read as anything else
static yyjson_mut_val * input(yyjson_mut_doc * d, const std::string & args) {
    const json_doc v = json_read(args);
    return v && yyjson_is_obj(yyjson_doc_get_root(v.get())) ? yyjson_val_mut_copy(d, yyjson_doc_get_root(v.get())) :
                                                              yyjson_mut_obj(d);
}

// whether the model takes images, which it does unless its list says
// otherwise, and whether it thinks as adaptive thinking asks, the same
static bool supported(const std::string & info, const char * path) {
    const json_doc doc = json_read(info);
    yyjson_val *   v   = doc ? yyjson_ptr_get(yyjson_doc_get_root(doc.get()), path) : nullptr;
    return !yyjson_is_false(v);
}

// a block of a turn
static yyjson_mut_val * block(yyjson_mut_doc * d, yyjson_mut_val * content, const char * type) {
    yyjson_mut_val * b = yyjson_mut_arr_add_obj(d, content);
    yyjson_mut_obj_add_str(d, b, "type", type);
    return b;
}

// the blocks of the next turn of a role: those of the last turn when it is
// of that role, as the API takes one role after the other
static yyjson_mut_val * turn(yyjson_mut_doc * d, yyjson_mut_val * list, const char * role) {
    yyjson_mut_val * last = yyjson_mut_arr_get_last(list);
    if (last && yyjson_mut_equals_str(yyjson_mut_obj_get(last, "role"), role)) {
        return yyjson_mut_obj_get(last, "content");
    }
    yyjson_mut_val * t = yyjson_mut_arr_add_obj(d, list);
    yyjson_mut_obj_add_str(d, t, "role", role);
    return yyjson_mut_obj_add_arr(d, t, "content");
}

// the history in blocks: cli messages stay out; every round of an assistant
// turn becomes the blocks its protocol kept when it is this one, its text and
// its calls, then a user turn of their results, a result holding its images
// after its text when the model sees them; turns of one role in a row merge,
// and a turn of no block is none
static void history(yyjson_mut_doc *                          d,
                    yyjson_mut_val *                          list,
                    const std::vector<conversation_message> & messages,
                    bool                                      images) {
    for (const conversation_message & e : messages) {
        if (e.role == ROLE_USER) {
            json_ref(d, block(d, turn(d, list, "user"), "text"), "text", e.text);
        }
        if (e.role != ROLE_ASSISTANT) {
            continue;
        }
        for (const conversation_round * each : e.rounds) {
            const conversation_round & r    = *each;
            const bool                 kept = r.opaque && r.opaque->protocol == NAME && r.opaque->items != JSON_LIST;
            if (kept || !r.text.empty() || !r.calls.empty()) {
                yyjson_mut_val * content = turn(d, list, "assistant");
                if (kept) {
                    const json_doc items = json_read(r.opaque->items);
                    size_t         i, n;
                    yyjson_val *   item;
                    yyjson_arr_foreach(yyjson_doc_get_root(items.get()), i, n, item) {
                        yyjson_mut_arr_append(content, yyjson_val_mut_copy(d, item));
                    }
                }
                if (!r.text.empty()) {
                    json_ref(d, block(d, content, "text"), "text", r.text);
                }
                for (const conversation_call & c : r.calls) {
                    yyjson_mut_val * b = block(d, content, "tool_use");
                    json_put(d, b, "id", c.id);
                    json_put(d, b, "name", c.name);
                    yyjson_mut_obj_add_val(d, b, "input", input(d, c.args));
                }
            }
            if (r.calls.empty()) {
                continue;
            }
            yyjson_mut_val * results = turn(d, list, "user");
            for (const conversation_call & c : r.calls) {
                yyjson_mut_val * b = block(d, results, "tool_result");
                json_put(d, b, "tool_use_id", c.id);
                if (images && !c.images.empty()) {
                    yyjson_mut_val * parts = yyjson_mut_obj_add_arr(d, b, "content");
                    json_ref(d, block(d, parts, "text"), "text", c.result);
                    for (const conversation_image & i : c.images) {
                        yyjson_mut_val * source = yyjson_mut_obj_add_obj(d, block(d, parts, "image"), "source");
                        yyjson_mut_obj_add_str(d, source, "type", "base64");
                        json_put(d, source, "media_type", i.mime);
                        json_ref(d, source, "data", i.data);
                    }
                } else {
                    json_ref(d, b, "content", c.result);
                }
                if (c.ok == false) {
                    yyjson_mut_obj_add_true(d, b, "is_error");
                }
            }
        }
    }
}

static json_mut body(const api_request & r) {
    std::string max = api_parameter(r, MAX_TOKENS);
    if (max.empty()) {
        const json_doc info   = json_read(r.info);
        yyjson_val *   listed = info ? yyjson_obj_get(yyjson_doc_get_root(info.get()), MAX_TOKENS) : nullptr;
        if (listed && !yyjson_is_null(listed)) {
            max = json_write(listed);
        }
    }
    if (max.empty()) {
        throw api_error(std::string(NAME) + " needs models max_tokens",
                        "set models max_tokens <endpoint/model> <tokens>");
    }
    const json_mut   doc  = json_new();
    yyjson_mut_doc * d    = doc.get();
    yyjson_mut_val * root = yyjson_mut_obj(d);
    yyjson_mut_doc_set_root(d, root);
    json_put(d, root, "model", r.model);
    yyjson_mut_obj_add_val(d, root, "max_tokens", json_value(d, max));
    for (const char * k : CARRIED) {
        const std::string v = api_parameter(r, k);
        if (!v.empty()) {
            yyjson_mut_obj_add_val(d, root, k, json_value(d, v));
        }
    }
    if (supported(r.info, "/capabilities/thinking/types/adaptive/supported")) {
        yyjson_mut_obj_add_val(d, root, "thinking", json_value(d, THINKING));
    }
    const std::string effort = api_parameter(r, "reasoning_effort");
    if (!effort.empty()) {
        yyjson_mut_obj_add_val(d, yyjson_mut_obj_add_obj(d, root, "output_config"), "effort", json_value(d, effort));
    }
    yyjson_mut_obj_add_val(d, root, "cache_control", json_value(d, CACHE));
    if (!r.system.empty()) {
        json_put(d, root, "system", r.system);
    }
    history(d, yyjson_mut_obj_add_arr(d, root, "messages"), r.messages,
            supported(r.info, "/capabilities/image_input/supported"));
    if (!r.tools.empty()) {
        yyjson_mut_val * tools = yyjson_mut_obj_add_arr(d, root, "tools");
        for (const api_tool & t : r.tools) {
            yyjson_mut_val * tool = yyjson_mut_arr_add_obj(d, tools);
            json_put(d, tool, "name", t.name);
            json_put(d, tool, "description", t.description);
            yyjson_mut_obj_add_val(d, tool, "input_schema", json_value(d, t.input));
            yyjson_mut_obj_add_true(d, tool, "eager_input_streaming");
        }
    }
    yyjson_mut_obj_add_true(d, root, "stream");
    return doc;
}

// the betas of the endpoint join the one the binding of thinking needs, as
// the API takes a list of them, instead of replacing it; the version goes
// unless the endpoint names its own
static void headers(api_headers & h) {
    if (!h.count("anthropic-version")) {
        h.emplace("anthropic-version", VERSION);
    }
    const auto        it     = h.find(BETA);
    const std::string theirs = it == h.end() ? "" : it->second;
    h.erase(BETA);
    h.emplace(BETA, theirs.empty() ? std::string(BINDING) : std::string(BINDING) + "," + theirs);
}

// a thinking block as it streams: its text and its signature
struct thought {
    std::string thinking;
    std::string signature;
};

// a thinking block is kept once it closes, its text and its signature whole;
// a redacted one as it opens; the tokens of the prompt, read from the cache,
// written to it or neither, come as the message starts, one total and each
// apart for the log, those generated so far with every change of the message
static std::function<std::optional<api_delta>(const std::string &)> reader() {
    return [thinking = std::map<int, thought>{},
            prompt   = std::optional<double>{}](const std::string & data) mutable -> std::optional<api_delta> {
        const json_doc doc = json_read(data);
        if (!doc) {
            throw std::runtime_error("not JSON");
        }
        yyjson_val *      e     = yyjson_doc_get_root(doc.get());
        const std::string type  = json_text(yyjson_obj_get(e, "type"));
        const int         index = (int) yyjson_get_int(yyjson_obj_get(e, "index"));
        api_delta         out;
        if (type == "message_start") {
            yyjson_val * u = yyjson_obj_get(yyjson_obj_get(e, "message"), "usage");
            for (const char * count : { "input_tokens", "cache_read_input_tokens", "cache_creation_input_tokens" }) {
                yyjson_val * n = yyjson_obj_get(u, count);
                if (yyjson_is_num(n)) {
                    prompt = prompt.value_or(0) + yyjson_get_num(n);
                }
                out.cache += std::string(" ") + count + "=" + (yyjson_is_num(n) ? json_write(n) : "-");
            }
            out.begun = true;
            return out;
        }
        if (type == "content_block_start") {
            yyjson_val *      b    = yyjson_obj_get(e, "content_block");
            const std::string kind = json_text(yyjson_obj_get(b, "type"));
            if (kind == "thinking") {
                thinking[index] = {};
            }
            if (kind == "redacted_thinking") {
                out.opaque = json_write(b);
                return out;
            }
            if (kind == "tool_use") {
                out.calls.push_back(
                    { index, json_text(yyjson_obj_get(b, "id")), json_text(yyjson_obj_get(b, "name")), "" });
                return out;
            }
            if (kind == "text" && !json_text(yyjson_obj_get(b, "text")).empty()) {
                out.content = json_text(yyjson_obj_get(b, "text"));
                return out;
            }
            return std::nullopt;
        }
        if (type == "content_block_delta") {
            yyjson_val *      delta = yyjson_obj_get(e, "delta");
            const std::string kind  = json_text(yyjson_obj_get(delta, "type"));
            if (kind == "text_delta") {
                out.content = json_text(yyjson_obj_get(delta, "text"));
                return out;
            }
            if (kind == "input_json_delta") {
                out.calls.push_back({ index, "", "", json_text(yyjson_obj_get(delta, "partial_json")) });
                return out;
            }
            const auto block = thinking.find(index);
            if (block != thinking.end() && kind == "thinking_delta") {
                out.reasoning = json_text(yyjson_obj_get(delta, "thinking"));
                block->second.thinking += out.reasoning;
                return out;
            }
            if (block != thinking.end() && kind == "signature_delta") {
                block->second.signature += json_text(yyjson_obj_get(delta, "signature"));
            }
            return std::nullopt;
        }
        if (type == "content_block_stop") {
            const auto block = thinking.find(index);
            if (block == thinking.end()) {
                return std::nullopt;
            }
            const json_mut   made = json_new();
            yyjson_mut_val * o    = yyjson_mut_obj(made.get());
            yyjson_mut_doc_set_root(made.get(), o);
            yyjson_mut_obj_add_str(made.get(), o, "type", "thinking");
            json_put(made.get(), o, "thinking", block->second.thinking);
            json_put(made.get(), o, "signature", block->second.signature);
            out.opaque = json_write(made);
            return out;
        }
        if (type == "message_delta") {
            yyjson_val * usage = yyjson_obj_get(yyjson_obj_get(e, "usage"), "output_tokens");
            yyjson_val * delta = yyjson_obj_get(e, "delta");
            out.stop           = json_text(yyjson_obj_get(delta, "stop_reason"));
            out.cut            = out.stop == "max_tokens";
            if (out.stop == "refusal") {
                const std::string category =
                    json_text(yyjson_obj_get(yyjson_obj_get(delta, "stop_details"), "category"));
                out.stop_kind = API_REFUSAL;
                out.stop      = category.empty() ? "Messages refusal" : "Messages refusal (" + category + ")";
            }
            if (!yyjson_is_num(usage)) {
                return out.stop.empty() ? std::nullopt : std::optional<api_delta>(out);
            }
            out.usage = yyjson_get_num(usage);
            if (prompt) {
                out.context = *prompt + *out.usage;
            }
            return out;
        }
        if (type == "message_stop") {
            out.end = true;
            return out;
        }
        if (type == "error") {
            out.error = json_text(yyjson_obj_get(yyjson_obj_get(e, "error"), "message"));
            return out;
        }
        return std::nullopt;
    };
}

const protocol & protocol_messages() {
    static const protocol p{
        NAME,
        "/messages",
        "/models?limit=1000",
        true,
        "x-api-key",
        headers,
        { { "anthropic-dangerous-direct-browser-access", "true" } },
        { "min_p", "presence_penalty", "frequency_penalty", "seed" },
        body,
        reader,
        "message_stop"
    };
    return p;
}
