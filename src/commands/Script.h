#pragma once

#include "base/Result.h"
#include <string>
#include <string_view>
#include <utility>
#include <vector>

/** The text form of commands. A script is a list of calls and assignments:

        ## drums
        k = track.add('Kick')
        k.vol = -4dB
        clip.add(k, at=1, len=4bar, notes='1 2.75 | 1 2.5')
        tracks(name~'hat').vol -= 2

    It has no loops or conditions, so all of it can be checked before any of it runs. */
namespace daw::script
{
struct Expression
{
    enum class Type { word, text, list };       // a bare word or number; a quoted string; [a, b]

    Type type = Type::word;
    std::string text;
    std::vector<Expression> items;
};

struct Argument
{
    std::string name;                           // empty when given by position
    Expression value;
};

/** What an assignment changes: an object, or every object matching a filter. */
struct Target
{
    std::string object;                         // "t3", "Lead Vox", or "tracks" when there is a filter
    std::string filter;
    bool isSelection = false;
    std::string property;
};

struct Statement
{
    enum class Type { call, assignment };

    Type type = Type::call;
    int line = 1;
    std::string group;                          // the "## title" above it

    std::string binding;                        // call: the name its result is given
    std::string command;
    std::vector<Argument> arguments;

    Target target;                              // assignment
    char operation = '=';                       // or + - * for += -= *=
    Expression value;
};

/** Reads the whole script. The error lists every line that can't be read. */
Result<std::vector<Statement>> parse (std::string_view);
}
