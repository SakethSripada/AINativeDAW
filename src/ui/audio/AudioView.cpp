#include "AudioView.h"
#include "audio/FileAnalysis.h"
#include "commands/Properties.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
namespace
{
constexpr int knobWidth = 74, knobRow = 88;

/** As fine as the project stores it from here. */
double rounded (double v, commands::Unit unit)
{
    return unit == commands::Unit::decibels || unit == commands::Unit::semitones ? std::round (v * 10.0) / 10.0 : std::round (v);
}

ValueSpec specFor (juce::String name, juce::NormalisableRange<double> range, double initial, commands::Unit unit)
{
    ValueSpec spec;
    spec.name = std::move (name);
    spec.range = std::move (range);
    spec.initial = initial;
    spec.print = [unit] (double v)
    {
        if (unit == commands::Unit::decibels) return decibelText (v) + " dB";
        const auto number = toJuce (commands::printNumber (rounded (v, unit), commands::Unit::none));
        return number.replaceCharacter ('-', 0x2212) + " " + toJuce (std::string (commands::unitSuffix (unit)));
    };
    return spec;
}

/** Turned halfway, the knob is at the middle. */
juce::NormalisableRange<double> rangeAround (double low, double middle, double high)
{
    juce::NormalisableRange<double> range (low, high);
    range.setSkewForCentre (middle);
    return range;
}
}

AudioView::AudioView (Workspace& w) : wave (w), workspace (w)
{
    using commands::Unit;
    setOpaque (true);
    setTitle ("Audio");
    for (auto* c : std::initializer_list<juce::Component*> { &toolRow, &fit, &lead, &chop }) addAndMakeVisible (c);

    using Side = ToolRow::Side;
    toolRow.add (replace,   { .group = 1, .importance = 1, .side = Side::right });
    toolRow.add (keepPitch, { .group = 0, .importance = 3, .side = Side::right });
    toolRow.add (reverse,   { .group = 0, .importance = 2, .side = Side::right });
    toolRow.add (loop,      { .group = 0, .importance = 4, .side = Side::right });
    toolRow.add (follow,    { .group = 0, .importance = 5, .side = Side::right });

    add ("gain",    Unit::decibels,       "Gain",       rangeAround (-60, -6, 24), 0, false);
    add ("pitch",   Unit::semitones,      "Pitch",      { -24, 24 }, 0, true);
    add ("speed",   Unit::percent,        "Speed",      rangeAround (25, 100, 400), 100, true);
    add ("tempo",   Unit::beatsPerMinute, "File tempo", rangeAround (20, 120, 400), 120, false);
    add ("fadeIn",  Unit::milliseconds,   "Fade in",    rangeAround (0, 400, 5000), 0, false);
    add ("fadeOut", Unit::milliseconds,   "Fade out",   rangeAround (0, 400, 5000), 0, false);

    const auto toggles = [this] (Button& button, const char* property)
    {
        button.onClick = [this, &button, property]
        {
            if (const auto* clip = clipIn (workspace)) workspace.setProperty ({ Kind::clip, clip->number }, property, button.getToggleState() ? "off" : "on");
        };
    };

    toggles (follow, "follow");
    toggles (loop, "loop");
    toggles (reverse, "reverse");
    toggles (keepPitch, "keepPitch");
    const auto runs = [this] (Button& button, const char* label, const char* command)
    {
        button.onClick = [this, label, command]
        {
            if (const auto* clip = clipIn (workspace)) workspace.run (label, command + ("(" + toJuce (Ref { Kind::clip, clip->number }.toString()) + ")"));
        };
    };

    fit.setTooltip ("Match the song\t\nFinds the beat and the key of this clip and brings both to the song's");
    lead.setTooltip ("Lead the song\t\nGives the song the tempo and the key of this clip");
    chop.setTooltip ("Chop\t\nCuts the clip at its hits and puts each slice on its own key, on a new track");
    runs (fit, "Match song", "audio.fit");
    runs (lead, "Lead song", "audio.lead");
    runs (chop, "Chop clip", "audio.chop");
    replace.onClick = [this] { chooseFile(); };
    addAndMakeVisible (wave);

    workspace.addListener (this);
    workspace.selection.addListener (this);
    update();
}

AudioView::~AudioView()
{
    workspace.selection.removeListener (this);
    workspace.removeListener (this);
}

const ClipItem* AudioView::clipIn (const Workspace& w)
{
    const auto& clips = w.selection.clips();
    const auto* clip = clips.size() == 1 ? w.scene.clip (clips.front()) : nullptr;
    return clip != nullptr && clip->audio ? clip : nullptr;
}

void AudioView::add (const char* property, commands::Unit unit, juce::String name, juce::NormalisableRange<double> range, double initial, bool startsInMiddle)
{
    auto& s = *settings.emplace_back (new Setting { property, unit, Knob (specFor (std::move (name), std::move (range), initial, unit), Knob::Size::normal, startsInMiddle), {}, {} });
    addAndMakeVisible (s.knob);

    s.knob.onBegin = [this, &s] { change.emplace (workspace, "Change " + s.knob.spec().name.toLowerCase()); };
    s.knob.onEnd = [this] (bool shouldKeep) { if (change) { if (shouldKeep) change->commit(); change.reset(); } };
    s.knob.onChange = [this, &s] (double v)
    {
        const auto* clip = clipIn (workspace);
        if (clip == nullptr || ! change) return;
        if (const auto done = change->update ({ { { Kind::clip, clip->number }, s.property, commands::printNumber (rounded (v, s.unit), s.unit) } }); ! done) workspace.report (done.error());
    };
}

Knob& AudioView::knob (juce::StringRef property)
{
    return (*std::find_if (settings.begin(), settings.end(), [&] (auto& s) { return property == juce::StringRef (s->property); }))->knob;
}

Button& AudioView::toggle (juce::StringRef property)
{
    return property == juce::StringRef ("follow") ? follow : property == juce::StringRef ("loop") ? loop : property == juce::StringRef ("reverse") ? reverse : keepPitch;
}

void AudioView::update()
{
    const auto* clip = clipIn (workspace);
    if (clip == nullptr) return;
    if (isShowing()) audio::analyzeSoon (clip->audio->file);       // so that matching it doesn't have to wait
    const auto& project = workspace.session.project();
    const Ref ref { Kind::clip, clip->number };

    if (const auto* track = workspace.scene.track (clip->owner); track != nullptr && std::exchange (arcColor, track->color) != track->color)
        for (auto& s : settings) s->knob.setArcColor (track->color);

    const auto valueOf = [&] (const char* name) -> std::string
    {
        const auto property = commands::findProperty (project, ref, name);
        return property ? property->get (project, ref) : std::string();
    };

    for (auto& s : settings)
        s->knob.setValue (juce::String (valueOf (s->property)).getDoubleValue());

    const bool isFollowing = valueOf ("follow") == "on";
    follow.setToggleState (isFollowing, juce::dontSendNotification);
    loop.setToggleState (valueOf ("loop") == "on", juce::dontSendNotification);
    reverse.setToggleState (valueOf ("reverse") == "on", juce::dontSendNotification);
    keepPitch.setToggleState (isFollowing || valueOf ("keepPitch") == "on", juce::dontSendNotification);
    keepPitch.setEnabled (! isFollowing);
    keepPitch.setReasonWhenDisabled ("The pitch is always kept while the clip follows the song's tempo");

    // Only one of the two does anything, so only that one is shown.
    knob ("speed").setVisible (! isFollowing);
    knob ("tempo").setVisible (isFollowing);
    wave.setClip (clip);
    resized();
    repaint();
}

void AudioView::chooseFile()
{
    const auto* clip = clipIn (workspace);
    if (clip == nullptr) return;
    chooser = std::make_unique<juce::FileChooser> ("Use another file", clip->audio->file, "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this, number = clip->number] (const juce::FileChooser& c)
                          {
                              if (c.getResult() != juce::File()) workspace.setProperty ({ Kind::clip, number }, "file", c.getResult().getFullPathName());
                          });
}

//==============================================================================
void AudioView::resized()
{
    auto area = getLocalBounds();
    toolRow.setBounds (area.removeFromTop (size::toolbar).reduced (size::inset, 0));

    auto row = area.removeFromTop (knobRow).reduced (size::inset, 0);
    auto actions = row.withTrimmedTop (16).withHeight (size::controlHeight);
    for (auto* b : { &chop, &lead, &fit })
    {
        b->setBounds (actions.removeFromRight (b->idealWidth()));
        actions.removeFromRight (size::gap);
    }
    row.setRight (actions.getRight());

    for (auto& s : settings)
    {
        if (! s->knob.isVisible()) continue;
        auto cell = row.removeFromLeft (knobWidth).withTrimmedTop (8);
        s->knob.setBounds (cell.removeFromTop (40).withSizeKeepingCentre (40, 40));
        s->label = cell.removeFromTop (15);
        s->value = cell.removeFromTop (13);
    }

    wave.setBounds (area.reduced (size::inset, 8));
    wave.setVisible (wave.getHeight() > 16);
}

void AudioView::paint (juce::Graphics& g)
{
    g.fillAll (color::panel);
    g.setColour (color::raised);
    g.fillRect (getLocalBounds().removeFromTop (size::toolbar));
    const auto* clip = clipIn (workspace);
    if (clip == nullptr) return;

    auto line = toolRow.freeArea() + toolRow.getPosition();
    line.setLeft (size::inset);
    const int nameWidth = juce::jmin (line.getWidth(), (int) textWidth (clip->audio->name, TextStyle::strong) + 12);
    g.setColour (color::text);
    drawText (g, clip->audio->name, TextStyle::strong, line.removeFromLeft (nameWidth));
    g.setColour (color::text2);
    if (line.getWidth() > 60) drawText (g, clip->audio->file.getFullPathName(), TextStyle::body, line);

    for (auto& s : settings)
        if (s->knob.isVisible())
        {
            g.setColour (color::text2);
            drawText (g, s->knob.spec().name, TextStyle::small, s->label, juce::Justification::centred);
            g.setColour (color::text);
            drawText (g, s->knob.text(), TextStyle::small, s->value, juce::Justification::centred);
        }
}
}
