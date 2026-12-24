#include "TuneView.h"
#include "devices/SongKey.h"
#include "model/MusicalKey.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
using dsp::TuneDevice;

namespace
{
constexpr const char* noteIds[] { "noteC", "noteCs", "noteD", "noteDs", "noteE", "noteF", "noteFs", "noteG", "noteGs", "noteA", "noteAs", "noteB" };

bool isBlack (int note)                 { return ((0b010101001010 >> ((note + 1200) % 12)) & 1) != 0; }
juce::String nameOf (int note)          { return pitchName (note).retainCharacters (juce::String::fromUTF8 ("ABCDEFG#b\xe2\x99\xaf\xe2\x99\xad")); }
}

int notesOfKey (const ShownDevice& device)
{
    dsp::Transport song;
    if (auto* plugin = device.builtIn()) devices::setKey (song, plugin->edit);
    const auto key = dsp::keysetting::keyFor (song, device.isOn ("follow"), device.choice ("root"), device.choice ("scale"));

    int notes = 0;
    for (int n = 0; n < 12; ++n) if (key.scale.contains (n, key.root)) notes |= 1 << n;
    return notes;
}

//==============================================================================
void PitchTrace::connect (bool shouldListen)
{
    // Undo can replace a device, and the tap of the old one went with it.
    auto* tune = device.processor<TuneDevice>();
    auto* existing = tune != nullptr ? &tune->pitchTrace() : nullptr;
    if (tap == existing && tap != nullptr && ! shouldListen) tap->setActive (false);
    tap = shouldListen ? existing : nullptr;
    if (tap != nullptr && ! tap->isActive()) tap->setActive (true);
}

void PitchTrace::resized()
{
    DeviceDisplay::resized();
    columns.assign ((std::size_t) juce::jmax (1, juce::roundToInt ((float) getWidth() / columnWidth)), {});
    next = 0;
    numInColumn = 0;
}

void PitchTrace::add (float sung, float corrected)
{
    if (columns.empty()) return;
    const auto* tune = device.processor<TuneDevice>();
    const double rate = tune != nullptr ? tune->traceRate() : 250.0;
    const int perColumn = juce::jmax (1, juce::roundToInt (rate * seconds / (double) columns.size()));
    auto& column = columns[next];
    if (numInColumn == 0) column = {};
    if (sung >= 0.0f) column = { sung, corrected };
    if (++numInColumn < perColumn) return;

    numInColumn = 0;
    quietColumns = column.sung < 0.0f ? quietColumns + 1 : 0;
    next = (next + 1) % columns.size();

    // The rows stay where they are until the melody comes close to the edge.
    if (sung >= 0.0f)
    {
        const float distance = sung - middle, room = rows * 0.5f - 2.0f;
        if (std::abs (distance) > rows) middle = std::round (sung);
        else if (std::abs (distance) > room) middle += (distance - std::copysign (room, distance)) * 0.2f;
    }
}

void PitchTrace::refresh()
{
    connect (true);
    std::array<dsp::AudioTap::Frame, 256> frames;
    bool hasNew = false;

    while (const auto count = tap != nullptr ? tap->take (frames) : 0)
        for (std::size_t i = 0; i < count; ++i)
        {
            add (frames[i].left, frames[i].right);
            hasNew = hasNew || quietColumns <= (int) columns.size();
        }

    if (hasNew) repaint();
    DeviceDisplay::refresh();
}

void PitchTrace::draw (juce::Graphics& g)
{
    const PixelGrid grid (g);
    const float width = (float) getWidth(), rowHeight = (float) getHeight() / rows;
    const int notes = notesOfKey (device);

    for (int note = (int) std::floor (middle - rows * 0.5f); note <= (int) std::ceil (middle + rows * 0.5f); ++note)
    {
        const int n = (note + 1200) % 12;
        const bool isTarget = (notes >> n & 1) != 0 && device.isOn (noteIds[n]);
        const float y = yOf ((float) note);
        g.setColour (isTarget ? colour::outline : colour::lineBar);
        g.fillRect (grid.across (0.0f, y, width));
        if (! isTarget) continue;
        g.setColour (n == 0 ? colour::text2 : colour::text3);
        drawText (g, pitchName (note), TextStyle::small, juce::Rectangle<float> (4.0f, y - rowHeight - 1.0f, 30.0f, rowHeight).toNearestInt());
    }

    if (quietColumns > (int) columns.size())
    {
        g.setColour (colour::text3);
        drawText (g, "Play a voice to see its melody", TextStyle::body, getLocalBounds(), juce::Justification::centred);
        return;
    }

    const auto line = [&] (float Column::* pitch)
    {
        juce::Path path;
        float before = -1.0f;
        for (std::size_t i = 0; i < columns.size(); ++i)
        {
            const float now = columns[(next + i) % columns.size()].*pitch, x = (float) i * columnWidth;
            if (now >= 0.0f)
            {
                if (before < 0.0f) path.startNewSubPath (x, yOf (now));
                else path.lineTo (x, yOf (now));
            }
            before = now;
        }
        return path;
    };

    g.setColour (colour::outlineHover);
    g.strokePath (line (&Column::sung), juce::PathStrokeType (1.5f));
    g.setColour (device.colour());
    g.strokePath (line (&Column::corrected), juce::PathStrokeType (2.0f));
}

//==============================================================================
void NoteKeys::refresh()
{
    int now = 0;
    for (int n = 0; n < 12; ++n) if (device.isOn (noteIds[n])) now |= 1 << n;
    const int key = notesOfKey (device);
    if (std::exchange (allowed, now) != now || std::exchange (inKey, key) != key) repaint();
}

void NoteKeys::paint (juce::Graphics& g)
{
    g.fillAll (colour::panel);
    drawSunk (g, getLocalBounds().toFloat(), size::radiusControl);

    for (int n = 0; n < 12; ++n)
    {
        const auto cell = juce::Rectangle<int>::leftTopRightBottom (n * getWidth() / 12, 0, (n + 1) * getWidth() / 12, getHeight()).reduced (1, 2);
        const bool isInKey = (inKey >> n & 1) != 0, isOn = isInKey && (allowed >> n & 1) != 0;
        if (isOn) fillRounded (g, cell.toFloat(), device.colour(), size::radiusNote);
        else if (hovered == n && isInKey) fillRounded (g, cell.toFloat(), colour::wellHover, size::radiusNote);
        g.setColour (isOn ? colour::ink : isInKey ? colour::text2 : colour::textOff);
        drawText (g, nameOf (n), isBlack (n) ? TextStyle::small : TextStyle::strong, cell, juce::Justification::centred);
    }
}

void NoteKeys::mouseDown (const juce::MouseEvent& e)
{
    const int note = noteAt (e.x);
    if (! e.mods.isLeftButtonDown() || (inKey >> note & 1) == 0) return;
    device.set (noteIds[note], (allowed >> note & 1) != 0 ? 0.0 : 1.0);
}

Hint NoteKeys::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    const int note = noteAt (p.x);
    if ((inKey >> note & 1) == 0) return { nameOf (note) + ", not in the key", {} };
    return { nameOf (note), { { "Click", (allowed >> note & 1) != 0 ? "leave out" : "use" } } };
}

//==============================================================================
TuneView::TuneView (std::unique_ptr<ShownDevice> d) : DeviceView (std::move (d))
{
    addAndMakeVisible (trace);
    addAndMakeVisible (keys);
    addSwitch ("follow", "Song key");
    for (auto* id : { "root", "scale", "engine", "range" }) addChoice (id);
    addChoice ("played", "Played notes");
    dynamic_cast<ParameterChoice&> (control ("played")).setLabelWidth (78);
    addKnobs ({ { "retune", "Retune" }, { "amount", "Amount" }, { "humanize", "Humanize" }, { "flex", "Flex" },
                { "transpose", "Transpose" }, { "formant", "Formant" }, { "reference", "Reference" }, { "mix", "Mix" },
                { "vibrato", "Vibrato" }, { "vibratoRate", "Rate" }, { "vibratoDelay", "Delay" }, { "output", "Output" } });
    refresh();
}

void TuneView::refresh()
{
    DeviceView::refresh();
    trace.refresh();
    keys.refresh();

    dsp::Transport song;
    if (auto* plugin = device.builtIn()) devices::setKey (song, plugin->edit);
    const bool usesSong = device.isOn ("follow") && song.keyNotes != 0;
    for (auto* id : { "root", "scale" }) setUsed (id, ! usesSong);
    for (auto* id : { "vibratoRate", "vibratoDelay" }) setUsed (id, device.value ("vibrato") > 0.0f);

    // The live way reads the sound faster or slower, and the vowels move with the pitch.
    setUsed ("formant", device.choice ("engine") == dsp::tune::naturalEngine);
}

void TuneView::resized()
{
    clearHeadings();
    auto area = getLocalBounds().reduced (margin);
    auto right = area.removeFromRight (264).withHeight (DeviceView::height - 2 * margin);
    area.removeFromRight (columnGap);

    auto row = area.removeFromTop (size::controlHeight);
    place ("engine", row.removeFromRight (84));
    row.removeFromRight (size::gap);
    place ("range", row.removeFromRight (84));
    place ("follow", row.removeFromLeft (74));
    row.removeFromLeft (size::gap);
    place ("root", row.removeFromLeft (56));
    row.removeFromLeft (size::gap);
    place ("scale", row.removeFromLeft (juce::jmin (130, row.getWidth() - size::gap)));
    area.removeFromTop (6);
    auto bottom = area.removeFromBottom (24);
    place ("played", bottom.removeFromRight (172).withSizeKeepingCentre (172, size::controlHeight));
    bottom.removeFromRight (size::relatedGap);
    keys.setBounds (bottom);
    area.removeFromBottom (6);
    trace.setBounds (area);

    addHeading ("Correction", right.removeFromTop (headingHeight));
    placeKnobs (right.removeFromTop (ParameterKnob::cellHeight), { "retune", "amount", "humanize", "flex" });
    right.removeFromTop (3);
    addHeading ("Voice and level", right.removeFromTop (headingHeight));
    placeKnobs (right.removeFromTop (ParameterKnob::cellHeight), { "transpose", "formant", "mix", "output" });
    right.removeFromTop (3);
    addHeading ("Added vibrato", right.removeFromTop (headingHeight));
    placeKnobs (right.removeFromTop (ParameterKnob::cellHeight), { "vibrato", "vibratoRate", "vibratoDelay", "reference" });
}
}
