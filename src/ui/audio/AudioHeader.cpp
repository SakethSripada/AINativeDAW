#include "AudioHeader.h"
#include "commands/AudioEditCommands.h"
#include "library/SoundName.h"
#include "model/Clips.h"
#include "model/Ids.h"
#include "ui/support/TimeText.h"

namespace daw::ui
{
AudioHeader::Tempo::Tempo() : ValueControl ([]
{
    ValueSpec spec;
    spec.name = "File tempo";
    spec.range = { 20.0, 400.0 };
    spec.initial = 120.0;
    spec.print = [] (double v) { return juce::String (v, 2) + " BPM"; };
    spec.travel = 760.0;                                        // two pixels for one beat a minute
    return spec;
}()) {}

void AudioHeader::Tempo::paint (juce::Graphics& g)
{
    drawSunk (g, getLocalBounds().toFloat(), size::radiusControl, isMouseOver() && isEnabled() ? color::wellHover : color::well);
    g.setColour (isEnabled() ? color::text : color::text2);
    drawText (g, text(), TextStyle::body, getLocalBounds(), juce::Justification::centred);
}

AudioHeader::AudioHeader (AudioState& s) : state (s)
{
    for (auto* c : std::initializer_list<juce::Component*> { &tempo, &half, &twice, &replace }) addAndMakeVisible (c);
    half.setTooltip ("Half\t\nCounts the beats of the file half as fast");
    twice.setTooltip ("Double\t\nCounts the beats of the file twice as fast");
    half.onClick = [this] { recount ("half"); };
    twice.onClick = [this] { recount ("double"); };
    replace.onClick = [this] { if (onReplace) onReplace(); };

    tempo.onBegin = [this] { change.emplace (state.workspace, "Set file tempo"); };
    tempo.onEnd = [this] (bool shouldKeep) { if (change) { if (shouldKeep) change->commit(); change.reset(); } };
    tempo.onChange = [this] (double v)
    {
        if (! change) return;
        if (const auto done = change->update ({ { { Kind::clip, state.clip }, "tempo", juce::String (v, 2).toStdString() + "bpm" } }); ! done) state.workspace.report (done.error());
    };
}

void AudioHeader::recount (const char* by)
{
    state.workspace.perform<commands::AudioRecount> ({ { { state.clip } }, by }, "Count the beats anew");
}

void AudioHeader::update()
{
    const auto* clip = state.item();
    if (clip == nullptr || ! clip->audio) return;
    name = clip->audio->name;
    tempo.setValue (state.tempo());

    // More than one pin says how fast the file is between them.
    const bool isPinned = state.reading.markers.size() > 1;
    tempo.setEnabled (! isPinned);
    tempo.setTooltip (isPinned ? "File tempo\t\nThe pins above the waveform set it. Remove them to type one" : "File tempo\t\nHow fast the file is by itself. Drag it, or double-click to type");
    half.setEnabled (state.tempo() >= 40.0);
    twice.setEnabled (state.tempo() <= 200.0);

    const auto named = library::factsFrom (clip->audio->file.getFileNameWithoutExtension()).key;
    const auto found = named ? named : state.analysis != nullptr ? state.analysis->key : std::nullopt;
    key = found ? found->name() : state.analysis != nullptr ? "No key" : "";

    if (const int by = juce::roundToInt (state.reading.pitch); found && by != 0)
    {
        auto heard = *found;
        heard.root = ((heard.root + by) % 12 + 12) % 12;
        key << ", plays in " << heard.name();
    }

    if (const int cents = juce::roundToInt (state.reading.pitch * 100.0 + (state.analysis != nullptr ? state.analysis->tuning : 0.0)) % 100; found && std::min (std::abs (cents), 100 - std::abs (cents)) > 10)
        key << ", between two keys";

    if (const auto found = daw::clips::find (state.workspace.session.project(), state.clip); found.audio != nullptr && found.audio->state.hasProperty (ids::restsFrozen))
        key = "Its track is frozen; unfreeze it to hear changes";

    length = {};
    if (! state.file.empty())
    {
        const auto [from, to] = state.part();
        // Of a file that doesn't follow, its own beats count; they were found to a hundredth or so.
        const double ticks = state.reading.isTempoAssumed ? std::round ((to - from) * state.tempo() / 60.0) * (double) notation::ticksPerBeat : state.placeOf (to) - state.placeOf (from);
        length = daw::ui::lengthText (state.workspace.scene, (Ticks) std::llround (ticks));
    }

    resized();
    repaint();
}

void AudioHeader::resized()
{
    auto area = getLocalBounds().withSizeKeepingCentre (getWidth() - 2 * size::inset, size::controlHeight);
    replace.setBounds (area.removeFromRight (replace.idealWidth()));
    area.removeFromRight (size::groupGap);

    const auto widthOf = [] (const juce::String& text, TextStyle style) { return juce::roundToInt (std::ceil (textWidth (text, style))) + 2; };
    const int forTempo = 86 + half.idealWidth() + twice.idealWidth() + 2 * size::gap + 2 * size::groupGap;
    const int forFacts = widthOf (key, TextStyle::body) + widthOf (length, TextStyle::body) + size::groupGap;
    nameArea = area.removeFromLeft (juce::jlimit (60, juce::jmax (60, area.getWidth() - forTempo - forFacts), 24 + widthOf (name, TextStyle::strong)));
    area.removeFromLeft (size::groupGap);
    tempo.setBounds (area.removeFromLeft (86));
    area.removeFromLeft (size::gap);
    half.setBounds (area.removeFromLeft (half.idealWidth()));
    area.removeFromLeft (size::gap);
    twice.setBounds (area.removeFromLeft (twice.idealWidth()));
    area.removeFromLeft (size::groupGap);
    lengthArea = area.removeFromLeft (juce::jmin (area.getWidth(), widthOf (length, TextStyle::body)));
    area.removeFromLeft (size::groupGap);
    keyArea = area;
}

void AudioHeader::paint (juce::Graphics& g)
{
    g.fillAll (color::raised);
    auto line = nameArea;
    g.setColour (color::text2);
    drawIcon (g, Icon::waveform, line.removeFromLeft (18).toFloat(), 14.0f);
    g.setColour (color::text);
    drawText (g, name, TextStyle::strong, line.withTrimmedLeft (4));
    g.setColour (color::text2);
    drawText (g, length, TextStyle::body, lengthArea);
    drawText (g, key, TextStyle::body, keyArea);
}
}
