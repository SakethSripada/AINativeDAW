#include "commands/Registry.h"
#include "commands/SessionFixture.h"
#include "commands/Script.h"

/** What docs/agents.md shows can be copied. */
using namespace daw;

namespace
{
/** The scripts in it, which are the fenced blocks without a language. */
std::vector<std::string> scripts()
{
    std::vector<std::string> found;
    bool isInside = false, isScript = false;

    for (auto& line : juce::StringArray::fromLines (juce::File (DAW_AGENTS_GUIDE).loadFileAsString()))
    {
        if (line.startsWith ("```"))
        {
            isInside = ! isInside;
            isScript = isInside && line.trimEnd() == "```";
            if (isScript) found.emplace_back();
        }
        else if (isInside && isScript) found.back() += line.toStdString() + "\n";
    }

    return found;
}
}

TEST_CASE ("every script in the guide for agents can be read as it stands", "[mcp][docs]")
{
    const auto all = scripts();
    REQUIRE (all.size() >= 6);

    for (auto& text : all)
    {
        INFO (text);
        const auto statements = script::parse (text);
        if (! statements) { FAIL_CHECK (statements.error().message); continue; }

        for (auto& s : *statements)
        {
            if (s.type != script::Statement::Type::call) continue;
            INFO (s.command);
            const auto* command = commands::Registry::get().findCommand (s.command);
            if (command == nullptr) { FAIL_CHECK ("no such command"); continue; }
            for (auto& a : s.arguments)
                CHECK ((a.name.empty() || std::ranges::count (command->arguments, a.name, &commands::ArgumentInfo::name) == 1));
        }
    }
}

TEST_CASE_METHOD (test::SessionFixture, "the scripts about sounds and clips do what the guide says", "[mcp][docs]")
{
    int count = 0;
    for (auto& text : scripts())
        if (text.starts_with ("b = sound.add(") || text.starts_with ("p = clip.add("))
        {
            run (text);
            ++count;
        }

    CHECK (count == 2);
    CHECK (contains (get ("t1"), "sound=\"Pure Sub\""));
    CHECK (contains (get ("t2"), "\"Bells\""));
}
