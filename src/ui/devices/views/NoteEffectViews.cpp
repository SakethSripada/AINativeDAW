#include "NoteEffectViews.h"
#include "dsp/devices/scale/ScaleDevice.h"
#include "model/MusicalKey.h"
#include "ui/theme/Surface.h"
#include "ui/theme/Text.h"

namespace daw::ui
{
namespace
{
using Example = std::vector<commands::PlayedNote>;

Example chordFor (double beats)
{
    return { { 0, beats, 60 }, { 0, beats, 63 }, { 0, beats, 67 } };
}

Example line (double step, std::initializer_list<float> pitches)
{
    Example notes;
    for (float p : pitches) notes.push_back ({ step * (double) notes.size(), step * 0.8, p });
    return notes;
}
}

NoteEffectView::NoteEffectView (std::unique_ptr<ShownDevice> d, Example example, double beats)
    : DeviceView (std::move (d)), notes (device, std::move (example), beats)
{
    addAndMakeVisible (notes);
}

void NoteEffectView::refresh()
{
    DeviceView::refresh();
    notes.refresh();
}

void NoteEffectView::addKey()
{
    addSwitch ("follow", "Song key");
    addChoice ("root");
    addChoice ("scale");
}

void NoteEffectView::placeKey (juce::Rectangle<int> row)
{
    place ("follow", row.removeFromLeft (78));
    row.removeFromLeft (size::gap);
    place ("root", row.removeFromLeft (52));
    row.removeFromLeft (size::gap);
    place ("scale", row);
}

void NoteEffectView::setKeyUsed (bool isKeyUsed)
{
    const bool isSongs = device.isOn ("follow") && MusicalKey::parse (device.workspace.scene.key()).has_value();
    setUsed ("follow", isKeyUsed);
    for (auto* id : { "root", "scale" }) setUsed (id, isKeyUsed && ! isSongs);
}

//==============================================================================
ArpView::ArpView (std::unique_ptr<ShownDevice> d) : NoteEffectView (std::move (d), chordFor (3.9), 4)
{
    addAndMakeVisible (steps);
    addChoice ("order", "Order");
    addChoice ("rate", "Rate");
    addSwitch ("free", "Free");
    addSwitch ("hold", "Hold");
    addChoice ("restart", "Restart");
    addChoice ("velocity", "Velocity");
    addKnobs ({ { "gate", "Gate" }, { "octaves", "Octaves" }, { "swing", "Swing" }, { "loudness", "Loudness" }, { "speed", "Speed" }, { "seed", "Seed" } });
}

void ArpView::refresh()
{
    NoteEffectView::refresh();
    steps.refresh();
    const bool isFree = device.isOn ("free");
    setUsed ("rate", ! isFree);
    setUsed ("speed", isFree);
    setUsed ("loudness", device.choice ("velocity") != 0);
}

void ArpView::resized()
{
    auto area = getLocalBounds().reduced (margin);
    auto top = area.removeFromTop (size::controlHeight);
    place ("hold", top.removeFromRight (52));
    top.removeFromRight (size::gap);
    place ("free", top.removeFromRight (52));
    top.removeFromRight (10);
    shareRow (top, { "order", "rate", "restart", "velocity" }, 10);
    area.removeFromTop (6);
    placeKnobs (area.removeFromBottom (ParameterKnob::cellHeight), { "gate", "octaves", "swing", "loudness", "speed", "seed" });
    area.removeFromBottom (8);
    steps.setBounds (area.removeFromBottom (54));
    area.removeFromBottom (6);
    notes.setBounds (area);
}

//==============================================================================
ChordView::ChordView (std::unique_ptr<ShownDevice> d) : NoteEffectView (std::move (d), line (1, { 60, 65, 67, 63 }), 4)
{
    addChoice ("type", "Chord");
    addSwitch ("inKey", "In key");
    addChoice ("direction", "Strum");
    addKey();
    addKnobs ({ { "inversion", "Inversion" }, { "spread", "Spread" }, { "strum", "Strum" }, { "tilt", "Tilt" },
                { "note1", "Note 1" }, { "note2", "Note 2" }, { "note3", "Note 3" }, { "note4", "Note 4" }, { "note5", "Note 5" }, { "note6", "Note 6" } });
}

void ChordView::refresh()
{
    NoteEffectView::refresh();
    const bool isOwn = device.choice ("type") == 0;
    for (auto* id : { "note1", "note2", "note3", "note4", "note5", "note6" }) setUsed (id, isOwn);
    setUsed ("direction", device.value ("strum") > 0.0f);
    setKeyUsed (device.isOn ("inKey"));
}

void ChordView::resized()
{
    clearHeadings();
    auto area = getLocalBounds().reduced (margin);
    auto right = area.removeFromRight (210).withHeight (DeviceView::height - 2 * margin);
    area.removeFromRight (columnGap);

    auto top = area.removeFromTop (size::controlHeight);
    place ("inKey", top.removeFromRight (62));
    top.removeFromRight (size::gap);
    place ("type", top);
    area.removeFromTop (6);
    placeKnobs (area.removeFromBottom (ParameterKnob::cellHeight), { "inversion", "spread", "strum", "tilt" });
    area.removeFromBottom (8);
    notes.setBounds (area);

    placeKey (right.removeFromTop (size::controlHeight));
    right.removeFromTop (6);
    place ("direction", right.removeFromTop (size::controlHeight));
    right.removeFromTop (12);
    addHeading ("Own notes", right.removeFromTop (headingHeight));
    placeKnobs (right.removeFromTop (ParameterKnob::cellHeight), { "note1", "note2", "note3" });
    right.removeFromTop (8);
    placeKnobs (right.removeFromTop (ParameterKnob::cellHeight), { "note4", "note5", "note6" });
}

//==============================================================================
void ScaleDisplay::refresh()
{
    DeviceDisplay::refresh();
    if (const auto& now = device.workspace.scene.key(); std::exchange (key, now) != now) repaint();
}

void ScaleDisplay::draw (juce::Graphics& g)
{
    dsp::Transport song;
    if (auto* plugin = device.builtIn()) devices::setKey (song, plugin->edit);
    const auto used = dsp::keysetting::keyFor (song, device.isOn ("follow"), device.choice ("root"), device.choice ("scale"));
    const auto mode = (dsp::ScaleDevice::Mode) device.choice ("mode");
    const int steps = juce::roundToInt (value ("transpose"));

    // Two octaves of a keyboard's notes above, and the same below. Lines join what is played to what sounds.
    constexpr int first = 60, count = 25;
    const float width = (float) getWidth() / (float) count, keyHeight = 26.0f, bottom = (float) getHeight() - keyHeight - 2.0f;
    const auto keyAt = [&] (int pitch, float y) { return juce::Rectangle<float> ((float) (pitch - first) * width + 1.0f, y, width - 2.0f, keyHeight); };
    const auto isBlack = [] (int pitch) { return ((1 << (pitch % 12)) & 0b010101001010) != 0; };

    for (int pitch = first; pitch < first + count; ++pitch)
    {
        fillRounded (g, keyAt (pitch, 2.0f), isBlack (pitch) ? colour::control : colour::text2, size::radiusNote);
        const bool isIn = used.scale.contains (pitch, used.root);
        fillRounded (g, keyAt (pitch, bottom), isIn ? device.colour().interpolatedWith (colour::well, isBlack (pitch) ? 0.35f : 0.0f) : colour::line, size::radiusNote);

        auto end = dsp::ScaleDevice::fitted (pitch, used, mode);
        if (end && steps != 0) end = used.scale.stepsFrom (*end, used.root, steps);
        if (! end) continue;

        juce::Path path;
        const float x = keyAt (pitch, 0).getCentreX(), to = keyAt (*end, 0).getCentreX(), middle = (bottom + keyHeight + 2.0f) / 2;
        path.startNewSubPath (x, keyHeight + 5.0f);
        path.cubicTo (x, middle, to, middle, to, bottom - 3.0f);
        g.setColour (isIn ? device.colour() : colour::text2);
        g.strokePath (path, juce::PathStrokeType (1.5f));
    }

    g.setColour (colour::ink);
    if (width >= 14.0f)
        for (int pitch = first; pitch < first + count; ++pitch)
            if (pitch % 12 == used.root) drawText (g, pitchName (pitch).dropLastCharacters (1), TextStyle::tight, keyAt (pitch, bottom).toNearestInt(), juce::Justification::centred);
}

ScaleView::ScaleView (std::unique_ptr<ShownDevice> d) : NoteEffectView (std::move (d), {}, 1)
{
    notes.setVisible (false);
    addAndMakeVisible (map);
    addKey();
    addChoice ("mode", "Other notes");
    addKnobs ({ { "transpose", "Transpose" } });
}

void ScaleView::refresh()
{
    DeviceView::refresh();
    map.refresh();
    setKeyUsed (true);
}

void ScaleView::resized()
{
    auto area = getLocalBounds().reduced (margin);
    placeKey (area.removeFromTop (size::controlHeight).withWidth (290));
    area.removeFromTop (6);
    auto last = area.removeFromBottom (ParameterKnob::cellHeight);
    place ("transpose", last.removeFromRight (72));
    last.removeFromRight (10);
    place ("mode", last.withHeight (size::controlHeight).withWidth (190));
    area.removeFromBottom (8);
    map.setBounds (area);
}

//==============================================================================
HumaniseView::HumaniseView (std::unique_ptr<ShownDevice> d) : NoteEffectView (std::move (d), line (0.25, { 60, 63, 60, 67, 60, 63, 60, 68 }), 2)
{
    addKnobs ({ { "time", "Time" }, { "velocity", "Velocity" }, { "length", "Length" }, { "drift", "Drift" }, { "chance", "Chance" }, { "seed", "Seed" } });
}

void HumaniseView::resized()
{
    auto area = getLocalBounds().reduced (margin);
    placeKnobs (area.removeFromBottom (ParameterKnob::cellHeight), { "time", "velocity", "length", "drift", "chance", "seed" });
    area.removeFromBottom (8);
    notes.setBounds (area);
}

//==============================================================================
NoteEchoView::NoteEchoView (std::unique_ptr<ShownDevice> d) : NoteEffectView (std::move (d), { { 0, 0.4, 60 } }, 4)
{
    addChoice ("time", "Time");
    addSwitch ("inKey", "In key");
    addKey();
    addKnobs ({ { "repeats", "Repeats" }, { "pitch", "Pitch" }, { "velocity", "Velocity" }, { "length", "Length" } });
}

void NoteEchoView::refresh()
{
    NoteEffectView::refresh();
    setKeyUsed (device.isOn ("inKey"));
}

void NoteEchoView::resized()
{
    auto area = getLocalBounds().reduced (margin);
    auto top = area.removeFromTop (size::controlHeight);
    place ("time", top.removeFromLeft (110));
    top.removeFromLeft (10);
    place ("inKey", top.removeFromLeft (62));
    top.removeFromLeft (size::gap);
    placeKey (top);
    area.removeFromTop (6);
    placeKnobs (area.removeFromBottom (ParameterKnob::cellHeight), { "repeats", "pitch", "velocity", "length" });
    area.removeFromBottom (8);
    notes.setBounds (area);
}
}
