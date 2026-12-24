#pragma once

#include "commands/Session.h"

namespace daw::test
{
/** One plugin in a song of its own. */
class PluginCheck
{
public:
    PluginCheck (te::Engine&, const juce::PluginDescription&);

    void run();
    void runWindow();

    const std::vector<std::string>& failures() const        { return failed; }

    /** Name, format, and what was measured, on one line. */
    std::string summary() const                             { return about; }

private:
    te::Engine& engine;
    const juce::PluginDescription plugin;
    std::unique_ptr<commands::Session> session;
    std::vector<std::string> failed;
    std::string about;

    void expect (bool isTrue, const std::string& what);
    std::string ask (const commands::Session&, const std::string& query) const;
    bool apply (const std::string& script);
    te::ExternalPlugin* external (const commands::Session&) const;

    using Audio = juce::AudioBuffer<float>;
    Audio render (const commands::Session&);
    void compare (const std::vector<std::pair<std::string, std::string>>& before, const std::vector<std::pair<std::string, std::string>>& after, const std::string& where);
    std::vector<std::pair<std::string, std::string>> values (const commands::Session&, int device) const;

    void checkParameters();
    void checkUndo();
    void checkState();
    void checkSound();
    void checkBypass();
    void checkCopy();
};
}
