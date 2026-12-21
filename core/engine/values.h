#pragma once
// values.h: the layers of the configuration and how a module reads them

#include "engine/engine.h"
#include "engine/text.h"

#include <map>
#include <set>

// a layer of the configuration: every stored key it holds, with its value,
// or none where it takes back the value the layers below give, as IOS keeps
// no ip http server
using layer = std::map<std::string, std::optional<std::string>>;

// the layers below the one a batch moves, the first that holds a key giving
// it: last the factory configuration the host embeds, and before it, for a
// host that has one, the configuration of its site
std::vector<layer> & layers_below();

// whether the host gave the configuration of a site: it then has an address
// of its own, which a url may be relative to
bool site_given();

// a configuration as a module reads it: a layer over those below, then the
// reset value of the key, which a layer that takes a key back gives at once
struct reader : engine_reader {
    const layer & over;

    explicit reader(const layer & l) : over(l) {}

    std::optional<std::string> get(const std::string & key, const std::string & item) const override;
    std::optional<std::string> reveal(const std::string & key, const std::string & item) const override;
    std::vector<std::string>   names(const std::string & module) const override;
};

// whether the layers below give a stored key a value, the only keys a layer
// takes back
bool below_holds(const std::string & s);

// a layer with what the site of the host sets below it, as one layer over the
// factory configuration: the configuration of a site shows as what its user
// set themselves
layer over_factory(const layer & l);

// the lines of a layer, sorted, a key taken back as its no line; secrets in
// view only when they are to be written
words_t layer_lines(const layer & l, bool secrets);

// what a change does, line by line: the old line after -, the new one after +,
// every value resolved through the layers, a register existing while some
// layer names its item; a secret replaced by another reads as one line, its
// values out of view
words_t diff(const layer & from, const layer & to);

// the stored keys whose value differs between two layers
std::set<std::string> changed(const layer & a, const layer & b);
