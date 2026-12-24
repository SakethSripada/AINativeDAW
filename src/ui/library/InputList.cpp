#include "InputList.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
namespace
{
constexpr float silence = -60.0f, fallPerSecond = 40.0f, isHeard = -40.0f;
}

InputList::InputList (Workspace& w) : workspace (w)
{
    addChildComponent (empty);
    workspace.clock.add (*this);
}

InputList::~InputList()
{
    close();
    workspace.clock.remove (*this);
}

void InputList::open()
{
    if (std::exchange (isOpen, true)) return;
    if (workspace.recording.audioInputs().empty()) (void) workspace.recording.openAudioInputs();
    show (workspace.recording.audioInputs());
}

void InputList::close()
{
    if (std::exchange (isOpen, false)) workspace.recording.stopLevels();
}

void InputList::show (std::vector<recording::AudioInput> all)
{
    inputs = std::move (all);
    levels.assign (inputs.size(), silence);
    selected = inputs.empty() ? -1 : 0;
    empty.setVisible (false);

    if (inputs.empty())
    {
        const bool isMac = (juce::SystemStats::getOperatingSystemType() & juce::SystemStats::MacOSX) != 0;
        const auto reason = isMac ? "No microphone. macOS may not let this program use it" : "No microphone or audio input was found";
        if (isMac) empty.show (reason, "Open the system's settings", [] { juce::URL ("x-apple.systempreferences:com.apple.preference.security?Privacy_Microphone").launchInDefaultBrowser(); });
        else       empty.show (reason, "Look again", [this] { isOpen = false; open(); });
    }

    repaint();
    if (onChoose) onChoose();
}

void InputList::choose (int row)
{
    if (row < 0 || row >= (int) inputs.size() || std::exchange (selected, row) == row) return;
    repaint();
    if (onChoose) onChoose();
}

void InputList::setLevel (int row, float gain)
{
    auto& shown = levels[(std::size_t) row];
    const float now = std::max (shown, juce::Decibels::gainToDecibels (gain, silence));
    if (std::exchange (shown, now) != now) repaint (meterArea (row).expanded (90, 8));
}

void InputList::frame (double seconds)
{
    const float passed = (float) juce::jlimit (0.0, 0.2, seconds - std::exchange (lastFrame, seconds));
    if (! isOpen || inputs.empty() || ! isShowing()) return;

    for (std::size_t i = 0; i < levels.size(); ++i)
        if (levels[i] > silence) { levels[i] = std::max (silence, levels[i] - passed * fallPerSecond); repaint (meterArea ((int) i).expanded (90, 8)); }

    const auto now = workspace.recording.audioLevels();
    for (std::size_t i = 0; i < inputs.size(); ++i) if (const auto level = now.find (inputs[i].id); level != now.end()) setLevel ((int) i, level->second);
}

void InputList::mouseDown (const juce::MouseEvent& e)           { choose (e.y / rowHeight); }

void InputList::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.y / rowHeight == selected && onAdd && chosen() != nullptr) onAdd (recording::AudioInput (*chosen()));
}

void InputList::paint (juce::Graphics& g)
{
    for (int i = 0; i < (int) inputs.size(); ++i)
    {
        const auto plate = rowArea (i).reduced (4, 2);
        const float level = levels[(std::size_t) i];
        if (i == selected) drawRaised (g, plate.toFloat(), shade::row, size::radiusControl);

        auto area = plate.reduced (10, 0);
        g.setColour (level > isHeard ? color::record : color::text2);
        drawIcon (g, Icon::mic, area.removeFromLeft (18).toFloat(), 16.0f);
        area.removeFromLeft (8);
        const auto meter = meterArea (i);
        const auto word = level > -1.0f ? "Too loud" : level > isHeard ? "Signal" : "";
        g.setColour (level > -1.0f ? color::meterHigh : color::text2);
        drawText (g, word, TextStyle::small, meter.withX (meter.getX() - 64).withWidth (56).expanded (0, 6), juce::Justification::centredRight);
        g.setColour (color::text);
        drawText (g, inputs[(std::size_t) i].name, i == selected ? TextStyle::strong : TextStyle::body, area.withRight (meter.getX() - 68));

        fillRounded (g, meter.toFloat(), color::deep, 4.0f);
        if (level > silence) fillRounded (g, meter.toFloat().withWidth (juce::jmax (8.0f, (float) meter.getWidth() * (1.0f - level / silence))), level > -1.0f ? color::meterHigh : level > -9.0f ? color::meterMid : color::meterLow, 4.0f);
    }
}

Hint InputList::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    const int row = p.y / rowHeight;
    return row < (int) inputs.size() ? Hint { inputs[(std::size_t) row].name, { { "Double click", "Add a track that records it" } } } : Hint();
}
}
