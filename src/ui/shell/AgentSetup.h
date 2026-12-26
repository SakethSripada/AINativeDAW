#pragma once

#include "ui/controls/Button.h"
#include "ui/controls/Choice.h"

namespace daw::ui
{
/** What makes an agent's program find the application: the command to run or the text to paste, ready to copy. */
class AgentSetup final : public juce::Component
{
public:
    enum class Client { claudeCode = 1, codex, claudeDesktop, cursor, other };

    static constexpr int height = 104;

    /** `bridge` is the program that the agent's one starts. */
    explicit AgentSetup (juce::File bridge);

    static juce::String textFor (Client, const juce::File& bridge);
    /** Where the text goes. */
    static juce::String placeFor (Client);

    /** Beside the running program, or where that will be: a Mac runs one that was just downloaded from a passing folder. */
    static juce::File bridgeBeside (const juce::File& program);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    const juce::File bridge;
    Dropdown client { "Program" };
    Button copy { "Copy what is shown", Icon::copy, "Copy", Button::Face::solid };
    juce::TextEditor text;

    Client chosen() const       { return (Client) client.getSelected(); }
    void update();
};
}
