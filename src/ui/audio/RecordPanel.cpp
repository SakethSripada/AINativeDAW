#include "RecordPanel.h"
#include "commands/TrackSound.h"
#include "engine/AudioDevice.h"

namespace daw::ui
{
RecordPanel::RecordPanel (Workspace& w) : workspace (w)
{
    addAndMakeVisible (record);
    record.onClick = [this] { workspace.recording.toggle(); };
    workspace.addListener (this);
    workspace.clock.add (*this);
    update();
}

RecordPanel::~RecordPanel()
{
    workspace.clock.remove (*this);
    workspace.removeListener (this);
}

int RecordPanel::trackIn (const Workspace& w)
{
    const int number = w.selection.track();
    const auto* track = w.session.project().track (number);
    if (track == nullptr) return 0;
    const auto kind = commands::kindOf (w.session.project(), *track);
    const bool isForSound = kind == commands::TrackKind::audio || (kind == commands::TrackKind::empty && w.recording.sourceOf (number).isNotEmpty());
    return isForSound ? number : 0;
}

bool RecordPanel::hearsSpeakers (const juce::String& input, const juce::String& output)
{
    const auto isBuiltIn = [] (const juce::String& name) { return name.containsIgnoreCase ("MacBook") || name.containsIgnoreCase ("iMac") || name.containsIgnoreCase ("Built-in") || name.containsIgnoreCase ("Internal"); };
    return isBuiltIn (input) && isBuiltIn (output) && ! output.containsIgnoreCase ("headphone");
}

juce::String RecordPanel::inputName() const
{
    const auto source = workspace.recording.sourceOf (trackIn (workspace));
    for (auto& input : workspace.recording.audioInputs()) if (input.id == source) return input.name;
    return {};
}

juce::String RecordPanel::advice() const
{
    const auto name = inputName();
    if (level.isTooLoud()) return "Too loud. Turn the microphone down or move back";
    if (quietFor >= patience) return "No signal from " + (name.isEmpty() ? juce::String ("the input") : name);
    if (hearsSpeakers (name, audioDeviceStatus (workspace.session.project().edit().engine).name)) return "Use headphones, or the microphone hears the song too";
    return {};
}

//==============================================================================
void RecordPanel::update()
{
    const bool isRecording = workspace.recording.isRecording();
    record.setLabel (isRecording ? "Stop" : "Record");
    record.setIcon (isRecording ? Icon::stop : Icon::record);
    record.setToggleState (true, juce::dontSendNotification);
    resized();
    repaint();
}

void RecordPanel::visibilityChanged()
{
    level = {};
    quietFor = 0;
    said.clear();
    if (! isVisible()) workspace.recording.stopLevels();
}

void RecordPanel::setLevel (float gain)
{
    if (level.rise (gain)) repaint (meterArea());
}

void RecordPanel::frame (double seconds)
{
    const double passed = juce::jlimit (0.0, 0.2, seconds - std::exchange (lastFrame, seconds));
    if (! isShowing()) return;
    const int track = trackIn (workspace);
    if (! workspace.recording.isArmed (track)) return;

    if (level.fall ((float) passed)) repaint (meterArea());
    const auto now = workspace.recording.audioLevels();
    if (const auto here = now.find (workspace.recording.sourceOf (track)); here != now.end()) setLevel (here->second);
    quietFor = level.isHeard() ? 0.0 : quietFor + passed;
    if (const auto words = advice(); std::exchange (said, words) != words) repaint();
}

//==============================================================================
juce::Rectangle<int> RecordPanel::meterArea() const     { return getLocalBounds().withSizeKeepingCentre (juce::jmin (360, getWidth() - 2 * size::inset), 12).translated (0, -18); }

void RecordPanel::resized()                             { record.setBounds (getLocalBounds().withSizeKeepingCentre (record.idealWidth(), size::controlHeight).translated (0, 18)); }

void RecordPanel::paint (juce::Graphics& g)
{
    g.fillAll (color::panel);
    const auto* track = workspace.scene.track (trackIn (workspace));
    if (track == nullptr) return;

    const auto line = [&] (int y) { return getLocalBounds().withHeight (18).withY (getHeight() / 2 + y).reduced (size::inset, 0); };
    const auto name = inputName();
    g.setColour (color::text);
    drawText (g, name.isEmpty() ? track->name : track->name + "  from  " + name, TextStyle::body, line (-56), juce::Justification::centred);
    level.paint (g, meterArea());
    g.setColour (color::text2);
    drawText (g, workspace.recording.isRecording() ? "or press Space" : "or press R", TextStyle::small, line (38), juce::Justification::centred);
    g.setColour (level.isTooLoud() ? color::meterHigh : color::text2);
    drawText (g, said, TextStyle::small, line (62), juce::Justification::centred);
}
}
