#pragma once
// prompts-page.h: what a model reads of the page, from the prompts.json of
// the page, which whoever hosts these texts embeds, the server and the page
// alike: its config tool, the texts of the compaction, of a scheduled
// message and of a message sent from another conversation; a {mark} of a
// description stands for what only whoever runs knows

#include <string>
#include <utility>
#include <vector>

using prompt_marks = std::vector<std::pair<std::string, std::string>>;

// a text, each {mark} of it replaced by its value
std::string prompts_marked(std::string text, const prompt_marks & marks);

// the prompts.json of the page, as whoever hosts these texts embeds it
std::string prompts_page_json();

// the description of the config tool of the page, as the agent of the page
// reads it, or as the one of the server its pages are attached to does
std::string prompts_page_description(bool attached);

// the JSON schema of the arguments of the config tool of the page
std::string prompts_page_input();

// a text of the compaction of a history: ask, what a summary asks the model,
// or summary, the text a summary is read in, {summary} standing for it
std::string prompts_compaction(const std::string & name);

// a scheduled message as the model reads it, its text behind the moment it was
// set for
std::string prompts_scheduled(const std::string & moment, const std::string & text);

// a message another conversation sent as the model reads it, its
// text behind the id to answer, and what the call that copies a conversation
// answers in the copy
std::string prompts_sent(const std::string & id, const std::string & text);
std::string prompts_copy();
