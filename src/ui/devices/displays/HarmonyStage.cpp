#include "HarmonyStage.h"
#include "model/MusicalKey.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
using namespace dsp::harmony;

namespace
{
constexpr float edge = 14.0f;
constexpr double quietest = -30.0, loudest = 6.0;       // what fits on the stage

std::string idOf (std::size_t voice, Voice parameter)   { return std::string (table[indexOf (voice, parameter)].id); }
}

juce::Point<float> HarmonyStage::placeOf (double pan, double level) const
{
    const double height = (juce::jlimit (quietest, loudest, level) - quietest) / (loudest - quietest);
    return { edge + (float) (pan * 0.005 + 0.5) * ((float) getWidth() - 2 * edge), (float) getHeight() - edge - (float) height * ((float) getHeight() - 2 * edge) };
}

std::vector<DeviceDisplay::Handle> HarmonyStage::handles() const
{
    const auto panAt = [this] (float x)     { return juce::jlimit (-100.0, 100.0, ((double) (x - edge) / juce::jmax (1.0f, (float) getWidth() - 2 * edge) - 0.5) * 200.0); };
    const auto levelAt = [this] (float y)   { return juce::jlimit (quietest, loudest, quietest + (loudest - quietest) * (double) ((float) getHeight() - edge - y) / juce::jmax (1.0f, (float) getHeight() - 2 * edge)); };
    std::vector<Handle> result { { "Lead", placeOf (0, value ("lead")), {}, { "lead", levelAt } } };

    for (std::size_t v = 0; v < numVoices; ++v)
        if (device.isOn (::daw::ui::idOf (v, on)))
            result.push_back ({ "Voice " + juce::String (v + 1), placeOf (value (::daw::ui::idOf (v, pan)), value (::daw::ui::idOf (v, level))),
                                { ::daw::ui::idOf (v, pan), panAt }, { ::daw::ui::idOf (v, level), levelAt } });

    return result;
}

void HarmonyStage::refresh()
{
    DeviceDisplay::refresh();
    const bool isPlaying = device.workspace.transport.isPlaying();
    bool hasMoved = false;
    for (std::size_t i = 0; i < pitches.size(); ++i)
    {
        const float now = isPlaying ? device.meter (i == 0 ? 0 : 2 + i) : -1.0f;
        hasMoved = hasMoved || std::abs (now - pitches[i]) > 0.02f;
        pitches[i] = now;
    }
    if (hasMoved) repaint();
}

void HarmonyStage::drawGround (juce::Graphics& g)
{
    const PixelGrid grid (g);
    const auto middle = placeOf (0, 0);
    const float width = (float) getWidth(), height = (float) getHeight();

    // Boards that run toward the back, and a line where all are as loud as they came in.
    g.setColour (juce::Colours::white.withAlpha (0.035f));
    for (int i = -8; i <= 8; ++i) g.drawLine (middle.x + (float) i * width * 0.05f, 0.0f, middle.x + (float) i * width * 0.09f, height, 1.0f);
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.fillRect (grid.across (0.0f, middle.y, width));
    g.setColour (color::text3);
    drawText (g, "0 dB", TextStyle::small, { getWidth() - 44, juce::roundToInt (middle.y) + 1, 36, 14 }, juce::Justification::centredRight);
    drawText (g, "Left", TextStyle::small, { 10, getHeight() - 18, 40, 14 });
    drawText (g, "Right", TextStyle::small, { getWidth() - 50, getHeight() - 18, 40, 14 }, juce::Justification::centredRight);
}

/** Head and shoulders behind the point that is dragged, lit while the voice sings. */
void HarmonyStage::drawSinger (juce::Graphics& g, juce::Point<float> at, const juce::String& name, juce::Colour tint, float pitch) const
{
    const float size = juce::jlimit (15.0f, 26.0f, (float) getHeight() * 0.10f);
    const bool isSinging = pitch > 0.0f;
    if (isSinging)
    {
        g.setGradientFill (juce::ColourGradient (tint.withAlpha (0.34f), at, tint.withAlpha (0.0f), at.translated (size * 2.6f, 0.0f), true));
        g.fillEllipse (juce::Rectangle<float> (size * 5.2f, size * 5.2f).withCentre (at));
    }

    juce::Path shoulders;
    shoulders.startNewSubPath (at.x - size * 1.15f, at.y + size * 1.95f);
    shoulders.quadraticTo (at.x - size * 1.05f, at.y + size * 0.82f, at.x, at.y + size * 0.78f);
    shoulders.quadraticTo (at.x + size * 1.05f, at.y + size * 0.82f, at.x + size * 1.15f, at.y + size * 1.95f);
    shoulders.closeSubPath();
    const auto body = tint.interpolatedWith (juce::Colour (0xff141517), isSinging ? 0.30f : 0.58f);
    g.setGradientFill (juce::ColourGradient::vertical (body, at.y + size * 0.7f, body.withAlpha (0.15f), at.y + size * 1.95f));
    g.fillPath (shoulders);
    drawDot (g, at, size * 1.30f, body);

    const auto note = isSinging ? pitchName (juce::roundToInt (pitch)) : juce::String();
    const auto box = juce::Rectangle<float> (90.0f, 14.0f).withCentre ({ juce::jlimit (46.0f, (float) getWidth() - 46.0f, at.x), juce::jmin ((float) getHeight() - 8.0f, at.y + size * 1.35f) });
    g.setColour (color::text);
    drawText (g, note.isEmpty() ? name : name + "  " + note, TextStyle::smallStrong, box.toNearestInt(), juce::Justification::centred);
}

void HarmonyStage::draw (juce::Graphics& g)
{
    drawSinger (g, placeOf (0, value ("lead")), "Lead", juce::Colour (0xffc9ccd0), pitches[0]);
    for (std::size_t v = 0; v < numVoices; ++v)
        if (device.isOn (::daw::ui::idOf (v, on)))
            drawSinger (g, placeOf (value (::daw::ui::idOf (v, pan)), value (::daw::ui::idOf (v, level))), juce::String (v + 1), device.color(), pitches[v + 1]);
}
}
