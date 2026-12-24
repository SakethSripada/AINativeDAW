#include "PreviewBar.h"
#include "library/PresetWords.h"
#include "ui/library/SoundRows.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
namespace
{
constexpr float shownHeight = 0.92f;
}

PreviewBar::PreviewBar (Workspace& w, Previews& p) : workspace (w), previews (p), volume (ValueSpec::level ("Preview level"), Knob::Size::strip)
{
    setTitle ("Preview");
    for (auto* c : std::initializer_list<juce::Component*> { &play, &sync, &volume }) addAndMakeVisible (c);

    play.setFilledIcon (true);
    play.onClick = [this] { if (previews.isPlaying()) previews.stop(); else start(); };
    sync.setClickingTogglesState (true);
    sync.setTooltip ("Sync\t\nPlays in the song's tempo and key, from the next beat. Loops and songs also get them when you place them");
    sync.onClick = [this] { previews.setSynced (sync.getToggleState()); start(); };
    volume.onChange = [this] (double v) { previews.setVolume (v); };
    waveforms.onLoaded = [this] { repaint (wave); };
    workspace.clock.add (*this);
}

PreviewBar::~PreviewBar()       { workspace.clock.remove (*this); }

void PreviewBar::show (const LibraryItem& item)
{
    shown = item;
    sync.setVisible (isFile());
    sync.setToggleState (previews.isSynced(), juce::dontSendNotification);
    volume.setValue (previews.volume());
    repaint();
}

void PreviewBar::start()        { if (shown) previews.play (*shown); }

//==============================================================================
double PreviewBar::fileSeconds() const    { return shown ? shown->seconds : 0; }
double PreviewBar::secondsAt (int x) const    { return juce::jlimit (0.0, 1.0, (double) (x - wave.getX()) / juce::jmax (1, wave.getWidth())) * fileSeconds(); }
int PreviewBar::xOf (double seconds) const    { return wave.getX() + (fileSeconds() > 0 ? juce::roundToInt (seconds / fileSeconds() * wave.getWidth()) : 0); }

bool PreviewBar::isOnPart (juce::Point<int> p) const
{
    return shown && ! shown->part.isEmpty() && wave.contains (p) && p.x >= xOf (shown->part.getStart()) && p.x <= xOf (shown->part.getEnd());
}

void PreviewBar::resized()
{
    auto area = getLocalBounds().withTrimmedTop (1).reduced (8, 7);
    area.removeFromTop (22);
    auto controls = area.removeFromBottom (size::controlHeight);
    wave = area.withTrimmedBottom (7);
    play.setBounds (controls.removeFromLeft (24));
    sync.setBounds (controls.withTrimmedLeft (6).removeFromLeft (sync.idealWidth()));
    volume.setBounds (controls.removeFromRight ((int) Knob::Size::strip));
}

void PreviewBar::paint (juce::Graphics& g)
{
    g.fillAll (color::raised);
    if (! shown) return;

    auto header = getLocalBounds().withTrimmedTop (1).reduced (8, 7).removeFromTop (16);
    juce::StringArray details;
    if (isFile()) if (const auto known = soundDetail (shown->facts, shown->seconds); known.isNotEmpty()) details.add (known);
    if (shown->facts.key) details.add (shown->facts.key->shortName());
    if (! isFile()) details.add (toJuce (shown->entry.second));
    const auto detail = details.joinIntoString ("  ");
    g.setColour (color::text2);
    drawText (g, detail, TextStyle::small, header.removeFromRight ((int) std::ceil (textWidth (detail, TextStyle::small)) + 2), juce::Justification::centredRight);
    g.setColour (color::text);
    drawText (g, shown->name, TextStyle::strong, header.withTrimmedRight (8));

    drawSunk (g, wave.toFloat(), size::radiusControl);
    const auto entry = isFile() ? waveforms.get (shown->file) : Waveforms::Entry();

    if (! isFile())
    {
        juce::StringArray words;
        for (auto& w : shown->entry.words) words.addIfNotAlreadyThere (toJuce (presets::shownWord (w)));
        auto text = wave.reduced (8, 5);
        g.setColour (color::text);
        for (auto& line : wrapText (previews.describe (*shown), TextStyle::small, text.getWidth(), 2)) drawText (g, line, TextStyle::small, text.removeFromTop (14));
        g.setColour (color::text2);
        for (auto& line : wrapText (words.joinIntoString (", "), TextStyle::small, text.getWidth(), 1)) drawText (g, line, TextStyle::small, text.removeFromTop (14));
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
            g.setColour (part.isEmpty() || part.contains ((x + 0.5) * perPixel) ? color::text2 : color::textOff);
            g.fillRect ((float) (wave.getX() + x), top, 1.0f, juce::jmax (1.0f, bottom - top));
        }
    }
    else if (entry.state == Waveforms::State::unreadable)
    {
        g.setColour (color::text2);
        drawText (g, "This file can't be read", TextStyle::body, wave, juce::Justification::centred);
    }

    if (! shown->part.isEmpty())
    {
        drawSolidRing (g, wave.withLeft (xOf (shown->part.getStart())).withRight (juce::jmax (xOf (shown->part.getStart()) + 2, xOf (shown->part.getEnd()))).toFloat(), size::radiusControl, color::on);
    }

    if (playheadX >= 0)
    {
        g.setColour (color::select);
        g.fillRect (playheadX, wave.getY(), 1, wave.getHeight() - 1);
    }

    g.setColour (color::text2);
    drawText (g, "Preview", TextStyle::small, volume.getBounds().withX (volume.getX() - 58).withWidth (52), juce::Justification::centredRight);
}

void PreviewBar::frame (double)
{
    const auto position = previews.position();
    const int now = isFile() && position ? xOf (*position) : -1;

    if (now != playheadX)
    {
        for (int x : { playheadX, now }) if (x >= 0) repaint (x - 1, wave.getY(), 3, wave.getHeight());
        playheadX = now;
    }

    if (play.getToggleState() != previews.isPlaying()) play.setToggleState (previews.isPlaying(), juce::dontSendNotification);
}

//==============================================================================
void PreviewBar::mouseDown (const juce::MouseEvent& e)
{
    press = Press::none;
    if (shown && wave.contains (e.getPosition())) press = ! isFile() ? Press::item : isOnPart (e.getPosition()) ? Press::item : Press::range;
}

void PreviewBar::mouseDrag (const juce::MouseEvent& e)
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

void PreviewBar::mouseUp (const juce::MouseEvent& e)
{
    const bool wasClick = ! e.mouseWasDraggedSinceMouseDown();
    if (press != Press::none && wasClick) shown->part = {};
    if (press == Press::range || (press == Press::item && wasClick)) start();
    press = Press::none;
    repaint();
}

Hint PreviewBar::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    if (! shown || ! wave.contains (p)) return { "Preview", {} };
    if (! isFile()) return { shown->name, { { "Click", "Play" }, { "Drag", "Place it" } } };
    if (isOnPart (p)) return { shown->name, { { "Drag", "Place this part" }, { "Click", "Use all of it" } } };
    return { shown->name, { { "Click", "Play" }, { "Drag", "Use only a part" } } };
}
}
