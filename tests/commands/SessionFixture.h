#pragma once

#include "EngineFixture.h"
#include "PendingMessages.h"
#include "commands/Query.h"

namespace daw::test
{
/** A session on an empty project, with shorthand for running scripts and reading. */
struct SessionFixture : EngineFixture
{
    commands::Session session { newProject() };

    commands::Session::Outcome run (const std::string& script, commands::Session::ScriptOptions options = {})
    {
        auto outcome = session.run (script, options);
        if (! outcome) FAIL (outcome.error().message);
        return *outcome;
    }

    std::string errorFrom (const std::string& script, commands::Session::ScriptOptions options = {})
    {
        const auto before = state();
        const auto outcome = session.run (script, options);
        REQUIRE (! outcome);
        CHECK (state() == before);
        return outcome.error().message;
    }

    std::string get (const std::string& query)
    {
        const auto text = commands::read (session, query);
        if (! text) FAIL (text.error().message);
        return text->substr (text->find ('\n') + 1);
    }

    /** Only the value of a property. */
    std::string valueOf (const std::string& property)
    {
        const auto text = get (property);
        return text.substr (text.find ('=') + 1);
    }

    /** The project as saved, without the counters and the time, which never go back. */
    static juce::ValueTree saved (const Project& project)
    {
        auto copy = project.edit().state.createCopy();
        copy.removeChild (copy.getChildWithName (ids::project), nullptr);
        copy.removeProperty (te::IDs::lastSignificantChange, nullptr);
        return copy;
    }

    /** Runs what the engine puts off, such as writing values back into the project. */
    static void runMessages (int milliseconds = 60)
    {
        for (const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) milliseconds; juce::Time::getMillisecondCounter() < end; juce::Thread::sleep (1))
            handlePendingMessages();
    }

    /** What would be saved now. */
    juce::ValueTree flushed()
    {
        session.project().edit().flushState();
        return saved (session.project()).createCopy();
    }

    juce::String state()        { return saved (session.project()).toXmlString(); }

    static std::string firstDifference (const juce::ValueTree& a, const juce::ValueTree& b)
    {
        if (a.getType() != b.getType()) return (a.getType() + " <> " + b.getType()).toStdString();

        for (auto [x, y] : { std::pair (a, b), std::pair (b, a) })
            for (int i = 0; i < x.getNumProperties(); ++i)
                if (const auto name = x.getPropertyName (i); x[name] != y[name])
                    return (a.getType() + "." + name + ": " + a[name].toString() + " <> " + b[name].toString()).toStdString();

        if (a.getNumChildren() != b.getNumChildren()) return (a.getType() + " has a different number of children").toStdString();

        for (int i = 0; i < a.getNumChildren(); ++i)
            if (auto difference = firstDifference (a.getChild (i), b.getChild (i)); ! difference.empty())
                return difference;

        return {};
    }

    static bool contains (const std::string& text, const char* part)     { return text.find (part) != std::string::npos; }
};
}
