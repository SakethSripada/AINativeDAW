#include "ScriptParts.h"
#include "base/Text.h"
#include <algorithm>
#include <map>

namespace daw::ai
{
namespace
{
void collectWords (const script::Expression& e, std::set<std::string>& words)
{
    // The object of "f.cutoff" is f.
    if (e.type == script::Expression::Type::word) words.insert (e.text.substr (0, e.text.find ('.')));
    for (auto& item : e.items) collectWords (item, words);
}

/** Every bare word that could be the name of an object made earlier in the script. */
std::set<std::string> wordsIn (const script::Statement& s)
{
    std::set<std::string> words;
    for (auto& a : s.arguments) collectWords (a.value, words);

    if (s.type == script::Statement::Type::assignment)
    {
        words.insert (s.target.object);
        collectWords (s.value, words);
    }

    return words;
}
}

std::vector<std::string> partsOf (const std::vector<script::Statement>& statements)
{
    std::vector<std::string> parts;

    for (auto& s : statements)
        if (std::find (parts.begin(), parts.end(), s.group) == parts.end())
            parts.push_back (s.group);

    if (parts.size() == 1 && parts.front().empty()) parts.clear();
    return parts;
}

Result<std::set<std::string>> withNeededParts (const std::vector<script::Statement>& statements, std::set<std::string> selected)
{
    const auto parts = partsOf (statements);

    for (auto& name : selected)
        if (std::find (parts.begin(), parts.end(), name) == parts.end())
        {
            std::string known;
            for (auto& p : parts) known += (known.empty() ? "" : ", ") + quoteText (p);
            return Error { "it has no part called " + quoteText (name) + (known.empty() ? "" : "; its parts are " + known) };
        }

    // Repeated until nothing is added, because a part that is needed may need others in turn.
    std::map<std::string, std::vector<std::size_t>> madeAt;
    for (std::size_t i = 0; i < statements.size(); ++i)
        if (! statements[i].binding.empty()) madeAt[statements[i].binding].push_back (i);

    for (bool grew = true; grew;)
    {
        grew = false;

        for (std::size_t i = statements.size(); i-- > 0;)
        {
            if (selected.count (statements[i].group) == 0) continue;

            for (auto& word : wordsIn (statements[i]))
            {
                const auto made = madeAt.find (word);
                if (made == madeAt.end()) continue;

                // A name given twice means the latest one above this line.
                for (auto line = made->second.rbegin(); line != made->second.rend(); ++line)
                    if (*line < i)
                    {
                        grew = selected.insert (statements[*line].group).second || grew;
                        break;
                    }
            }
        }
    }

    return selected;
}
}
