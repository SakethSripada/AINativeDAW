#include "AgentSetup.h"
#include "ui/theme/Surface.h"
#include "ui/theme/Text.h"

namespace daw::ui
{
namespace
{
constexpr int clientWidth = 160, placeHeight = 18;
constexpr const char* serverName = "spritzdaw";

#if JUCE_WINDOWS
constexpr const char* bridgeName = "daw-mcp.exe";
#else
constexpr const char* bridgeName = "daw-mcp";
#endif
}

AgentSetup::AgentSetup (juce::File b) : bridge (std::move (b))
{
    for (auto* c : std::initializer_list<juce::Component*> { &client, &copy, &text }) addAndMakeVisible (c);

    client.setItems ({ { (int) Client::claudeCode, "Claude Code" }, { (int) Client::codex, "Codex" }, { (int) Client::claudeDesktop, "Claude Desktop" },
                       { (int) Client::cursor, "Cursor" }, { (int) Client::other, "Another program" } });
    client.setSelected ((int) Client::claudeCode);
    client.onChange = [this] (int) { update(); };
    copy.onClick = [this] { juce::SystemClipboard::copyTextToClipboard (text.getText()); };

    text.setTitle ("What to copy");
    text.setMultiLine (true, true);
    text.setReadOnly (true);
    text.setCaretVisible (false);
    text.setFont (fontFor (TextStyle::small));
    text.setIndents (8, 5);
    for (int id : { juce::TextEditor::backgroundColourId, juce::TextEditor::outlineColourId, juce::TextEditor::focusedOutlineColourId, juce::TextEditor::shadowColourId })
        text.setColour (id, juce::Colours::transparentBlack);
    text.setColour (juce::TextEditor::textColourId, color::text);
    update();
}

juce::String AgentSetup::textFor (Client c, const juce::File& bridge)
{
    const auto path = bridge.getFullPathName();
    if (c == Client::claudeCode)    return juce::String ("claude mcp add --scope user ") + serverName + " -- \"" + path + "\"";
    if (c == Client::codex)         return juce::String ("codex mcp add ") + serverName + " -- \"" + path + "\"";
    return juce::String ("{ \"mcpServers\": { \"") + serverName + "\": { \"command\": \"" + juce::JSON::escapeString (path) + "\" } } }";
}

juce::String AgentSetup::placeFor (Client c)
{
    switch (c)
    {
        case Client::claudeCode:
        case Client::codex:             return "Run it once in a terminal";
        case Client::claudeDesktop:     return "Goes into the file that Settings > Developer > Edit Config opens";
        case Client::cursor:            return "Goes into the file mcp.json in the folder .cursor of your home folder";
        case Client::other:             break;
    }

    return "Goes into the program's settings for MCP servers";
}

juce::File AgentSetup::bridgeBeside (const juce::File& program)
{
    const auto path = program.getFullPathName();
    if (path.contains ("/AppTranslocation/") || path.startsWith ("/Volumes/")) return juce::File ("/Applications/SpritzDAW.app/Contents/MacOS").getChildFile (bridgeName);

    const auto beside = program.getSiblingFile (bridgeName);
    if (beside.existsAsFile()) return beside;

    // Not installed, but run from where it was built.
    for (auto folder = program.getParentDirectory(); ! folder.isRoot(); folder = folder.getParentDirectory())
        if (const auto built = folder.getChildFile ("mcp").getChildFile (bridgeName); built.existsAsFile()) return built;
    return beside;
}

void AgentSetup::update()
{
    text.setText (textFor (chosen(), bridge), juce::dontSendNotification);
    repaint();
}

void AgentSetup::paint (juce::Graphics& g)
{
    drawSunk (g, text.getBounds().toFloat(), size::radiusControl);
    g.setColour (color::text3);
    drawText (g, placeFor (chosen()), TextStyle::small, getLocalBounds().removeFromBottom (placeHeight));
}

void AgentSetup::resized()
{
    auto area = getLocalBounds().withTrimmedBottom (placeHeight + 2);
    auto row = area.removeFromTop (size::controlHeight);
    client.setBounds (row.removeFromLeft (clientWidth));
    copy.setBounds (row.withTrimmedLeft (8).withWidth (copy.idealWidth()));
    text.setBounds (area.withTrimmedTop (6));
}
}
