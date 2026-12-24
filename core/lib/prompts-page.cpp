// prompts-page.cpp: the texts of the prompts.json of the page, read once from
// the text whoever hosts them embeds, the server and the page alike: the
// config tool of the page, the compaction of a history, a scheduled message; a
// text it lacks stops whoever asks it

#include "lib/prompts-page.h"

#include "lib/json.h"
#include "lib/log.h"
#include "lib/tools.h"

#include <cstdlib>

static yyjson_val * entry(const char * group, const std::string & name) {
    static const json_doc doc = json_read(prompts_page_json());
    yyjson_val *          v   = yyjson_obj_get(yyjson_obj_get(yyjson_doc_get_root(doc.get()), group), name.c_str());
    if (!v) {
        log_error("Prompts", "prompts.json of the page has no %s %s", group, name.c_str());
        std::abort();
    }
    return v;
}

std::string prompts_marked(std::string text, const prompt_marks & marks) {
    for (const auto & [mark, value] : marks) {
        const std::string spelled = "{" + mark + "}";
        for (size_t at = text.find(spelled); at != std::string::npos; at = text.find(spelled, at + value.size())) {
            text.replace(at, spelled.size(), value);
        }
    }
    return text;
}

std::string prompts_page_description(bool attached) {
    return prompts_marked(json_text(yyjson_obj_get(entry("tools", TOOL_CONFIG), "description")),
                          {
                              { "page", json_text(entry("page", attached ? "attached" : "detached")) }
    });
}

std::string prompts_page_input() {
    return json_write(yyjson_obj_get(entry("tools", TOOL_CONFIG), "input"));
}

std::string prompts_compaction(const std::string & name) {
    return json_text(entry("compaction", name));
}

std::string prompts_scheduled(const std::string & moment, const std::string & text) {
    return prompts_marked(json_text(entry("scheduled", "message")), {
                                                                        { "moment", moment },
                                                                        { "text",   text   }
    });
}

std::string prompts_sent(const std::string & id, const std::string & text) {
    return prompts_marked(json_text(entry("sent", "message")), {
                                                                   { "id",   id   },
                                                                   { "text", text }
    });
}

std::string prompts_copy() {
    return json_text(entry("sent", "copy"));
}
