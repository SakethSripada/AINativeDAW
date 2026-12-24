#include "PreviewStrip.h"
#include "commands/PresetAudition.h"
#include "library/PresetWords.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
namespace
{
constexpr float shownHeight = 0.92f;
}

SoundPlayer::Request requestFor (const Workspace& w, const BrowserItem& item, bool isSynced, double now)
{
    SoundPlayer::Request request;
    request.file = item.file;
    request.part = item.part;
    if (! isSynced) return request;

    const double tempo = w.scene.tempoAt (w.transport.position());
    if (item.facts.tempo) request.stretch = *item.facts.tempo / tempo;
    if (const auto key = MusicalKey::parse (w.scene.key()); key && item.facts.key) request.pitch = semitonesToFit (*item.facts.key, *key);

    if (w.transport.isPlaying())
    {
        request.beatLength = 60000.0 / tempo;
        const auto intoBeat = notation::toBeats (w.transport.position() % notation::ticksPerBeat);
        request.beatAt = now + (1.0 - intoBeat) * request.beatLength;
    }

    return request;
}

SoundPlayer::Request requestFor (std::shared_ptr<const presets::Preset> preset)
{
    SoundPlayer::Request request;
    request.maker = SoundPlayer::Request::Maker { commands::PresetSound::sampleRate, commands::auditionSeconds (*preset), [preset] (const SoundPlayer::Request::Add& add)
    {
        return commands::auditionPreset (*preset, [&] (auto left, auto right) { return add (left.data(), right.data(), (int) left.size()); });
    } };
    return request;
}

PreviewStrip::PreviewStrip (Workspace& w, SoundPlayer& p, Settings& s)
    : workspace (w), player (p), settings (s), volume (ValueSpec::level ("Preview level"), Knob::Size::small)
{
    setTitle ("Preview");
    for (auto* c : std::initializer_list<juce::Component*> { &play, &sync, &volume }) addAndMakeVisible (c);

    play.setFilledIcon (true);
    play.onClick = [this] { if (player.isPlaying()) player.stop(); else start(); };
    sync.setClickingTogglesState (true);
    sync.setToggleState (settings.isSynced, juce::dontSendNotification);
    sync.setTooltip ("Sync\t\nPlays in the song's tempo and key, from the next beat. Loops and songs also get them when you place them");
    sync.onClick = [this]
    {
        settings.isSynced = sync.getToggleState();
        if (shown) shown->isSynced = settings.isSynced;
        start();
    };
    volume.setValue (settings.volume);
    volume.onChange = [this] (double v) { settings.volume = v; player.setGain ((float) v); };
    player.setGain ((float) settings.volume);
    waveforms.onLoaded = [this] { repaint (wave); };
    workspace.clock.add (*this);
}

PreviewStrip::~PreviewStrip()       { workspace.clock.remove (*this); }

void PreviewStrip::audition (const BrowserItem& item, std::shared_ptr<const presets::Preset> chosen, const juce::String& whyMissing)
{
    missing = whyMissing;
    shown = item;
    shown->isSynced = settings.isSynced;
    preset = std::move (chosen);
    if (preset != nullptr) shown->seconds = commands::auditionSeconds (*preset);
    sync.setVisible (preset == nullptr);
    start();
    repaint();
}

void PreviewStrip::start()
{
    if (missing.isNotEmpty())
    {
        player.stop();
        workspace.report ({ missing.toStdString() });
    }
    else if (preset != nullptr) player.play (requestFor (preset));
    else if (shown) player.play (requestFor (workspace, *shown, settings.isSynced, juce::Time::getMillisecondCounterHiRes()));
}

//==============================================================================
double PreviewStrip::fileSeconds() const    { return shown ? shown->seconds : 0; }
double PreviewStrip::secondsAt (int x) const    { return juce::jlimit (0.0, 1.0, (double) (x - wave.getX()) / juce::jmax (1, wave.getWidth())) * fileSeconds(); }
int PreviewStrip::xOf (double seconds) const    { return wave.getX() + (fileSeconds() > 0 ? juce::roundToInt (seconds / fileSeconds() * wave.getWidth()) : 0); }

bool PreviewStrip::isOnPart (juce::Point<int> p) const
{
    return shown && ! shown->part.isEmpty() && wave.contains (p) && p.x >= xOf (shown->part.getStart()) && p.x <= xOf (shown->part.getEnd());
}

void PreviewStrip::resized()
{
    auto area = getLocalBounds().withTrimmedTop (1).reduced (8, 7);
    area.removeFromTop (22);
    auto controls = area.removeFromBottom (size::controlHeight);
    wave = area.withTrimmedBottom (7);
    play.setBounds (controls.removeFromLeft (24));
    sync.setBounds (controls.withTrimmedLeft (6).removeFromLeft (sync.idealWidth()));
    volume.setBounds (controls.removeFromRight ((int) Knob::Size::small));
}

void PreviewStrip::paint (juce::Graphics& g)
{
    g.fillAll (colour::raised);
    if (! shown) return;

    auto header = getLocalBounds().withTrimmedTop (1).reduced (8, 7).removeFromTop (16);
    juce::StringArray details;
    if (shown->facts.tempo) details.add (juce::String (juce::roundToInt (*shown->facts.tempo)) + " BPM");
    if (shown->facts.key) details.add (shown->facts.key->shortName());
    if (preset != nullptr) details.add (toJuce (preset->category));
    else if (details.isEmpty() && shown->seconds > 0) details.add (juce::String (shown->seconds, 1) + " s");
    const auto detail = details.joinIntoString ("  ");
    g.setColour (colour::text2);
    drawText (g, detail, TextStyle::small, header.removeFromRight ((int) std::ceil (textWidth (detail, TextStyle::small)) + 2), juce::Justification::centredRight);
    g.setColour (colour::text);
    drawText (g, shown->name, TextStyle::strong, header.withTrimmedRight (8));

    drawSunk (g, wave.toFloat(), size::radiusControl);
    const auto entry = preset == nullptr ? waveforms.get (shown->file) : Waveforms::Entry();

    if (preset != nullptr)
    {
        juce::StringArray words;
        for (auto* list : { &preset->characters, &preset->genres }) for (auto& w : *list) words.addIfNotAlreadyThere (toJuce (presets::shownWord (w)));
        g.setColour (colour::text2);
        const auto lines = wrapText (words.joinIntoString (", "), TextStyle::small, wave.getWidth() - 16, 3);
        for (int i = 0; i < lines.size(); ++i) drawText (g, lines[i], TextStyle::small, wave.reduced (8, 5).withHeight (15).translated (0, i * 15));
    }
    else if (entry.state == Waveforms::State::ready)
    {
        // The library only knows the length once it has looked into the file.
        if (shown->seconds <= 0) shown->seconds = entry.waveform->seconds();
        const auto area = wave.reduced (0, 4).toFloat();
        const double perPixel = entry.waveform->seconds() / juce::jmax (1, wave.getWidth());
        const auto part = shown->part;

        for (int x = 0; x < wave.getWidth(); ++x)
        {
            const auto peak = entry.waveform->between (x * perPixel, (x + 1) * perPixel);
            const float top = area.getCentreY() - peak.high / 127.0f * area.getHeight() * 0.5f * shownHeight, bottom = area.getCentreY() - peak.low / 127.0f * area.getHeight() * 0.5f * shownHeight;
            g.setColour (part.isEmpty() || part.contains ((x + 0.5) * perPixel) ? colour::text2 : colour::textOff);
            g.fillRect ((float) (wave.getX() + x), top, 1.0f, juce::jmax (1.0f, bottom - top));
        }
    }
    else if (entry.state == Waveforms::State::unreadable)
    {
        g.setColour (colour::text2);
        drawText (g, "This file can't be read", TextStyle::body, wave, juce::Justification::centred);
    }

    if (! shown->part.isEmpty())
    {
        drawSolidRing (g, wave.withLeft (xOf (shown->part.getStart())).withRight (juce::jmax (xOf (shown->part.getStart()) + 2, xOf (shown->part.getEnd()))).toFloat(), size::radiusControl, colour::on);
    }

    if (playheadX >= 0)
    {
        g.setColour (colour::select);
        g.fillRect (playheadX, wave.getY(), 1, wave.getHeight() - 1);
    }

    g.setColour (colour::text2);
    drawText (g, "Preview", TextStyle::small, volume.getBounds().withX (volume.getX() - 58).withWidth (52), juce::Justification::centredRight);
}

void PreviewStrip::frame (double)
{
    const auto position = player.position();
    const int now = shown && position ? xOf (*position) : -1;

    if (now != playheadX)
    {
        for (int x : { playheadX, now }) if (x >= 0) repaint (x - 1, wave.getY(), 3, wave.getHeight());
        playheadX = now;
    }

    if (play.getToggleState() != player.isPlaying()) play.setToggleState (player.isPlaying(), juce::dontSendNotification);
}

//==============================================================================
void PreviewStrip::mouseDown (const juce::MouseEvent& e)
{
    press = Press::none;
    if (shown && wave.contains (e.getPosition())) press = preset != nullptr ? Press::item : isOnPart (e.getPosition()) ? Press::item : Press::range;
}

void PreviewStrip::mouseDrag (const juce::MouseEvent& e)
{
    if (! e.mouseWasDraggedSinceMouseDown() || ! shown) return;

    if (press == Press::item)
    {
        press = Press::none;
        if (onDrag) onDrag (*shown);
    }
    else if (press == Press::range)
    {
        shown->part = juce::Range<double>::between (secondsAt (e.getMouseDownX()), secondsAt (e.x));
        repaint();
    }
}

void PreviewStrip::mouseUp (const juce::MouseEvent& e)
{
    const bool wasClick = ! e.mouseWasDraggedSinceMouseDown();
    if (press != Press::none && wasClick) shown->part = {};
    if (press == Press::range || (press == Press::item && wasClick)) start();
    press = Press::none;
    repaint();
}

Hint PreviewStrip::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    if (! shown || ! wave.contains (p)) return { "Preview", {} };
    if (preset != nullptr) return { shown->name, { { "Click", "Play" }, { "Drag", "Place it" } } };
    if (isOnPart (p)) return { shown->name, { { "Drag", "Place this part" }, { "Click", "Use all of it" } } };
    return { shown->name, { { "Click", "Play" }, { "Drag", "Use only a part" } } };
}
}
