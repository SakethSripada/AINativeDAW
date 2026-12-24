#include "Script.h"
#include <algorithm>
#include <cctype>

namespace daw::script
{
namespace
{
class LineParser
{
public:
    explicit LineParser (std::string_view text) : rest (text) {}

    Result<Statement> parse()
    {
        Statement s;
        const auto first = takeName();
        const auto dot = nameDot;
        if (first.empty()) return Error { "expected a command or an assignment, e.g. t3.vol = -4" };

        if (peek() == '(')
        {
            const auto inside = takeBrackets();
            if (! inside) return inside.error();

            if (take ('.'))                                     // tracks(...).vol = 1
            {
                s.target = { first, *inside, true, takeName() };
                return parseAssignment (std::move (s));
            }

            return parseCall (std::move (s), first, *inside);
        }

        skipSpaces();

        if (peek() == '=' && rest.size() > 1)
        {
            const auto saved = rest;
            take ('=');
            const auto command = takeName();

            if (peek() == '(' && ! hadQuotes)                   // k = track.add(...)
            {
                if (first.find ('.') != std::string::npos)
                    return Error { "a name for a new object can't contain a dot: '" + first + "'" };

                const auto inside = takeBrackets();
                if (! inside) return inside.error();
                s.binding = first;
                return parseCall (std::move (s), command, *inside);
            }

            rest = saved;
        }

        if (dot != std::string::npos)
        {
            s.target.object = first.substr (0, dot);
            s.target.property = first.substr (dot + 1);
            return parseAssignment (std::move (s));
        }

        return Error { "expected 'object.property = value' or 'command(...)', got '" + first + "'" };
    }

private:
    std::string_view rest;
    bool hadQuotes = false;
    std::size_t nameDot = std::string::npos;        // where the object ends in the last name taken

    char peek() const               { return rest.empty() ? 0 : rest.front(); }
    void skipSpaces()               { while (! rest.empty() && std::isspace ((unsigned char) rest.front())) rest.remove_prefix (1); }

    bool take (char c)
    {
        skipSpaces();
        if (peek() != c) return false;
        rest.remove_prefix (1);
        return true;
    }

    std::string takeQuoted()
    {
        const char quote = rest.front();
        rest.remove_prefix (1);
        std::string text;

        while (! rest.empty() && rest.front() != quote)
        {
            // Only before a quote or another backslash, so that Windows paths can be written as they are.
            if (rest.front() == '\\' && rest.size() > 1 && std::string_view ("\"'\\").find (rest[1]) != std::string_view::npos) rest.remove_prefix (1);
            text += rest.front();
            rest.remove_prefix (1);
        }

        if (! rest.empty()) rest.remove_prefix (1);
        return text;
    }

    /** t3.vol, "Lead Vox".vol, d7."Filter 1 Freq" or t1/kick. */
    std::string takeName()
    {
        skipSpaces();
        hadQuotes = false;
        nameDot = std::string::npos;
        std::string name;

        while (! rest.empty())
        {
            const char c = rest.front();

            if (c == '\'' || c == '"')
            {
                name += takeQuoted();
                hadQuotes = true;
            }
            else if (std::isalnum ((unsigned char) c) || c == '_' || c == '.' || c == '#' || c == '/' || (unsigned char) c >= 0x80)
            {
                // Dots inside quotes belong to the name, and later ones to the property: d2.b1.freq.
                if (c == '.' && nameDot == std::string::npos) nameDot = name.size();
                name += c;
                rest.remove_prefix (1);
            }
            else
            {
                break;
            }
        }

        return name;
    }

    /** Takes "( ... )" and returns what is inside. */
    Result<std::string> takeBrackets()
    {
        int depth = 0;
        char quote = 0;

        for (std::size_t i = 0; i < rest.size(); ++i)
        {
            const char c = rest[i];

            if (quote != 0)
            {
                if (c == '\\') ++i;
                else if (c == quote) quote = 0;
            }
            else if (c == '\'' || c == '"')     quote = c;
            else if (c == '(' || c == '[')      ++depth;
            else if (c == ')' || c == ']')
            {
                if (--depth == 0)
                {
                    std::string inside (rest.substr (1, i - 1));
                    rest.remove_prefix (i + 1);
                    return inside;
                }
            }
        }

        return Error { quote != 0 ? "a quote is never closed" : "a bracket is never closed" };
    }

    Result<Expression> takeExpression (int depth = 0)
    {
        skipSpaces();
        Expression e;
        if (depth > 8) return Error { "lists are nested too deeply" };

        if (rest.empty())
            return Error { "a value is missing" };

        if (peek() == '\'' || peek() == '"')
        {
            e.type = Expression::Type::text;
            e.text = takeQuoted();
            return e;
        }

        if (take ('['))
        {
            e.type = Expression::Type::list;
            if (take (']')) return e;

            do
            {
                auto item = takeExpression (depth + 1);
                if (! item) return item.error();
                e.items.push_back (std::move (*item));
            }
            while (take (','));

            if (! take (']')) return Error { "a list is never closed" };
            return e;
        }

        while (! rest.empty() && rest.front() != ',' && rest.front() != ']' && ! std::isspace ((unsigned char) rest.front()))
        {
            // d7.'Filter 1 Freq', as on the left of an assignment.
            if (e.text.ends_with ('.') && (peek() == '\'' || peek() == '"'))
            {
                e.text += takeQuoted();
                continue;
            }

            e.text += rest.front();
            rest.remove_prefix (1);
        }

        if (e.text.empty()) return Error { "a value is missing" };
        return e;
    }

    Result<Statement> parseCall (Statement s, std::string command, const std::string& inside)
    {
        skipSpaces();
        if (! rest.empty()) return Error { "unexpected '" + std::string (rest) + "' after the closing bracket" };

        s.type = Statement::Type::call;
        s.command = std::move (command);
        LineParser arguments (inside);
        arguments.skipSpaces();

        while (! arguments.rest.empty())
        {
            Argument a;
            const auto saved = arguments.rest;
            auto name = arguments.takeName();

            if (! name.empty() && ! arguments.hadQuotes && arguments.take ('='))
                a.name = std::move (name);
            else
                arguments.rest = saved;

            auto value = arguments.takeExpression();
            if (! value) return value.error();
            a.value = std::move (*value);

            if (a.name.empty() && ! s.arguments.empty() && ! s.arguments.back().name.empty())
                return Error { "'" + a.value.text + "' needs a name, because the argument before it has one" };

            s.arguments.push_back (std::move (a));
            arguments.skipSpaces();

            if (! arguments.rest.empty() && ! arguments.take (','))
                return Error { "expected a comma before '" + std::string (arguments.rest) + "'" };

            arguments.skipSpaces();
        }

        return s;
    }

    Result<Statement> parseAssignment (Statement s)
    {
        s.type = Statement::Type::assignment;
        skipSpaces();

        if (peek() == '+' || peek() == '-' || peek() == '*')
        {
            s.operation = peek();
            rest.remove_prefix (1);
        }

        if (! take ('=')) return Error { "expected = after '" + s.target.property + "'" };
        auto value = takeExpression();
        if (! value) return value.error();
        s.value = std::move (*value);

        skipSpaces();
        if (! rest.empty()) return Error { "unexpected '" + std::string (rest) + "'; put text with spaces in quotes" };
        return s;
    }
};

struct SourceLine { std::string_view text; int number; };

/** Whether a # starts a comment here: "a.vol = -4  # louder". Notes and colors have theirs right before
    something, as in F# and #e06c4f. */
bool startsComment (std::string_view script, std::size_t at)
{
    const auto isSpace = [&] (std::size_t i) { return std::isspace ((unsigned char) script[i]) != 0; };
    return script[at] == '#' && at > 0 && isSpace (at - 1) && (at + 1 == script.size() || isSpace (at + 1));
}

/** Splits at line ends and semicolons that aren't inside quotes or brackets, and before comments. */
std::vector<SourceLine> splitLines (std::string_view script)
{
    std::vector<SourceLine> lines;
    std::size_t start = 0;
    int number = 1, startNumber = 1, depth = 0;
    char quote = 0;
    bool comment = false;

    for (std::size_t i = 0; i <= script.size(); ++i)
    {
        const char c = i < script.size() ? script[i] : '\n';
        const bool atEnd = i == script.size();

        if (comment)                            { if (c != '\n') continue; comment = false; }
        else if (quote != 0 && ! atEnd)
        {
            if (c == '\\') ++i;
            else if (c == quote) quote = 0;
            else if (c == '\n') ++number;
            continue;
        }
        else if (c == '\'' || c == '"')         { quote = c; continue; }
        else if (c == '#' && script.substr (start, i - start).find_first_not_of (" \t\r") == std::string_view::npos) { comment = true; continue; }
        else if (! atEnd && depth == 0 && startsComment (script, i))
        {
            lines.push_back ({ script.substr (start, i - start), startNumber });
            start = i;
            comment = true;
            continue;
        }
        else if (c == '(' || c == '[')          { ++depth; continue; }
        else if (c == ')' || c == ']')          { --depth; continue; }

        if (! atEnd && ((c != '\n' && c != ';') || depth > 0))
        {
            if (c == '\n') ++number;
            continue;
        }

        lines.push_back ({ script.substr (std::min (start, script.size()), i - start), startNumber });
        if (c == '\n') ++number;
        start = i + 1;
        startNumber = number;
        depth = 0;
    }

    return lines;
}

std::string_view trimmed (std::string_view s)
{
    while (! s.empty() && std::isspace ((unsigned char) s.front())) s.remove_prefix (1);
    while (! s.empty() && std::isspace ((unsigned char) s.back()))  s.remove_suffix (1);
    return s;
}
}

Result<std::vector<Statement>> parse (std::string_view script)
{
    std::vector<Statement> statements;
    std::string errors, group;

    for (auto& line : splitLines (script))
    {
        const auto text = trimmed (line.text);
        if (text.empty()) continue;

        if (text.front() == '#')
        {
            if (text.starts_with ("##")) group = trimmed (text.substr (2));
            continue;
        }

        auto statement = LineParser (text).parse();

        if (statement)
        {
            statement->line = line.number;
            statement->group = group;
            statements.push_back (std::move (*statement));
        }
        else
        {
            errors += (errors.empty() ? "" : "\n") + std::string ("line ") + std::to_string (line.number) + ": " + statement.error().message;
        }
    }

    if (! errors.empty()) return Error { errors };
    return statements;
}
}
