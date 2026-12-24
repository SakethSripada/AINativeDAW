#include "EchoHops.h"
#include "dsp/control/TempoSync.h"
#include <algorithm>
#include <cmath>
#include <map>

namespace daw::ui
{
juce::String EchoHops::placeText (int quarters, const notation::Meter& meter)
{
    const int counts = quarters * meter.bottom / 4;         // in 6/8 each eighth is counted
    return juce::String (1 + counts / meter.top) + "." + juce::String (1 + counts % meter.top);
}

int EchoHops::nearestNote (double seconds, double tempo)
{
    const double beats = juce::jmax (1.0e-4, seconds * tempo / 60.0);
    int nearest = 0;
    for (int i = 1; i < (int) dsp::noteLengthNames.size(); ++i)
        if (std::abs (std::log2 (dsp::noteLengthBeats (i) / beats)) < std::abs (std::log2 (dsp::noteLengthBeats (nearest) / beats))) nearest = i;
    return nearest;
}

double EchoHops::secondsOf (bool isRight) const
{
    const double base = device.isOn ("sync") ? dsp::noteLengthBeats (device.choice (isRight ? "rightNote" : "leftNote")) * 60.0 / tempo
                                             : value (isRight ? "rightTime" : "leftTime") * 0.001;
    return base * (1.0 + value ("offset") * 0.01);
}

/** Room for a few echoes, in steps, so that the drawing doesn't stretch all the time. */
double EchoHops::span() const
{
    const double wanted = 4.2 * juce::jmax (secondsOf (false), secondsOf (true));
    double seconds = 60.0 / tempo / 64.0;
    while (seconds < wanted) seconds *= 2.0;
    return seconds;
}

void EchoHops::build()
{
    balls.clear();                                          // the first ones are there even in silence, since they are dragged
    const double all = span(), first = secondsOf (false), second = secondsOf (true);
    const float feedback = device.isOn ("freeze") ? 1.0f : value ("feedback") * 0.01f;
    const auto add = [&] (double at, float level, bool isRight, int round) { balls.push_back ({ at, level, isRight, round, { xOf (at), yOf (isRight) } }); };

    if (mode() == Mode::pingPong)
    {
        double at = first;
        float level = 1.0f;
        for (int i = 0; i < 64 && at < all && (level > 0.01f || i < 3); ++i, level *= feedback)
        {
            add (at, level, i % 2 == 1, i);
            at += i % 2 == 1 ? first : second;
        }
        return;
    }

    for (const bool isRight : { false, true })
    {
        const double each = isRight ? second : first;
        float level = 1.0f;
        for (int i = 1; i < 64 && i * each < all && (level > 0.01f || i < 3); ++i, level *= feedback) add (i * each, level, isRight, i - 1);
    }
    std::ranges::stable_sort (balls, {}, &Ball::seconds);
}

void EchoHops::refresh()
{
    // Echoes in time follow the song.
    if (const double t = device.workspace.scene.tempoAt (device.workspace.transport.position()); std::exchange (tempo, t) != t) resized();

    now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    const float level = device.workspace.transport.isPlaying() ? juce::jlimit (0.0f, 1.0f, 1.0f + (device.meter (0) + 3.0f) / 36.0f) : 0.0f;
    heard.add (now, level);
    if (level > 0.0f) lastSound = now;
    const bool wasLit = std::exchange (lit, now - lastSound < juce::jmin (span(), 16.0));
    if (lit || wasLit) repaint();
    DeviceDisplay::refresh();
}

/** The more the high cut takes, the sooner they are dark. */
juce::Colour EchoHops::colorOf (const Ball& b) const
{
    const float cut = juce::jlimit (0.0f, 1.0f, 1.0f - std::log2 (value ("highCut") / 500.0f) / 5.3f);
    return device.color().interpolatedWith (juce::Colour (0xff5a4fb8), juce::jlimit (0.0f, 1.0f, (float) b.round * (0.04f + 0.32f * cut)));
}

std::vector<DeviceDisplay::Handle> EchoHops::handles() const
{
    std::vector<Handle> result;
    const auto kind = mode();
    const bool isSynced = device.isOn ("sync");
    const double perPixel = span() / (right() - left()), scale = 1.0 / (1.0 + value ("offset") * 0.01);

    // `before` is what has passed when this side begins to count.
    const auto time = [&] (const char* note, const char* free, double before)
    {
        const auto seconds = [=, from = left()] (float x) { return juce::jmax (0.0, ((double) (x - from) * perPixel - before) * scale); };
        return isSynced ? Axis { note, [seconds, t = tempo] (float x) { return (double) nearestNote (seconds (x), t); } }
                        : Axis { free, [seconds] (float x) { return seconds (x) * 1000.0; } };
    };
    const auto find = [&] (bool isRight, int round) { return std::ranges::find_if (balls, [&] (const Ball& b) { return b.isRight == isRight && b.round == round; }); };

    if (const auto b = find (false, 0); b != balls.end())
        result.push_back ({ kind == Mode::midSide ? "Middle time" : "Left time", b->at, time ("leftNote", "leftTime", 0.0), {} });
    const bool bounces = kind == Mode::pingPong;
    if (const auto b = find (true, bounces ? 1 : 0); b != balls.end())
        result.push_back ({ kind == Mode::midSide ? "Side time" : "Right time", b->at, time ("rightNote", "rightTime", bounces ? secondsOf (false) : 0.0), {} });

    // It stays where it is, and grows as it is pulled up.
    if (const auto b = find (false, bounces ? 2 : 1); b != balls.end() && ! device.isOn ("freeze"))
        result.push_back ({ "Feedback", b->at, {}, { "feedback", [] (float y) { return (double) -y; } }, false, false, juce::Point<float> { b->at.x, -value ("feedback") } });
    return result;
}

void EchoHops::drawBeats (juce::Graphics& g) const
{
    juce::ColourGradient light (juce::Colour (0xff101728).interpolatedWith (device.color(), 0.14f), 0.0f, middle(), juce::Colour (0xff0c0f17), (float) getWidth() * 0.7f, middle(), true);
    g.setGradientFill (light);
    g.fillAll();

    const PixelGrid grid (g);
    const auto white = juce::Colours::white;
    const float top = 16.0f, tall = (float) getHeight() - 32.0f, across = right() - left();
    const double beats = span() * tempo / 60.0;
    for (int i = 0; i <= 16; ++i)
    {
        g.setColour (white.withAlpha (i % 2 != 0 ? 0.03f : i % 8 != 0 ? 0.06f : 0.13f));
        g.fillRect (grid.down (left() + across * (float) i / 16.0f, top, tall));
    }
    g.setColour (white.withAlpha (0.12f));
    g.fillRect (grid.across (left() - 8.0f, middle(), across + 16.0f));
    if (! hasLabels) return;

    g.setColour (color::text2);
    const bool isMidSide = mode() == Mode::midSide;
    drawText (g, isMidSide ? "Middle" : "Left", TextStyle::small, { 14, juce::roundToInt (yOf (false)) - 7, 44, 14 });
    drawText (g, isMidSide ? "Sides" : "Right", TextStyle::small, { 14, juce::roundToInt (yOf (true)) - 7, 44, 14 });

    g.setColour (color::text3);
    for (int i = 0; i < 8; ++i)
    {
        // Places in the bar while beats are far enough apart, or else times.
        const double beat = beats * i / 8.0;
        const auto text = beats > 7.5 ? placeText (juce::roundToInt (beat), device.workspace.scene.bars().at (device.workspace.transport.position()).meter) : i == 0 ? juce::String ("0") : timeText (span() * i / 8.0 * 1000.0);
        drawText (g, text, TextStyle::small, { juce::roundToInt (left() + across * (float) i / 8.0f) + 4, getHeight() - 17, 60, 14 });
    }
}

void EchoHops::drawBall (juce::Graphics& g, juce::Point<float> at, float r, juce::Colour c, float alpha) const
{
    const auto square = [&] (float radius) { return juce::Rectangle<float> (2.0f * radius, 2.0f * radius).withCentre (at); };
    g.setGradientFill (juce::ColourGradient (c.withAlpha (0.42f * alpha), at, c.withAlpha (0.0f), at.translated (r * 2.3f, 0.0f), true));
    g.fillEllipse (square (r * 2.3f));
    drawDot (g, at, 2.0f * r, juce::Colour (0xff0d111c));                 // so that no line shows through a faint one
    g.setGradientFill (juce::ColourGradient (c.interpolatedWith (juce::Colours::white, 0.45f).withAlpha (alpha), at.translated (-r * 0.3f, -r * 0.35f), c.withAlpha (alpha), at.translated (r * 1.05f, -r * 0.35f), true));
    g.fillEllipse (square (r));
}

void EchoHops::drawShape (juce::Graphics& g)
{
    const auto accent = device.color();
    const juce::Point<float> source { left(), middle() };
    drawBeats (g);

    // One path for echoes that bounce, or else one for each side.
    std::map<bool, juce::Point<float>> ends;
    for (auto& b : balls)
    {
        const bool path = mode() != Mode::pingPong && b.isRight;
        const auto from = ends.contains (path) ? ends[path] : source;
        juce::Path hop;
        const float bend = (b.at.x - from.x) * 0.48f, arch = std::abs (b.at.y - from.y) < 1.0f ? (b.isRight ? 1.0f : -1.0f) * juce::jmin (26.0f, bend * 0.5f) : 0.0f;
        hop.startNewSubPath (from);
        hop.cubicTo (from.x + bend, from.y - arch, b.at.x - bend, b.at.y - arch, b.at.x, b.at.y);
        g.setColour (juce::Colours::white.interpolatedWith (accent, juce::jmin (1.0f, (float) b.round / 6.0f)).withAlpha (0.5f * juce::jmax (0.12f, juce::jmin (1.0f, std::sqrt (b.level)))));
        g.strokePath (hop, juce::PathStrokeType (1.6f));
        ends[path] = b.at;
    }

    // Diffusion smears each over the time after it.
    if (const float blur = value ("diffusion") * 0.01f; blur > 0.0f)
        for (auto& b : balls)
        {
            const float r = radiusOf (b.level), length = r + blur * (float) (secondsOf (b.isRight) / span()) * (right() - left()) * 0.9f;
            g.setGradientFill (juce::ColourGradient (colorOf (b).withAlpha (0.45f * juce::jmin (1.0f, b.level)), b.at.x, 0.0f, colorOf (b).withAlpha (0.0f), b.at.x + length, 0.0f, false));
            g.fillEllipse (juce::Rectangle<float> (b.at.x - r, b.at.y - r * 0.8f, r + length, r * 1.6f));
        }

    drawBall (g, source, measure() * 0.092f, juce::Colour (0xffe8edf6), 1.0f);
    for (auto b = balls.rbegin(); b != balls.rend(); ++b) drawBall (g, b->at, juce::jmax (1.5f, radiusOf (b->level)), colorOf (*b), 0.35f + 0.65f * juce::jmin (1.0f, b->level));
}

void EchoHops::draw (juce::Graphics& g)
{
    if (! lit) return;
    const float wobble = value ("modulationDepth") * 0.04f, rate = value ("modulationRate");
    for (auto& b : balls)
    {
        const float light = heard.at (b.seconds) * juce::jmin (1.0f, 0.4f + 0.6f * b.level);
        if (light < 0.05f) continue;
        const float sway = wobble * std::sin (juce::MathConstants<float>::twoPi * rate * (float) now + (float) b.round);
        const auto at = b.at.translated (0.0f, sway);
        const float r = juce::jmax (1.5f, radiusOf (b.level));
        if (light > 0.2f)
        {
            const auto halo = colorOf (b).interpolatedWith (juce::Colours::white, 0.4f);
            g.setGradientFill (juce::ColourGradient (halo.withAlpha (0.6f * light), at, halo.withAlpha (0.0f), at.translated (r * 1.7f, 0.0f), true));
            g.fillEllipse (juce::Rectangle<float> (r * 3.4f, r * 3.4f).withCentre (at));
        }
        drawDot (g, at, r * 2.0f, juce::Colours::white.withAlpha (0.55f * light));
    }
}
}
