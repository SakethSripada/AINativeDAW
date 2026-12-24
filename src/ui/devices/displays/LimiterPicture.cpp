#include "LimiterPicture.h"
#include "ui/theme/DeviceSurface.h"

namespace daw::ui
{
void LimiterPicture::resized()
{
    DeviceDisplay::resized();
    points.assign ((std::size_t) juce::jmax (2, juce::roundToInt ((float) getWidth() / step) + 1), {});
    next = 0;
    quietFrames = (int) points.size() + 1;
}

void LimiterPicture::refresh()
{
    DeviceDisplay::refresh();
    const bool isPlaying = device.workspace.transport.isPlaying();
    quietFrames = isPlaying ? 0 : quietFrames + 1;
    if (quietFrames > (int) points.size() || points.empty()) return;           // rests once all has moved out

    points[next] = { isPlaying ? device.meter (1) : quietest, isPlaying ? device.meter (0) : 0.0f };
    held = juce::jmax (points[next].reduction, held - juce::jmax (0.02f, held * 0.03f), 0.0f);
    next = (next + 1) % points.size();
    repaint();
}

std::vector<DeviceDisplay::Handle> LimiterPicture::handles() const
{
    const float ceiling = value ("ceiling");
    return { { "Ceiling", { (float) getWidth() * 0.5f, yOf (ceiling) }, {}, { "ceiling", [this] (float y) { return levelAt (y); } }, false, true },
             { "Gain", { (float) getWidth() * 0.5f, yOf (ceiling - value ("gain")) }, {}, { "gain", [this, ceiling] (float y) { return ceiling - levelAt (y); } }, false, true } };
}

void LimiterPicture::drawGround (juce::Graphics& g)
{
    const PixelGrid grid (g);
    for (float db = -30.0f; db < loudest; db += 6.0f)
    {
        g.setColour (juce::Colours::white.withAlpha (db == 0.0f ? 0.12f : 0.045f));
        g.fillRect (grid.across (0.0f, yOf (db), (float) getWidth()));
        if (! hasLabels) continue;
        g.setColour (color::text3);
        drawText (g, juce::String (juce::roundToInt (db)), TextStyle::small, { getWidth() - 34, juce::roundToInt (yOf (db)) + 1, 26, 13 }, juce::Justification::centredRight);
    }
}

void LimiterPicture::drawShape (juce::Graphics& g)
{
    // Between the lines is what the gain has pushed against the ceiling.
    const float top = yOf (value ("ceiling")), low = yOf (value ("ceiling") - value ("gain"));
    g.setGradientFill (juce::ColourGradient::vertical (device.color().withAlpha (0.16f), top, device.color().withAlpha (0.03f), juce::jmax (top + 1.0f, low)));
    g.fillRect (juce::Rectangle<float>::leftTopRightBottom (0.0f, top, (float) getWidth(), low));
}

void LimiterPicture::draw (juce::Graphics& g)
{
    const float width = (float) getWidth(), height = (float) getHeight();
    const auto accent = device.color();
    juce::RectangleList<float> out, cut;
    out.ensureStorageAllocated ((int) points.size());
    for (std::size_t i = 0; i < points.size(); ++i)
    {
        const auto& p = points[(next + i) % points.size()];
        if (p.peak <= quietest) continue;
        const float x = (float) i * step, y = yOf (p.peak);
        out.addWithoutMerging ({ x, y, step, height - y });
        if (p.reduction > 0.05f) cut.addWithoutMerging (juce::Rectangle<float>::leftTopRightBottom (x, yOf (p.peak + p.reduction), x + step, y));
    }
    g.setGradientFill (juce::ColourGradient::vertical (accent, 0.0f, accent.interpolatedWith (juce::Colours::black, 0.72f), height));
    g.fillRectList (out);
    g.setColour (color::reduction.withAlpha (0.85f));
    g.fillRectList (cut);

    const PixelGrid grid (g);
    const auto current = currentHandle();
    const auto line = [&] (const char* name, const char* id, float db, bool isDashed, bool isAbove)
    {
        const bool isHeld = current == name;
        const float y = yOf (db), thick = isHeld ? 2.0f : juce::jmax (1.0f, grid.line());
        g.setColour (color::select.withAlpha (isHeld ? 1.0f : 0.85f));
        for (float x = 0.0f; x < width; x += isDashed ? 9.0f : width) g.fillRect (juce::Rectangle<float> (grid.x (x), grid.y (y), isDashed ? 5.0f : width, thick));
        if (! hasLabels && ! isHeld) return;
        const auto text = juce::String (name) + " " + parameterText (device.info (device.indexOf (id)), value (id));
        const int w = juce::roundToInt (textWidth (text, TextStyle::small)) + 12;
        const juce::Rectangle<int> label (8, juce::roundToInt (y) + (isAbove ? -20 : 5), w, 16);
        fillRounded (g, label.toFloat(), juce::Colour (0xb80c0d0f), size::radiusItem);
        g.setColour (color::select);
        drawText (g, text, TextStyle::small, label, juce::Justification::centred);
    };
    line ("Ceiling", "ceiling", value ("ceiling"), false, true);
    line ("Gain", "gain", value ("ceiling") - value ("gain"), true, false);

    if (held < 0.05f) return;
    const auto text = decibelText (-held) + " dB";
    const int w = juce::roundToInt (textWidth (text, TextStyle::strong)) + 14;
    const juce::Rectangle<int> label (getWidth() - w - (hasLabels ? 40 : 8), 6, w, 18);
    fillRounded (g, label.toFloat(), juce::Colour (0xd00c0d0f), size::radiusItem);
    g.setColour (color::reduction);
    drawText (g, text, TextStyle::strong, label, juce::Justification::centred);
}

//==============================================================================
void LoudnessPanel::refresh()
{
    DeviceDisplay::refresh();
    const std::array<float, 4> now { device.meter (3), device.meter (4), device.meter (5), device.meter (1) };
    bool hasMoved = false;
    for (std::size_t i = 0; i < now.size(); ++i) hasMoved = hasMoved || std::abs (now[i] - shown[i]) > 0.04f;
    if (! hasMoved) return;
    shown = now;
    repaint();
}

void LoudnessPanel::drawGround (juce::Graphics& g)
{
    const auto area = getLocalBounds().reduced (12, 8);
    g.setColour (color::text2);
    drawText (g, "Loudness now", TextStyle::small, area.withHeight (14));

    // A rail from quiet to loud, with the levels that services play songs at.
    const auto rail = area.toFloat().withY ((float) area.getY() + 48.0f).withHeight (6.0f);
    fillRounded (g, rail, juce::Colours::white.withAlpha (0.08f), 3.0f);
    g.setColour (color::text3);
    for (int lufs : { -30, -23, -14, -6 })
    {
        const float x = rail.getX() + (1.0f - (float) lufs / quietest) * rail.getWidth();
        g.fillRect (juce::Rectangle<float> (x, rail.getBottom() + 2.0f, 1.0f, 3.0f));
        drawText (g, juce::String (lufs), TextStyle::tiny, { juce::roundToInt (x) - 15, juce::roundToInt (rail.getBottom()) + 5, 30, 11 }, juce::Justification::centred);
    }

    const char* names[] { "Whole song", "Range", "Highest peak" };
    const int each = isTall() ? 26 : 19, first = area.getBottom() - 3 * each;
    for (int i = 0; i < 3; ++i)
    {
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.fillRect (PixelGrid (g).across ((float) area.getX(), (float) (first + i * each), (float) area.getWidth()));
        g.setColour (color::text2);
        drawText (g, names[i], TextStyle::small, { area.getX(), first + i * each, area.getWidth(), each });
    }
}

void LoudnessPanel::draw (juce::Graphics& g)
{
    const auto area = getLocalBounds().reduced (12, 8);
    const auto text = [] (float v) { return v > -70.0f ? decibelText (v) : decibelText (-100.0); };
    g.setColour (color::text);
    drawText (g, text (shown[shortTerm]) + " LUFS", isTall() ? TextStyle::readout : TextStyle::display, area.withTrimmedTop (15).withHeight (28));

    const auto rail = area.toFloat().withY ((float) area.getY() + 48.0f).withHeight (6.0f);
    const auto lengthOf = [&] (float lufs) { return juce::jlimit (0.0f, 1.0f, 1.0f - lufs / quietest) * rail.getWidth(); };
    if (const float length = lengthOf (shown[shortTerm]); length > 3.0f) fillRounded (g, rail.withWidth (length), device.color(), 3.0f);
    if (shown[integrated] > quietest)
    {
        g.setColour (color::select);
        g.fillRect (juce::Rectangle<float> (rail.getX() + lengthOf (shown[integrated]) - 1.0f, rail.getY() - 3.0f, 2.0f, rail.getHeight() + 6.0f));
    }

    const juce::String values[] { text (shown[integrated]) + " LUFS", (shown[range] > 0.0f ? decibelText (shown[range]) : juce::String ("0.0")) + " LU", text (shown[peak]) + " dB" };
    const int each = isTall() ? 26 : 19, first = area.getBottom() - 3 * each;
    for (int i = 0; i < 3; ++i) drawText (g, values[i], TextStyle::small, { area.getX(), first + i * each, area.getWidth(), each }, juce::Justification::centredRight);
}
}
