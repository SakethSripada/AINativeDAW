#include "AudioView.h"
#include "commands/Properties.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
namespace
{
constexpr int headerHeight = 36, knobWidth = 74, knobRow = 84;

ValueSpec specFor (juce::String name, double low, double high, double initial, double middle, commands::Unit unit)
{
    ValueSpec spec;
    spec.name = std::move (name);
    spec.range = { low, high };
    if (middle > low) spec.range.setSkewForCentre (middle);
    spec.initial = initial;
    spec.print = [unit] (double v) { return toJuce (commands::printNumber (unit == commands::Unit::decibels || unit == commands::Unit::semitones ? std::round (v * 10.0) / 10.0 : std::round (v), unit)); };
    return spec;
}
}

AudioView::AudioView (Workspace& w) : workspace (w)
{
    using commands::Unit;
    setOpaque (true);
    setTitle ("Audio");
    for (auto* c : std::initializer_list<juce::Component*> { &follow, &loop, &reverse, &keepPitch, &replace }) addAndMakeVisible (c);

    add ("gain",    specFor ("Gain", -60, 24, 0, -6, Unit::decibels), false);
    add ("pitch",   specFor ("Pitch", -24, 24, 0, 0, Unit::semitones), true);
    add ("speed",   specFor ("Speed", 25, 400, 100, 100, Unit::percent), true);
    add ("tempo",   specFor ("File tempo", 20, 400, 120, 120, Unit::beatsPerMinute), false);
    add ("fadeIn",  specFor ("Fade in", 0, 5000, 0, 400, Unit::milliseconds), false);
    add ("fadeOut", specFor ("Fade out", 0, 5000, 0, 400, Unit::milliseconds), false);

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

void AudioView::add (const char* property, ValueSpec spec, bool startsInMiddle)
{
    auto& s = *settings.emplace_back (new Setting { property, Knob (std::move (spec), Knob::Size::large, startsInMiddle), {}, {} });
    addAndMakeVisible (s.knob);

    s.knob.onBegin = [this, &s] { change.emplace (workspace, "Change " + s.knob.spec().name.toLowerCase()); };
    s.knob.onEnd = [this] (bool shouldKeep) { if (change) { if (shouldKeep) change->commit(); change.reset(); } };
    s.knob.onChange = [this, &s] (double v)
    {
        const auto* clip = clipIn (workspace);
        if (clip == nullptr || ! change) return;
        if (const auto done = change->update ({ { { Kind::clip, clip->number }, s.property, s.knob.spec().print (v).toStdString() } }); ! done) workspace.report (done.error());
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
    auto header = area.removeFromTop (headerHeight).reduced (size::inset, 0);
    for (auto* b : { &replace, &keepPitch, &reverse, &loop, &follow })
    {
        b->setBounds (header.removeFromRight (b->idealWidth()).withSizeKeepingCentre (b->idealWidth(), size::controlHeight));
        header.removeFromRight (size::gap);
    }

    title = header;

    auto row = area.removeFromTop (knobRow).reduced (size::inset, 0);
    for (auto& s : settings)
    {
        if (! s->knob.isVisible()) continue;
        auto cell = row.removeFromLeft (knobWidth);
        s->label = cell.removeFromTop (18);
        s->knob.setBounds (cell.removeFromTop (44).withSizeKeepingCentre (40, 40));
        s->value = cell.removeFromTop (16);
    }

    wave = area.reduced (size::inset, 8);
}

void AudioView::paint (juce::Graphics& g)
{
    g.fillAll (colour::raised);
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
    const double total = waveform.seconds(), played = notation::toBeats (clip.length) * audio.secondsPerBeat;
    const auto* track = workspace.scene.track (clip.owner);
    const auto tint = track != nullptr ? track->colour : colour::text;
    const double end = audio.offset + played;
    juce::RectangleList<float> on, off;

    for (int x = 0; x < wave.getWidth(); ++x)
    {
        const double at = total * x / wave.getWidth(), next = total * (x + 1) / wave.getWidth();
        const auto peak = audio.reversed ? waveform.between (total - next, total - at) : waveform.between (at, next);
        const float half = area.getHeight() / 2.0f - 3.0f;
        const float top = (float) peak.high / 127.0f * half, bottom = (float) peak.low / 127.0f * half;

        // A clip that loops past the end of the file goes on from its beginning.
        const bool isPlayed = (at >= audio.offset && at < end) || (audio.loops && at < end - total);
        (isPlayed ? on : off).addWithoutMerging ({ area.getX() + (float) x, area.getCentreY() - top - 0.25f, 1.0f, juce::jmax (0.5f, top - bottom + 0.5f) });
    }

    g.setColour (colour::thumb);
    g.fillRectList (off);
    g.setColour (tint);
    g.fillRectList (on);
}
}
