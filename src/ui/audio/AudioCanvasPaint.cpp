#include "AudioCanvas.h"
#include "ui/support/TimeText.h"
#include "ui/theme/TrackColors.h"

namespace daw::ui
{
void AudioCanvas::paint (juce::Graphics& g)
{
    const auto visible = g.getClipBounds();
    g.fillAll (color::canvas);
    const auto* c = state.item();
    if (c == nullptr || ! c->audio) return;
    const auto entry = waveforms.get (c->audio->file);

    if (entry.waveform == nullptr || state.file.empty())
    {
        g.setColour (color::text2);
        const bool isLoading = entry.state == Waveforms::State::loading;
        return drawText (g, isLoading ? "Reading the file" : "The file is missing or can't be read. Use Replace to find it", TextStyle::body, getLocalBounds(), juce::Justification::centred);
    }

    const auto* track = workspace().scene.track (c->owner);
    const auto trackColor = c->mute || track == nullptr ? color::mutedMark : track->color;
    paintGrid (g, visible);
    paintWave (g, *entry.waveform, visible, trackColor);
    paintFades (g);
    paintEdges (g, trackColor);
    paintStrip (g, visible);

    if (playheadX >= 0)
    {
        g.setColour (color::select);
        g.fillRect ((float) playheadX, 0.0f, 1.5f, (float) getHeight());
    }
}

/** Under the part that is heard a little lighter, with the lines of the song's grid over all of it. */
void AudioCanvas::paintGrid (juce::Graphics& g, juce::Rectangle<int> visible) const
{
    const auto [from, to] = state.part();
    const auto area = waveArea();
    const int left = juce::roundToInt (juce::jmax (0.0, state.xOf (from))), right = juce::roundToInt (juce::jmin ((double) getWidth(), state.xOf (to)));
    g.setColour (color::recess);
    if (right > left) g.fillRect (area.withLeft (left).withRight (right));

    const auto& bars = workspace().scene.bars();
    const auto bar = workspace().scene.bar(), step = visibleGrid (state.step(), state.axis, bar);
    const auto draw = [&] (Ticks place, bool isBar, bool isBeat)
    {
        g.setColour (isBar ? color::outline : isBeat ? color::lineSection : color::lineBar);
        g.fillRect (state.axis.pixelAt (place), area.getY(), 1, area.getHeight());
    };

    // Before the song there are bars as well, as long as its first ones.
    const auto first = state.axis.toTicks (visible.getX() - 1) + state.base, last = state.axis.toTicks (visible.getRight() + 1) + state.base;
    for (Ticks t = snap::down (first, step); t < std::min<Ticks> (0, last); t += step) draw (t - state.base, t % bar == 0, t % notation::ticksPerBeat == 0);

    for (Ticks t = bars.snapDown (std::max<Ticks> (0, first), step); t < last; t = bars.next (t, step))
    {
        const auto inBar = t - bars.startOf (bars.barAt (t));
        draw (t - state.base, inBar == 0, inBar % notation::ticksPerBeat == 0);
    }
}

void AudioCanvas::paintWave (juce::Graphics& g, const Waveform& waveform, juce::Rectangle<int> visible, juce::Colour played) const
{
    const auto area = waveArea().toFloat().reduced (0.0f, 6.0f);
    const auto& audio = *state.item()->audio;
    const auto [from, to] = state.part();
    const double fadeIn = fadePlace (false), start = silentPlace (false), fadeOut = fadePlace (true), end = silentPlace (true);
    const float half = area.getHeight() / 2.0f, middle = area.getCentreY();
    juce::RectangleList<float> on, off;

    const auto levelAt = [&] (double place)
    {
        double level = audio.gain;
        if (audio.fadeIn > 0 && place >= start && place < fadeIn) level *= te::AudioFadeCurve::alphaToGainForType (state.fadeInCurve, (float) juce::jlimit (0.0, 1.0, (place - start) / (fadeIn - start)));
        if (audio.fadeOut > 0 && showsFadeOut() && place > fadeOut) level *= te::AudioFadeCurve::alphaToGainForType (state.fadeOutCurve, (float) juce::jlimit (0.0, 1.0, (end - place) / (end - fadeOut)));
        return (float) level;
    };

    for (int x = juce::jmax (0, visible.getX()); x < juce::jmin (getWidth(), visible.getRight()); ++x)
    {
        const double at = state.secondsAtX (x), next = state.secondsAtX (x + 1);
        if (next <= 0 || at >= state.total) continue;
        const auto peak = state.reading.reversed ? waveform.between (state.total - next, state.total - at) : waveform.between (at, next);
        const bool isPlayed = at >= from && at < to;
        const float scale = half / 127.0f * (isPlayed ? levelAt (state.axis.origin + x * state.axis.ticksPerPixel) : audio.gain);
        const float top = juce::jmin (half, (float) peak.high * scale), bottom = juce::jmax (-half, (float) peak.low * scale);
        (isPlayed ? on : off).addWithoutMerging ({ (float) x, middle - top - 0.25f, 1.0f, juce::jmax (0.5f, top - bottom + 0.5f) });
    }

    g.setColour (color::thumb);
    g.fillRectList (off);
    g.setColour (played);
    g.fillRectList (on);
}

void AudioCanvas::paintFades (juce::Graphics& g) const
{
    const auto area = waveArea().toFloat();

    for (const bool isOut : { false, true })
    {
        if (isOut && ! showsFadeOut()) continue;
        const double silent = (silentPlace (isOut) - state.axis.origin) / state.axis.ticksPerPixel, full = (fadePlace (isOut) - state.axis.origin) / state.axis.ticksPerPixel;

        if (std::abs (full - silent) >= 1.0)
        {
            juce::Path curve;
            constexpr int parts = 32;
            for (int i = 0; i <= parts; ++i)
            {
                const float alpha = (float) i / parts, gain = te::AudioFadeCurve::alphaToGainForType (isOut ? state.fadeOutCurve : state.fadeInCurve, alpha);
                const juce::Point<float> p { (float) (silent + (full - silent) * alpha), area.getBottom() - 2.0f - gain * (area.getHeight() - 4.0f) };
                if (i == 0) curve.startNewSubPath (p); else curve.lineTo (p);
            }

            g.setColour (color::text2);
            g.strokePath (curve, juce::PathStrokeType (1.2f));
            drawHandle (g, curveHandle (isOut), hovered.zone == (isOut ? Zone::fadeOutCurve : Zone::fadeInCurve) ? color::select : color::text2, 7.0f);
        }

        drawHandle (g, { (float) full, area.getY() + 7.0f }, hovered.zone == (isOut ? Zone::fadeOut : Zone::fadeIn) ? color::select : color::on, 9.0f);
    }
}

/** Where the clip begins and ends, and its gain across it. */
void AudioCanvas::paintEdges (juce::Graphics& g, juce::Colour c) const
{
    const auto area = waveArea();
    const auto [from, to] = state.part();
    const double left = state.xOf (from), right = state.xOf (to);

    for (const bool isEnd : { false, true })
    {
        const float x = (float) std::round (isEnd ? right : left);
        g.setColour (hovered.zone == (isEnd ? Zone::end : Zone::start) ? color::select : c);
        g.fillRect (isEnd ? x - 1.0f : x, (float) area.getY(), 2.0f, (float) area.getHeight());

        // A grip in the middle, on the side of the sound.
        fillRounded (g, { isEnd ? x - 6.0f : x, (float) area.getCentreY() - 12.0f, 6.0f, 24.0f }, hovered.zone == (isEnd ? Zone::end : Zone::start) ? color::select : c, 2.0f, isEnd ? leftCorners : rightCorners);
    }

    const int y = yOfGain (juce::Decibels::gainToDecibels ((double) state.item()->audio->gain, -60.0));
    const auto line = juce::Rectangle<double>::leftTopRightBottom (juce::jmax (0.0, left + 7), y, juce::jmin ((double) getWidth(), right - 7), y + 1.0).toFloat();
    if (line.getWidth() < 20.0f) return;
    g.setColour ((hovered.zone == Zone::gain ? color::select : color::text).withAlpha (hovered.zone == Zone::gain ? 0.9f : 0.45f));
    g.fillRect (line);

    const auto text = "Gain " + decibelText (juce::Decibels::gainToDecibels ((double) state.item()->audio->gain, -60.0)) + " dB";
    const auto label = juce::Rectangle<float> (line.getX() + 6.0f, line.getY() - 8.0f, textWidth (text, TextStyle::small) + 12.0f, 16.0f);
    if (line.getWidth() < label.getWidth() + 20.0f) return;
    fillRounded (g, label, color::ground.withAlpha (0.85f), size::radiusNote);
    g.setColour (hovered.zone == Zone::gain ? color::text : color::text2);
    drawText (g, text, TextStyle::small, label.toNearestInt(), juce::Justification::centred);
}

void AudioCanvas::paintStrip (juce::Graphics& g, juce::Rectangle<int> visible) const
{
    const auto strip = getLocalBounds().withHeight (stripHeight);
    g.setColour (color::panel);
    g.fillRect (strip);
    g.setColour (color::deep);
    g.fillRect (strip.withTop (strip.getBottom() - 1));

    const auto isVisible = [&] (double x) { return x > visible.getX() - 40 && x < visible.getRight() + 40; };

    for (double seconds : state.attacks())
    {
        const double x = state.xOf (seconds);
        if (! isVisible (x)) continue;
        const bool isHovered = hovered.zone == Zone::attack && hovered.seconds == seconds;
        g.setColour (isHovered ? color::select : color::textOff);
        g.fillRect ((float) std::round (x), (float) stripHeight - (isHovered ? 14.0f : 7.0f), isHovered ? 2.0f : 1.0f, isHovered ? 13.0f : 6.0f);
    }

    if (state.analysis == nullptr)
    {
        g.setColour (color::text3);
        drawText (g, state.problem.isEmpty() ? "Listening for beats" : state.problem, TextStyle::small, strip.withTrimmedLeft (size::inset));
    }

    // Reversed, pins would be at other places, and they can't be moved then.
    if (state.reading.reversed) return;

    for (auto& pin : state.reading.markers)
    {
        const double x = state.xOf (pin.seconds);
        if (! isVisible (x)) continue;
        const bool isHovered = hovered.zone == Zone::pin && hovered.seconds == pin.seconds;
        const auto c = isHovered ? color::select : color::mute;
        g.setColour (c.withAlpha (isHovered ? 0.9f : 0.5f));
        g.fillRect ((float) std::round (x), (float) stripHeight, 1.0f, (float) getHeight());

        juce::Path flag;
        flag.addTriangle ((float) x - 5.0f, 4.0f, (float) x + 5.0f, 4.0f, (float) x, 13.0f);
        g.setColour (c);
        g.fillPath (flag);
    }
}
}
