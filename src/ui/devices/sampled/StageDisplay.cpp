#include "StageDisplay.h"
#include "dsp/core/Random.h"
#include "ui/theme/Icons.h"
#include "ui/theme/Surface.h"
#include <cmath>

namespace daw::ui
{
namespace
{
const juce::Colour warm (0xfffff4e0), bright (0xfffff6dc), lamp (0xffffcd8c);
constexpr float pianoLength = 1.42f;                    // of the width of its keyboard
constexpr int numFrets = 13;

/** The strings of a neck from the lowest up, as keys. */
std::span<const int> tuningOf (StageDisplay::Family f)
{
    static constexpr int guitar[] { 40, 45, 50, 55, 59, 64 }, bass[] { 28, 33, 38, 43 }, bowed[] { 36, 43, 50, 57 };
    if (f == StageDisplay::Family::guitar) return guitar;
    if (f == StageDisplay::Family::bass) return bass;
    return bowed;
}

/** Where a fret is along a string, from the nut, 0, to the end of the drawing, 1. */
float fretAt (float n)      { return (1.0f - std::exp2 (-n / 12.0f)) / (1.0f - std::exp2 (-(numFrets + 0.5f) / 12.0f)); }

/** A grand piano from above with its keyboard on the left, one unit wide. */
juce::Path outlineOfPiano()
{
    constexpr float l = pianoLength;
    juce::Path p;
    p.startNewSubPath (0.0f, 0.0f);
    p.lineTo (l * 0.30f, 0.0f);
    p.cubicTo (l * 0.55f, 0.0f, l * 0.56f, 0.36f, l * 0.72f, 0.47f);
    p.cubicTo (l * 0.86f, 0.55f, l, 0.60f, l, 0.80f);
    p.cubicTo (l, 0.96f, l * 0.94f, 1.0f, l * 0.86f, 1.0f);
    p.lineTo (0.0f, 1.0f);
    p.closeSubPath();
    return p;
}

juce::AffineTransform caseOfPiano()     { return juce::AffineTransform::scale (0.815f, 0.89f).translated (pianoLength * 0.155f, 0.055f); }
}

StageDisplay::Family StageDisplay::familyOf (const juce::String& category)
{
    if (category == "keys") return Family::piano;
    if (category == "guitar" || category == "pluck") return Family::guitar;
    if (category == "bass") return Family::bass;
    if (category == "strings") return Family::bowed;
    return Family::other;
}

int StageDisplay::numStrings() const
{
    return family() == Family::other ? 0 : family() == Family::piano ? pianoStrings : (int) tuningOf (family()).size();
}

void StageDisplay::resized()
{
    DeviceDisplay::resized();
    const float width = (float) getWidth(), height = (float) getHeight();
    if (family() == Family::piano)
    {
        const float size = juce::jmin (height * 0.76f, width * 0.58f / pianoLength);
        scene = juce::Rectangle<float> (size * pianoLength, size).withCentre ({ width - juce::jmax (size * pianoLength * 0.5f + 16.0f, width * 0.32f), height * 0.5f });
    }
    else scene = { width * 0.40f, height * 0.24f, width * 0.60f, height * 0.52f };
}

void StageDisplay::refresh()
{
    DeviceDisplay::refresh();
    const bool hasNewSound = std::exchange (shownCategory, picker.category()) != picker.category();
    if (hasNewSound) resized();
    const bool hasNewTitle = std::exchange (shownTitle, picker.title()) != picker.title(), hasNewText = std::exchange (shownText, picker.text()) != picker.text();
    if (hasNewSound || hasNewTitle || hasNewText) renewShape();

    notes.update (device, secondsNow());
    std::vector<Lit> now;
    if (numStrings() > 0)
        for (auto& n : notes.all())
            if (const auto s = stringOf (n); s.step > 0)
            {
                // A string has one note at a time.
                std::erase_if (now, [&] (auto& other) { return other.string == s.string; });
                now.push_back (s);
            }

    if (now == lit) return;
    for (auto* list : { &lit, &now })
        for (auto& s : *list)
        {
            const auto line = lineOf (s.string, 0.0f);
            repaint (juce::Rectangle<float> (line.getStart(), line.getEnd()).expanded (5.0f).getSmallestIntegerContainer());
        }
    lit = std::move (now);
}

StageDisplay::Lit StageDisplay::stringOf (const SoundingNotes::Note& n) const
{
    const double fade = n.isHeld ? std::exp (-0.35 * n.age) : std::exp (-0.35 * n.age) * juce::jmax (0.0, 1.0 - n.sinceRelease / 0.4);
    const int step = juce::roundToInt ((0.4 + 0.6 * n.velocity) * fade * steps);
    if (family() == Family::piano) return { juce::roundToInt ((float) (juce::jlimit (21, 108, n.key) - 21) / 87.0f * (pianoStrings - 1)), 0.0f, step };

    // The highest string that has the note.
    const auto tuning = tuningOf (family());
    int string = 0;
    for (int i = 0; i < (int) tuning.size(); ++i) if (tuning[(std::size_t) i] <= n.key) string = i;
    return { string, juce::jmin (0.92f, fretAt ((float) juce::jlimit (0, numFrets, n.key - tuning[(std::size_t) string]))), step };
}

/** The part of a string that sounds. High strings of a piano are short; on a neck a finger shortens them. */
juce::Line<float> StageDisplay::lineOf (int string, float from) const
{
    if (family() == Family::piano)
    {
        // The lowest is in front, where the case is longest.
        const float q = 1.0f - (float) string / (pianoStrings - 1), size = scene.getHeight(), y = scene.getY() + size * (0.075f + 0.85f * q), length = size * pianoLength;
        return { scene.getX() + length * 0.17f, y, scene.getX() + length * (0.30f + 0.66f * std::pow (q, 0.62f)), y + size * 0.015f };
    }
    const int count = numStrings();
    const float y = scene.getY() + scene.getHeight() * (0.07f + 0.86f * (float) (count - 1 - string) / (float) (count - 1));
    return { scene.getX() + scene.getWidth() * from, y, scene.getRight(), y };
}

//==============================================================================
void StageDisplay::drawGround (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat().reduced (1.0f);
    g.setGradientFill (juce::ColourGradient::vertical (juce::Colour (0xff17120e), area.getY(), juce::Colour (0xff241a12), area.getBottom()));
    g.fillRect (area);
    const juce::Point<float> light { area.getWidth() * 0.56f, area.getHeight() * 0.5f };
    g.setGradientFill ({ lamp.withAlpha (0.26f), light, lamp.withAlpha (0.0f), light.translated (area.getWidth() * 0.55f, 0.0f), true });
    g.fillRect (area);
}

juce::Rectangle<int> StageDisplay::wordsArea() const
{
    const int right = numStrings() > 0 ? juce::roundToInt (scene.getX()) - 14 : getWidth() - 14;
    return getLocalBounds().reduced (16, 12).withRight (juce::jmax (right, 120)).withTrimmedBottom (28);      // where the button is
}

void StageDisplay::drawShape (juce::Graphics& g)
{
    if (family() == Family::piano)       drawPiano (g);
    else if (family() != Family::other)  drawNeck (g);
    else                                 drawSign (g);

    auto area = wordsArea();
    const bool isLarge = getHeight() > 200;
    const auto style = isLarge ? TextStyle::readout : TextStyle::display;
    g.setColour (warm);
    for (auto& line : wrapText (shownTitle, style, area.getWidth(), 2)) drawText (g, line, style, area.removeFromTop (isLarge ? 28 : 22));
    area.removeFromTop (4);
    g.setColour (picker.message().isNotEmpty() ? color::meterHigh : warm.withAlpha (0.66f));
    const auto range = picker.keyRange();
    auto below = area;
    if (range.isNotEmpty()) below.removeFromBottom (18);
    for (auto& line : wrapText (shownText, TextStyle::small, area.getWidth(), below.getHeight() / 15)) drawText (g, line, TextStyle::small, below.removeFromTop (15));
    g.setColour (warm.withAlpha (0.66f));
    drawText (g, range, TextStyle::small, area.removeFromBottom (15));
}

void StageDisplay::drawPiano (juce::Graphics& g) const
{
    const float size = scene.getHeight(), length = size * pianoLength;
    const auto place = juce::AffineTransform::scale (size).translated (scene.getPosition());
    const auto body = outlineOfPiano();
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillPath (body, place.translated (5.0f, 8.0f));
    juce::ColourGradient lacquer (juce::Colour (0xff4a4138), scene.getPosition(), juce::Colour (0xff0f0d0c), scene.getPosition().translated (length * 0.7f, size), false);
    lacquer.addColour (0.45, juce::Colour (0xff221d19));
    g.setGradientFill (lacquer);
    g.fillPath (body, place);
    g.setColour (juce::Colour (0xffffe6be).withAlpha (0.28f));
    g.strokePath (body, juce::PathStrokeType (1.0f / size), place);

    // The open case: a golden frame over the soundboard.
    auto open = body;
    open.applyTransform (caseOfPiano().followedBy (place));
    juce::ColourGradient gold (juce::Colour (0xffd9a760), scene.getPosition(), juce::Colour (0xff6b4322), scene.getPosition().translated (length, size), false);
    gold.addColour (0.5, juce::Colour (0xffa8743a));
    g.setGradientFill (gold);
    g.fillPath (open);
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.strokePath (open, juce::PathStrokeType (1.5f));

    {
        const juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (open);
        g.setColour (juce::Colour (0xffffe2a0).withAlpha (0.28f));
        for (int i = 0; i < 5; ++i)
            g.drawLine (scene.getX() + length * 0.17f, scene.getY() + size * (0.06f + 0.235f * (float) i), scene.getX() + length * (0.62f + 0.10f * (float) i), scene.getY() + size * (0.15f + 0.235f * (float) i), size * 0.022f);
        for (int i = 0; i < pianoStrings; ++i)
        {
            const float low = 1.0f - (float) i / (pianoStrings - 1);
            g.setColour (juce::Colour (0xff281608).withAlpha (0.42f + 0.20f * low));
            g.drawLine (lineOf (i, 0.0f), 0.6f + 0.5f * low);
        }
        const auto dampers = juce::Rectangle<float> (scene.getX() + length * 0.225f, scene.getY() + size * 0.03f, size * 0.045f, size * 0.95f);
        g.setColour (juce::Colour (0xff181411));
        g.fillRect (dampers);
        g.setColour (juce::Colour (0xff4d4239));
        for (int i = 0; i < pianoStrings; ++i) g.fillRect (dampers.withHeight (size * 0.012f).withY (lineOf (i, 0.0f).getStartY() - size * 0.006f).reduced (1.0f, 0.0f));
    }

    // Four octaves, which is as many as can be told apart.
    constexpr int numWhite = 28;
    const auto keys = juce::Rectangle<float> (scene.getX() + length * 0.022f, scene.getY() + size * 0.03f, length * 0.095f, size * 0.94f);
    g.setColour (juce::Colour (0xff0a0908));
    g.fillRect (keys.expanded (2.5f));
    const float each = keys.getHeight() / numWhite;
    g.setGradientFill ({ juce::Colour (0xfffbf6ea), keys.getTopLeft(), juce::Colour (0xffd5ccb9), keys.getTopRight(), false });
    for (int i = 0; i < numWhite; ++i) g.fillRect (keys.withHeight (each - 0.8f).translated (0.0f, each * (float) i));
    g.setColour (juce::Colour (0xff16130f));
    for (int i = 0; i < numWhite - 1; ++i)
        if (constexpr std::array hasBlack { true, true, true, false, true, true, false }; hasBlack[(std::size_t) i % 7])
            g.fillRect (keys.withTrimmedLeft (keys.getWidth() * 0.42f).withHeight (each * 0.58f).withY (keys.getY() + each * ((float) i + 0.71f)));
}

void StageDisplay::drawNeck (juce::Graphics& g) const
{
    const auto board = scene.expanded (0.0f, 4.0f);
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.fillRect (board.expanded (0.0f, 4.0f));
    const bool isBowed = family() == Family::bowed;
    g.setGradientFill (juce::ColourGradient::vertical (juce::Colour (isBowed ? 0xff2c2522 : 0xff5a3a24), board.getY(), juce::Colour (isBowed ? 0xff120f0e : 0xff2e1c11), board.getBottom()));
    g.fillRect (board);

    {
        const juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (board.getSmallestIntegerContainer());
        dsp::Random random (5);
        g.setColour (juce::Colours::black.withAlpha (0.12f));
        for (int i = 0; i < 26; ++i)
        {
            const float y = board.getY() + board.getHeight() * random.unipolar();
            g.drawLine (board.getX(), y, board.getRight(), y + 4.0f * random.unipolar(), 1.0f + random.unipolar());
        }
    }

    // A bowed instrument has no frets.
    if (! isBowed)
        for (int i = 0; i <= numFrets; ++i)
        {
            const float x = board.getX() + board.getWidth() * fretAt ((float) i);
            g.setGradientFill ({ juce::Colour (0xfff3e7cf), x, 0.0f, juce::Colour (0xff8f816a), x + 3.0f, 0.0f, false });
            g.fillRect (x, board.getY(), i == 0 ? 5.0f : 2.6f, board.getHeight());
            if (i != 3 && i != 5 && i != 7 && i != 9) continue;
            const float middle = board.getX() + board.getWidth() * fretAt ((float) i - 0.5f);
            g.setColour (juce::Colour (0xffe6dcc6));
            g.fillEllipse (juce::Rectangle<float> (8.0f, 8.0f).withCentre ({ middle, board.getCentreY() }));
        }

    const int count = numStrings();
    for (int i = 0; i < count; ++i)
    {
        const auto line = lineOf (i, 0.0f);
        const float thickness = 0.9f + (family() == Family::bass ? 0.55f : 0.34f) * (float) (count - 1 - i);
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.drawLine (juce::Line<float> (line.getStart().translated (0.0f, 2.5f), line.getEnd().translated (0.0f, 2.5f)), 1.4f);
        g.setColour (juce::Colour (i >= count / 2 ? 0xffcfc7b8 : 0xffc79a5e));
        g.drawLine (line, thickness);
    }
}

/** For a family without a drawing of its own: the sign of the device, large and faint. */
void StageDisplay::drawSign (juce::Graphics& g) const
{
    g.setColour (warm.withAlpha (0.12f));
    drawGlyph (g, device.look().glyph, { (float) getWidth() * 0.74f, (float) getHeight() * 0.5f }, (float) getHeight() * 0.66f, 1.4f);
}

void StageDisplay::draw (juce::Graphics& g)
{
    for (auto& s : lit)
    {
        const auto line = lineOf (s.string, s.from);
        const float strength = (float) s.step / steps;
        g.setColour (juce::Colour (0xfffff0c8).withAlpha (0.28f * strength));
        g.drawLine (line, 6.0f);
        g.setColour (bright.withAlpha (juce::jmin (1.0f, 1.3f * strength)));
        g.drawLine (line, 1.8f);
    }
}

void StageDisplay::paintOverChildren (juce::Graphics& g)
{
    if (isDropTarget) drawSolidRing (g, getLocalBounds().toFloat(), size::radiusControl);
}

void StageDisplay::filesDropped (const juce::StringArray& files, int, int)
{
    isDropTarget = false;
    repaint();
    picker.use (files);
}
}
