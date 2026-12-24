#include "ResponsePicture.h"
#include "dsp/control/TempoSync.h"
#include "dsp/devices/convolution/ConvolutionDevice.h"
#include "ui/theme/DeviceSurface.h"

namespace daw::ui
{
ResponsePicture::ResponsePicture (ShownDevice& d) : DeviceDisplay (d)       { keepLayers (0.12f); }

void ResponsePicture::refresh()
{
    if (const double now = device.workspace.scene.tempoAt (device.workspace.transport.position()); std::exchange (tempo, now) != now && device.isOn ("predelaySync")) renewShape();

    const auto* reverb = device.processor<dsp::ConvolutionDevice>();
    if (auto now = reverb != nullptr ? reverb->outline() : nullptr; now != outline)
    {
        outline = std::move (now);
        renewShape();
    }

    audibleSeconds = measureAudible();

    // The ruler stays while an edge is dragged, so that the edge stays under the pointer.
    if (const double now = wantedSpan(); ! device.isChanging() && std::exchange (shownSpan, now) != now) renewShape();
    if (file.refresh()) repaint();
    if (listen()) repaint();
    DeviceDisplay::refresh();
}

/** Remembers what came in. True while any of it is on its way through the picture. */
bool ResponsePicture::listen()
{
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    const float level = device.workspace.transport.isPlaying() ? juce::jlimit (0.0f, 1.0f, 1.0f + (device.meter (0) + 3.0f) / 42.0f) : 0.0f;
    heard.add (now, level);
    if (level > 0.0f) lastSound = now;

    const bool wasLit = std::exchange (lit, now - lastSound < predelay() + shownSpan);
    return lit || wasLit;
}

double ResponsePicture::measureAudible() const
{
    if (outline == nullptr || outline->seconds <= 0.0 || device.isOn ("reverse")) return whole();

    auto last = dsp::ImpulseOutline::numColumns;
    while (last > 1 && juce::jmax (outline->levels[0][last - 1], outline->levels[1][last - 1]) <= quietest) --last;
    if (last < dsp::ImpulseOutline::numColumns) return outline->seconds * (double) last / (double) dsp::ImpulseOutline::numColumns;

    // It is cut off while it can still be seen. Its end lies 100 dB down, and most fall in a straight line.
    return juce::jmax (outline->seconds, whole() * -quietest / 100.0);
}

double ResponsePicture::predelay() const
{
    return device.isOn ("predelaySync") ? dsp::noteLengthBeats (device.choice ("predelayNote")) * 60.0 / tempo : value ("predelay") * 0.001;
}

double ResponsePicture::wantedSpan() const
{
    const double wanted = 1.06 * (predelay() + audible());
    double seconds = 0.05;
    for (int step = 0; seconds < wanted; ++step) seconds *= step % 3 == 1 ? 2.5 : 2.0;             // 0.1, 0.25, 0.5, 1 ...
    return seconds * 0.8 >= wanted ? seconds * 0.8 : seconds;
}

float ResponsePicture::heightAt (std::size_t ear, float fromX, float toX) const
{
    if (outline == nullptr || outline->seconds <= 0.0) return 0.0f;
    const auto columnAt = [&] (float x) { return (secondsAt (x) - predelay()) / outline->seconds * (double) dsp::ImpulseOutline::numColumns; };
    const int from = (int) std::floor (columnAt (fromX)), to = juce::jmax (from + 1, (int) std::ceil (columnAt (toX)));

    float highest = quietest;
    for (int i = juce::jmax (0, from); i < juce::jmin (to, (int) dsp::ImpulseOutline::numColumns); ++i) highest = juce::jmax (highest, outline->levels[ear][(std::size_t) i]);
    return juce::jlimit (0.0f, 1.0f, 1.0f - highest / quietest);
}

std::vector<DeviceDisplay::Handle> ResponsePicture::handles() const
{
    const double start = predelay(), all = whole(), seen = audible(), size = value ("size"), decay = value ("decay"), end = juce::jmin (seen, all * value ("length") * 0.01);
    const auto seconds = [span = shownSpan, width = getWidth()] (float x) { return (double) x / width * span; };

    // What lies behind the last that can be seen is as good as the whole.
    std::vector<Handle> result { { "End", { xOf (start + end), 0.0f }, { "length", [=] (float x) { const double at = seconds (x) - start; return at >= seen ? 100.0 : 100.0 * at / all; } }, {}, true },
                                 { "Size", { xOf (start + seen), bottom() - 8.0f }, { "size", [=] (float x) { return size * juce::jmax (0.01, seconds (x) - start) / seen; } }, {} } };

    // It softens the end of one that plays backward.
    if (! device.isOn ("reverse"))
    {
        const float risen = xOf (start + value ("attack") * 0.001);
        result.push_back ({ "Attack", { juce::jmax (9.0f, risen), 10.0f }, { "attack", [=] (float x) { return (seconds (x) - start) * 1000.0; } }, {}, false, false, juce::Point<float> { risen, 10.0f } });

        // On the tail, a third of the way along: twice as far below the top there is half the decay.
        const float at = xOf (start + end * 0.33), level = juce::jlimit (0.08f, 0.94f, heightAt (0, at - 6.0f, at + 6.0f)), top = middle() - reach(), tall = reach();
        const double fallen = 1.0 - level;
        result.push_back ({ "Decay", { at, middle() - reach() * level }, {}, { "decay", [=] (float y) { return decay * fallen / juce::jmax (0.02, (double) (y - top) / tall); } } });
    }

    if (! device.isOn ("predelaySync"))
        result.push_back ({ "Predelay", { juce::jmax (9.0f, xOf (start)), middle() }, { "predelay", [=] (float x) { return seconds (x) * 1000.0; } }, {}, false, false, juce::Point<float> { xOf (start), middle() } });
    return result;
}

void ResponsePicture::drawGround (juce::Graphics& g)
{
    const PixelGrid grid (g);
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.fillRect (grid.across (0.0f, bottom(), (float) getWidth()));
    if (! hasLabels) return;
    g.setColour (color::text3);
    drawText (g, "Left ear", TextStyle::small, { getWidth() - 70, 6, 60, 14 }, juce::Justification::centredRight);
    drawText (g, "Right ear", TextStyle::small, { getWidth() - 70, juce::roundToInt (bottom()) - 34, 60, 14 }, juce::Justification::centredRight);
}

void ResponsePicture::drawShape (juce::Graphics& g)
{
    const PixelGrid grid (g);
    const float width = (float) getWidth(), mid = middle();

    for (int i = 1; i < 5; ++i)
    {
        const float x = width * (float) i / 5.0f;
        const double seconds = shownSpan * i / 5.0;
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        g.fillRect (grid.down (x, 0.0f, bottom()));
        g.setColour (color::text3);
        drawText (g, shownSpan < 1.0 ? juce::String (juce::roundToInt (seconds * 1000.0)) + " ms" : juce::String (seconds, shownSpan < 2.0 ? 2 : 1) + " s", TextStyle::small,
                  { juce::roundToInt (x) - 25, getHeight() - 15, 50, 14 }, juce::Justification::centred);
    }

    // The body of the sound, faintly, and over it a bar for each moment.
    const auto accent = device.color();
    juce::RectangleList<float> bars;
    juce::Path body;
    body.startNewSubPath (xOf (predelay()), mid);
    for (std::size_t ear = 0; ear < 2; ++ear)
    {
        const float up = ear == 0 ? -1.0f : 1.0f;
        const int count = getWidth() / barStep;
        for (int k = 0; k < count; ++k)
        {
            const int i = ear == 0 ? k : count - 1 - k;
            const float x = (float) (i * barStep), tall = heightAt (ear, x, x + (float) barStep) * reach();
            if (tall < 0.5f) continue;
            body.lineTo (x + 1.0f, mid + up * tall);
            bars.addWithoutMerging (ear == 0 ? juce::Rectangle<float> (x, mid - tall, 2.0f, tall) : juce::Rectangle<float> (x, mid, 2.0f, tall));
        }
    }
    body.closeSubPath();
    g.setColour (accent.withAlpha (0.13f));
    g.fillPath (body);

    juce::ColourGradient tone (accent.interpolatedWith (juce::Colours::white, 0.25f), 0.0f, mid - reach(), accent.interpolatedWith (juce::Colours::white, 0.25f), 0.0f, mid + reach(), false);
    tone.addColour (0.5, accent.interpolatedWith (juce::Colours::black, 0.62f));
    g.setGradientFill (tone);
    g.fillRectList (bars);

    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillRect (grid.across (0.0f, mid, width));

    // The fade and the gap before the space are lines of their own, since the picture doesn't show where they end.
    const float start = xOf (predelay()), risen = xOf (predelay() + value ("attack") * 0.001);
    if (risen > start + 1.0f && ! device.isOn ("reverse"))
    {
        g.setColour (color::select.withAlpha (0.5f));
        g.drawLine (start, mid, risen, 10.0f, 1.2f);
        g.drawLine (start, mid, risen, bottom() - 10.0f, 1.2f);
    }
    if (start > 1.0f)
    {
        g.setColour (color::select.withAlpha (0.4f));
        g.fillRect (grid.across (0.0f, mid, start));
    }

    // What the end cuts off.
    if (const float end = xOf (predelay() + whole() * value ("length") * 0.01); end < width - 3.0f && value ("length") < 100.0f)
    {
        g.setColour (juce::Colours::black.withAlpha (0.28f));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (end, 0.0f, width, bottom()));
    }
}

void ResponsePicture::draw (juce::Graphics& g)
{
    if (lit)
    {
        // Bars of the same brightness are filled together.
        static constexpr int numTones = 6;
        std::array<juce::RectangleList<float>, numTones> tones;
        const double start = predelay();
        const float mid = middle();
        for (int x = juce::jmax (0, (int) xOf (start) / barStep * barStep); x < getWidth(); x += barStep)
        {
            const float level = heard.at (juce::jmax (0.0, secondsAt ((float) x) - start));
            const int tone = juce::jmin (numTones, juce::roundToInt (level * numTones)) - 1;
            if (tone < 0) continue;
            const float up = heightAt (0, (float) x, (float) (x + barStep)) * reach() * level, down = heightAt (1, (float) x, (float) (x + barStep)) * reach() * level;
            if (up + down > 1.0f) tones[(std::size_t) tone].addWithoutMerging ({ (float) x, mid - up, 2.0f, up + down });
        }

        const auto light = device.color().interpolatedWith (juce::Colours::white, 0.75f);
        for (int i = 0; i < numTones; ++i)
        {
            g.setColour (light.withAlpha (0.12f + 0.68f * (float) (i + 1) / (float) numTones));
            g.fillRectList (tones[(std::size_t) i]);
        }
    }

    if (outline == nullptr)
    {
        g.setColour (color::text2);
        drawText (g, "The space is being worked out", TextStyle::body, getLocalBounds().withHeight (juce::roundToInt (bottom())), juce::Justification::centred);
    }

    // On the right, where the tail has faded.
    if (! file.isWrong() && ! file.isUsed()) return;
    g.setColour (file.isWrong() ? color::meterMid : color::text);
    drawText (g, file.isWrong() ? "A built-in space plays: " + file.text() : file.text(), TextStyle::small,
              getLocalBounds().withTrimmedLeft (getWidth() / 3).withTrimmedRight (hasLabels ? 78 : 10).withY (juce::roundToInt (bottom()) - 34).withHeight (14), juce::Justification::centredRight);
}

void ResponsePicture::filesDropped (const juce::StringArray& files, int, int)
{
    isDropTarget = false;
    repaint();
    file.set (files[0]);
}

void ResponsePicture::paintOverChildren (juce::Graphics& g)
{
    if (isDropTarget) drawSolidRing (g, getLocalBounds().toFloat(), size::radiusSheet);
}
}
