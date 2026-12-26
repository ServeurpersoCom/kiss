// chat.cpp: OpenAI chat completions, the open standard of llama.cpp, vLLM and
// Hugging Face: one delta per event until [DONE], the endpoint counting the
// tokens it generated and those of the prompt on a last chunk of its own; the
// images of the calls go to a model whose list says it sees them, or says
// nothing; what an endpoint adds to a call, as Gemini its thought signature,
// goes back with that call, and a piece of a call that names no index, as
// Gemini streams them, belongs to the call its id opens

#include "engine/keychain.h"
#include "lib/json.h"
#include "lib/protocol.h"

static const char * const NAME  = "chat";
static const char * const DONE  = "[DONE]";
static const char * const EXTRA = "extra_content";

// whether the model takes images: its list names what it takes as input, as
// llama-server and Hugging Face do, or says nothing
static bool sees(const std::string & info) {
    const json_doc doc = json_read(info);
    yyjson_val *   input =
        doc ? yyjson_obj_get(yyjson_obj_get(yyjson_doc_get_root(doc.get()), "architecture"), "input_modalities") :
                nullptr;
    if (!yyjson_is_arr(input)) {
        return true;
    }
    size_t       i, n;
    yyjson_val * x;
    yyjson_arr_foreach(input, i, n, x) {
        if (yyjson_equals_str(x, "image")) {
            return true;
        }
    }
    return false;
}

static yyjson_mut_val * message(yyjson_mut_doc * d, yyjson_mut_val * list, const char * role) {
    yyjson_mut_val * m = yyjson_mut_arr_add_obj(d, list);
    yyjson_mut_obj_add_str(d, m, "role", role);
    return m;
}

// the history in OpenAI form: cli messages stay out, and every round of an
// assistant turn becomes one assistant message followed by its results, then
// one user message of the images they hold, a tool message holding text only;
// a call takes back what its endpoint added to it, which a round streamed in
// this protocol keeps under the id of the call
static void history(yyjson_mut_doc *                          d,
                    yyjson_mut_val *                          list,
                    const std::vector<conversation_message> & messages,
                    bool                                      images) {
    for (const conversation_message & e : messages) {
        if (e.role == ROLE_USER) {
            json_ref(d, message(d, list, "user"), "content", e.text);
        }
        if (e.role != ROLE_ASSISTANT) {
            continue;
        }
        for (const conversation_round * each : e.rounds) {
            const conversation_round & r = *each;
            const json_doc   kept = r.opaque && r.opaque->protocol == NAME ? json_read(r.opaque->items) : nullptr;
            yyjson_mut_val * a    = message(d, list, "assistant");
            json_ref(d, a, "content", r.text);
            if (!r.reasoning.empty()) {
                json_ref(d, a, "reasoning_content", r.reasoning);
            }
            if (!r.calls.empty()) {
                yyjson_mut_val * calls = yyjson_mut_obj_add_arr(d, a, "tool_calls");
                for (const conversation_call & c : r.calls) {
                    yyjson_mut_val * call = yyjson_mut_arr_add_obj(d, calls);
                    json_put(d, call, "id", c.id);
                    yyjson_mut_obj_add_str(d, call, "type", "function");
                    yyjson_mut_val * f = yyjson_mut_obj_add_obj(d, call, "function");
                    json_put(d, f, "name", c.name);
                    json_ref(d, f, "arguments", c.args);
                    size_t       i, n;
                    yyjson_val * item;
                    yyjson_arr_foreach(kept ? yyjson_doc_get_root(kept.get()) : nullptr, i, n, item) {
                        if (yyjson_val * extra = yyjson_obj_get(item, c.id.c_str())) {
                            yyjson_mut_obj_add_val(d, call, EXTRA, yyjson_val_mut_copy(d, extra));
                        }
                    }
                }
            }
            std::vector<const conversation_image *> seen;
            for (const conversation_call & c : r.calls) {
                yyjson_mut_val * t = message(d, list, "tool");
                json_put(d, t, "tool_call_id", c.id);
                json_ref(d, t, "content", c.result);
                for (const conversation_image & i : c.images) {
                    seen.push_back(&i);
                }
            }
            if (!images || seen.empty()) {
                continue;
            }
            yyjson_mut_val * content = yyjson_mut_obj_add_arr(d, message(d, list, "user"), "content");
            for (const conversation_image * i : seen) {
                yyjson_mut_val * part = yyjson_mut_arr_add_obj(d, content);
                yyjson_mut_obj_add_str(d, part, "type", "image_url");
                json_put(d, yyjson_mut_obj_add_obj(d, part, "image_url"), "url", api_data_url(*i));
            }
        }
    }
}

// one system message, first, as every template takes it
static json_mut body(const api_request & r) {
    const json_mut   doc  = json_new();
    yyjson_mut_doc * d    = doc.get();
    yyjson_mut_val * root = yyjson_mut_obj(d);
    yyjson_mut_doc_set_root(d, root);
    for (const auto & p : r.parameters) {
        yyjson_mut_obj_add_val(d, root, p.first.c_str(), json_value(d, p.second));
    }
    json_put(d, root, "model", r.model);
    yyjson_mut_val * messages = yyjson_mut_obj_add_arr(d, root, "messages");
    if (!r.system.empty()) {
        json_put(d, message(d, messages, "system"), "content", r.system);
    }
    history(d, messages, r.messages, sees(r.info));
    yyjson_mut_val * tools = yyjson_mut_obj_add_arr(d, root, "tools");
    for (const api_tool & t : r.tools) {
        yyjson_mut_val * tool = yyjson_mut_arr_add_obj(d, tools);
        yyjson_mut_obj_add_str(d, tool, "type", "function");
        yyjson_mut_val * f = yyjson_mut_obj_add_obj(d, tool, "function");
        json_put(d, f, "name", t.name);
        json_put(d, f, "description", t.description);
        yyjson_mut_obj_add_val(d, f, "parameters", json_value(d, t.input));
    }
    yyjson_mut_obj_add_true(d, root, "stream");
    yyjson_mut_obj_add_true(d, yyjson_mut_obj_add_obj(d, root, "stream_options"), "include_usage");
    return doc;
}

// last is the call the pieces without index belong to, the next id opening
// the next one
static std::optional<api_delta> read_event(const std::string & data, int & last) {
    api_delta d;
    if (data == DONE) {
        d.end = true;
        return d;
    }
    const json_doc doc = json_read(data);
    if (!doc) {
        throw std::runtime_error("not JSON");
    }
    yyjson_val * root  = yyjson_doc_get_root(doc.get());
    yyjson_val * error = yyjson_obj_get(root, "error");
    if (error) {
        d.error = json_text(yyjson_obj_get(error, "message"));
        return d;
    }
    yyjson_val * usage  = yyjson_obj_get(yyjson_obj_get(root, "usage"), "completion_tokens");
    yyjson_val * prompt = yyjson_obj_get(yyjson_obj_get(root, "usage"), "prompt_tokens");
    if (yyjson_is_num(usage)) {
        d.usage = yyjson_get_num(usage);
        if (yyjson_is_num(prompt)) {
            d.context = yyjson_get_num(prompt) + *d.usage;
        }
    }
    yyjson_val * choice = yyjson_arr_get(yyjson_obj_get(root, "choices"), 0);
    yyjson_val * delta  = yyjson_obj_get(choice, "delta");
    d.stop              = json_text(yyjson_obj_get(choice, "finish_reason"));
    d.cut               = d.stop == "length";
    if (d.stop == "content_filter") {
        d.stop_kind = API_REFUSAL;
        d.stop      = "Chat content_filter";
    } else if (yyjson_val * refusal = yyjson_obj_get(delta, "refusal"); yyjson_is_str(refusal)) {
        d.stop_kind = API_REFUSAL_PIECE;
        d.stop      = json_text(refusal);
    }
    if (!delta) {
        return d.usage || !d.stop.empty() ? std::optional<api_delta>(d) : std::nullopt;
    }
    d.content   = json_text(yyjson_obj_get(delta, "content"));
    d.reasoning = json_text(yyjson_obj_get(delta, "reasoning_content"));
    // what the endpoint adds to the calls of this event, under their ids
    json_mut     kept;
    size_t       i, n;
    yyjson_val * c;
    yyjson_arr_foreach(yyjson_obj_get(delta, "tool_calls"), i, n, c) {
        yyjson_val *      f     = yyjson_obj_get(c, "function");
        yyjson_val *      index = yyjson_obj_get(c, "index");
        const std::string id    = json_text(yyjson_obj_get(c, "id"));
        if (!index && !id.empty()) {
            last++;
        }
        d.calls.push_back({ index ? (int) yyjson_get_int(index) : last, id, json_text(yyjson_obj_get(f, "name")),
                            json_text(yyjson_obj_get(f, "arguments")) });
        if (yyjson_val * extra = yyjson_obj_get(c, EXTRA)) {
            if (!kept) {
                kept = json_new();
                yyjson_mut_doc_set_root(kept.get(), yyjson_mut_obj(kept.get()));
            }
            yyjson_mut_obj_add(yyjson_mut_doc_get_root(kept.get()), yyjson_mut_strcpy(kept.get(), id.c_str()),
                               yyjson_val_mut_copy(kept.get(), extra));
        }
    }
    if (kept) {
        d.opaque = json_write(kept);
    }
    return d;
}

static std::function<std::optional<api_delta>(const std::string &)> reader() {
    return [last = -1](const std::string & data) mutable {
        return read_event(data, last);
    };
}

static void headers(api_headers &) {}

const protocol & protocol_chat() {
    static const protocol p{ NAME, "/chat/completions", "/models", true, BEARER, headers, {}, {}, body, reader, DONE };
    return p;
}
