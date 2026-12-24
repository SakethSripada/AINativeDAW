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

AudioView::AudioView (Workspace& w) : workspace (w)
{
    using commands::Unit;
    setOpaque (true);
    setTitle ("Audio");
    for (auto* c : std::initializer_list<juce::Component*> { &follow, &loop, &reverse, &keepPitch, &fit, &lead, &chop, &replace }) addAndMakeVisible (c);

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
    waveforms.onLoaded = [this] { repaint (wave); };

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
    auto& s = *settings.emplace_back (new Setting { property, unit, Knob (specFor (std::move (name), std::move (range), initial, unit), Knob::Size::large, startsInMiddle), {}, {} });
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
    if (isShowing()) audio::analyseSoon (clip->audio->file);       // so that matching it doesn't have to wait
    const auto& project = workspace.session.project();
    const Ref ref { Kind::clip, clip->number };

    if (const auto* track = workspace.scene.track (clip->owner); track != nullptr && std::exchange (arcColour, track->colour) != track->colour)
        for (auto& s : settings) s->knob.setArcColour (track->colour);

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
    auto header = area.removeFromTop (size::toolbar).reduced (size::inset, 0);
    for (auto* b : { &replace, &keepPitch, &reverse, &loop, &follow })
    {
        b->setBounds (header.removeFromRight (b->idealWidth()).withSizeKeepingCentre (b->idealWidth(), size::controlHeight));
        header.removeFromRight (size::gap);
    }

    title = header;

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

    wave = area.reduced (size::inset, 8);
}

void AudioView::paint (juce::Graphics& g)
{
    g.fillAll (colour::panel);
    g.setColour (colour::raised);
    g.fillRect (getLocalBounds().removeFromTop (size::toolbar));
    const auto* clip = clipIn (workspace);
    if (clip == nullptr) return;

    auto line = title;
    const int nameWidth = juce::jmin (line.getWidth(), (int) textWidth (clip->audio->name, TextStyle::strong) + 12);
    g.setColour (colour::text);
    drawText (g, clip->audio->name, TextStyle::strong, line.removeFromLeft (nameWidth));
    g.setColour (colour::text2);
    if (line.getWidth() > 60) drawText (g, clip->audio->file.getFullPathName(), TextStyle::body, line);

    for (auto& s : settings)
        if (s->knob.isVisible())
        {
            g.setColour (colour::text2);
            drawText (g, s->knob.spec().name, TextStyle::small, s->label, juce::Justification::centred);
            g.setColour (colour::text);
            drawText (g, s->knob.text(), TextStyle::small, s->value, juce::Justification::centred);
        }

    if (wave.getHeight() > 16) paintFile (g, *clip);
}

void AudioView::paintFile (juce::Graphics& g, const ClipItem& clip)
{
    const auto& audio = *clip.audio;
    const auto area = wave.toFloat();
    drawSunk (g, area, size::radiusControl);
    const auto entry = waveforms.get (audio.file);

    if (entry.waveform == nullptr)
    {
        g.setColour (colour::text2);
        const bool isLoading = entry.state == Waveforms::State::loading;
        return drawText (g, isLoading ? "Reading the file" : "The file is missing or can't be read. Use Replace to find it", TextStyle::body, wave, juce::Justification::centred);
    }

    const auto& waveform = *entry.waveform;
    const double total = waveform.seconds();
    const auto* track = workspace.scene.track (clip.owner);
    const auto tint = track != nullptr ? track->colour : colour::text;

    // A clip that loops goes over parts of the file more than once.
    std::vector<bool> isPlayed ((std::size_t) wave.getWidth(), false);

    for (std::size_t i = 0; i < audio.lines.size(); ++i)
    {
        const auto& line = audio.lines[i];
        const auto until = i + 1 < audio.lines.size() ? audio.lines[i + 1].at : clip.end();
        const auto columnOf = [&] (double seconds) { return juce::jlimit (0, wave.getWidth(), juce::roundToInt (seconds / total * wave.getWidth())); };
        for (int x = columnOf (line.seconds), end = columnOf (line.seconds + line.perTick * (double) (until - line.at)); x < end; ++x) isPlayed[(std::size_t) x] = true;
    }

    juce::RectangleList<float> on, off;

    for (int x = 0; x < wave.getWidth(); ++x)
    {
        const double at = total * x / wave.getWidth(), next = total * (x + 1) / wave.getWidth();
        const auto peak = audio.reversed ? waveform.between (total - next, total - at) : waveform.between (at, next);
        const float half = area.getHeight() / 2.0f - 3.0f;
        const float top = (float) peak.high / 127.0f * half, bottom = (float) peak.low / 127.0f * half;

        (isPlayed[(std::size_t) x] ? on : off).addWithoutMerging ({ area.getX() + (float) x, area.getCentreY() - top - 0.25f, 1.0f, juce::jmax (0.5f, top - bottom + 0.5f) });
    }

    g.setColour (colour::thumb);
    g.fillRectList (off);
    g.setColour (tint);
    g.fillRectList (on);
}
}
