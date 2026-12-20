// prompts.cpp: the texts of the prompts.json of the server, read once, and
// the prompts.json of the page as the server embeds it; a tool or a module
// asking for a text they lack stops the server

#include "lib/prompts.h"

#include "engine/schema.h"
#include "lib/json.h"
#include "lib/log.h"
#include "server/prompts.json.hpp"
#include "webui/src/prompts.json.hpp"

#include <cstdlib>
#include <memory>

static json_doc read(const unsigned char * json, unsigned int len) {
    return json_read(std::string(reinterpret_cast<const char *>(json), len));
}

static yyjson_val * root() {
    static const json_doc doc = read(server_prompts_json, server_prompts_json_len);
    return yyjson_doc_get_root(doc.get());
}

std::string prompts_page_json() {
    return std::string(reinterpret_cast<const char *>(webui_src_prompts_json), webui_src_prompts_json_len);
}

static yyjson_val * entry(const char * group, const std::string & name) {
    yyjson_val * v = yyjson_obj_get(yyjson_obj_get(root(), group), name.c_str());
    if (!v) {
        log_error("Prompts", "prompts.json has no %s %s", group, name.c_str());
        std::abort();
    }
    return v;
}

std::string prompts_description(const std::string & tool, const prompt_marks & marks) {
    return prompts_marked(json_text(yyjson_obj_get(entry("tools", tool), "description")), marks);
}

std::string prompts_input(const std::string & tool) {
    return json_write(yyjson_obj_get(entry("tools", tool), "input"));
}

std::string prompts_module(const std::string & module) {
    return json_text(entry("modules", module));
}

std::string prompts_check() {
    words_t missing;
    for (const engine_module & m : schema_modules()) {
        if (!yyjson_obj_get(yyjson_obj_get(root(), "modules"), m.name.c_str())) {
            missing.push_back(m.name);
        }
    }
    return missing.empty() ? "" : "prompts.json has no module " + join(missing, ", ");
}
