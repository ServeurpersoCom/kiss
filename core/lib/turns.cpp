// turns.cpp: the turns of the conversations of a host, by conversation

#include "lib/turns.h"

#include "lib/json.h"

#include <map>

static std::map<std::string, std::shared_ptr<turn>> g_turns;

std::string turns_answer(const std::string &                                id,
                         const std::function<std::string(conversation &)> & user,
                         bool                                               compact,
                         double                                             now,
                         uint64_t                                           seed) {
    if (g_turns.count(id)) {
        return AGENT_BUSY;
    }
    const auto        t   = std::make_shared<turn>();
    const std::string why = turn_answer(*t, id, user, compact, now, seed);
    if (why.empty()) {
        g_turns[id] = t;
    }
    return why;
}

std::string turns_command(const std::string & id, const std::string & input, double now, uint64_t seed) {
    if (g_turns.count(id)) {
        return AGENT_BUSY;
    }
    const auto t = std::make_shared<turn>();
    turn_command(*t, id, input, now, seed);
    g_turns[id] = t;
    return "";
}

std::string turns_wait(const std::string &         id,
                       const std::string &         entry,
                       const std::string &         text,
                       const conversation_writer & by) {
    const auto it = g_turns.find(id);
    if (it != g_turns.end() && turn_waits(*it->second, entry, text, by)) {
        return "";
    }
    // a turn that ended, stopped or not, is let go by its host in a moment
    return it != g_turns.end() && it->second->state == TURN_DONE ? AGENT_ENDING : AGENT_BUSY;
}

bool turns_reword(const std::string & id, const std::string & entry, const std::string & text) {
    const auto it = g_turns.find(id);
    return it != g_turns.end() && turn_rewords(*it->second, entry, text);
}

bool turns_unwait(const std::string & id, const std::string & entry) {
    const auto it = g_turns.find(id);
    return it != g_turns.end() && turn_unwaits(*it->second, entry);
}

std::string turns_answered(const std::string & id,
                           const std::string & kind,
                           uint64_t            question,
                           const std::string & answer,
                           double              now) {
    const auto it = g_turns.find(id);
    return it == g_turns.end() ? "nothing is asked in this conversation" :
                                 turn_answered(*it->second, kind, question, answer, now);
}

std::string turns_ran(const std::string & id, uint64_t question, const std::string & output, bool ok, double now) {
    const json_mut   made = json_new();
    yyjson_mut_val * out  = yyjson_mut_obj(made.get());
    yyjson_mut_doc_set_root(made.get(), out);
    json_put(made.get(), out, "output", output);
    yyjson_mut_obj_add_bool(made.get(), out, "ok", ok);
    return turns_answered(id, ASK_RUN, question, json_write(made), now);
}

void turns_left(double now) {
    for (const auto & t : g_turns) {
        turn_left(*t.second, now);
    }
}

bool turns_stop(const std::string & id, double now) {
    const auto it = g_turns.find(id);
    if (it == g_turns.end() || it->second->state == TURN_DONE) {
        return false;
    }
    turn_stopped(*it->second, now);
    return true;
}

bool turns_matches(const std::string & id, const std::string & first) {
    const auto it = g_turns.find(id);
    return it != g_turns.end() && it->second->state != TURN_DONE && it->second->first == first;
}

bool turns_busy(const std::string & id) {
    return g_turns.count(id) > 0;
}

std::vector<std::shared_ptr<turn>> turns_all() {
    std::vector<std::shared_ptr<turn>> all;
    for (const auto & t : g_turns) {
        all.push_back(t.second);
    }
    return all;
}

void turns_leave(const std::string & id) {
    const auto it = g_turns.find(id);
    if (it != g_turns.end() && it->second->state == TURN_DONE) {
        g_turns.erase(it);
    }
}

log_context turns_actor(const std::string & id) {
    log_context actor{ log_current().origin, id };
    const auto  it = g_turns.find(id);
    if (it != g_turns.end() && it->second->state != TURN_DONE) {
        actor.turn  = it->second->first;
        actor.entry = it->second->entry;
        // what a host runs for the turn outside any action is its sender's
        if (actor.origin.source.empty()) {
            actor.origin = it->second->origin;
        }
    }
    return actor;
}
