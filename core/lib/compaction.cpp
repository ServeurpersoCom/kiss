// compaction.cpp: the compaction of a history, which the page runs too

#include "lib/compaction.h"

#include "lib/prompts-page.h"

#include <algorithm>
#include <cstring>
#include <string>

// where the summary goes in the text the model reads it in
static const char * const SUMMARY = "{summary}";

// a step by where it sits: a user message, or one round of an assistant turn,
// none for a user message
struct step_t {
    size_t                message = 0;
    std::optional<size_t> round;
};

// what the model reads of a history: the last summary, none before the first,
// and the steps after it, the kept ones before it first
struct view_t {
    std::optional<std::string> summary;
    std::vector<step_t>        steps;
};

// every step of a history in order, a summary or a cli message being none
static std::vector<step_t> every(const std::vector<const conversation_entry *> & history) {
    std::vector<step_t> out;
    for (size_t m = 0; m < history.size(); m++) {
        if (history[m]->role == ROLE_USER) {
            out.push_back({ m, std::nullopt });
        }
        if (history[m]->role != ROLE_ASSISTANT) {
            continue;
        }
        for (size_t r = 0; r < history[m]->rounds.size(); r++) {
            if (!history[m]->rounds[r].kept) {
                out.push_back({ m, r });
            }
        }
    }
    return out;
}

// the steps the model reads: those after the last summary, behind the kept
// steps right before it
static view_t view(const std::vector<const conversation_entry *> & history) {
    const std::vector<step_t> all = every(history);
    for (size_t m = history.size(); m-- > 0;) {
        if (history[m]->role != ROLE_ASSISTANT) {
            continue;
        }
        for (size_t r = history[m]->rounds.size(); r-- > 0;) {
            const conversation_round & round = history[m]->rounds[r];
            if (!round.kept) {
                continue;
            }
            const auto   after = std::find_if(all.begin(), all.end(), [&](const step_t & s) {
                return s.message > m || (s.message == m && s.round && *s.round > r);
            });
            const size_t at    = (size_t) (after - all.begin());
            const size_t from  = at - std::min(at, (size_t) *round.kept);
            return { round.text, std::vector<step_t>(all.begin() + (std::ptrdiff_t) from, all.end()) };
        }
    }
    return { std::nullopt, all };
}

// the history a view reads as: the summary as a user message, then the steps,
// a scheduled message behind the moment it was set for, a message sent from
// another conversation behind the id of that conversation, the same at every
// request so its endpoint reuses what it cached, the rounds of one turn in a
// row as one assistant message
static std::vector<conversation_message> render(const std::vector<const conversation_entry *> & history,
                                                const view_t &                                  v) {
    std::vector<conversation_message> out;
    if (v.summary) {
        conversation_message summary;
        summary.text    = prompts_compaction("summary");
        const size_t at = summary.text.find(SUMMARY);
        summary.text.replace(at, std::strlen(SUMMARY), *v.summary);
        out.push_back(summary);
    }
    // the turn whose rounds the last assistant message holds, none after
    // another message
    std::optional<size_t> turn;
    for (const step_t & s : v.steps) {
        const conversation_entry & m = *history[s.message];
        if (m.role != ROLE_ASSISTANT) {
            out.push_back({ m.role,
                            !m.scheduled.empty() ? prompts_scheduled(m.scheduled, m.text) :
                            !m.from.empty()      ? prompts_sent(conversation_shown(m.from), m.text) :
                                                   m.text,
                            {} });
            turn.reset();
            continue;
        }
        if (turn != s.message) {
            out.push_back({ ROLE_ASSISTANT, "", {} });
            turn = s.message;
        }
        out.back().rounds.push_back(&m.rounds[*s.round]);
    }
    return out;
}

std::vector<conversation_message> compaction_compacted(const std::vector<const conversation_entry *> & history) {
    return render(history, view(history));
}

std::optional<compaction_fold> compaction_folding(const std::vector<const conversation_entry *> & history,
                                                  int                                             preserve) {
    const view_t v      = view(history);
    const int    folded = (int) v.steps.size() - preserve;
    if (folded < 1) {
        return std::nullopt;
    }
    view_t part = v;
    part.steps.resize((size_t) folded);
    compaction_fold      out{ render(history, part), preserve };
    conversation_message ask;
    ask.text = prompts_compaction("ask");
    out.messages.push_back(ask);
    return out;
}
