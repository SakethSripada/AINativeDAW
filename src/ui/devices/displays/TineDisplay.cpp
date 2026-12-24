#include "TineDisplay.h"
#include "ui/theme/DeviceSurface.h"

namespace daw::ui
{
namespace
{
constexpr float leastSwing = 0.003f;                            // that can be seen
constexpr double blowSeconds = 0.16, shownHertz = 7.0;          // slow enough to be seen
const juce::Colour steel (0xffc3c9cf), darkSteel (0xff5d646b), felt (0xff8f3b35), copper (0xffb8743f);

void fillShaded (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c, float radius)
{
    g.setGradientFill (juce::ColourGradient::vertical (c.interpolatedWith (juce::Colours::white, 0.22f), r.getY(), c.darker (0.55f), r.getBottom()));
    g.fillRoundedRectangle (r, radius);
}
}

void TineDisplay::resized()
{
    DeviceDisplay::resized();
    auto area = getLocalBounds().toFloat();
    sound = area.removeFromRight (area.getWidth() * (area.getWidth() > 600.0f ? 0.34f : 0.30f)).reduced (12.0f, 10.0f);
    parts = area;
}

void TineDisplay::refresh()
{
    DeviceDisplay::refresh();
    notes.update (device, secondsNow());
    if (const auto before = std::exchange (now, movement()); before != now) repaintMoved (before);
}

/** The bar swings for seconds, but hammer and damper move only for a moment. */
void TineDisplay::repaintMoved (const Movement& before)
{
    const float u = unit();
    const auto mark = [this] (juce::Rectangle<float> r) { repaint (r.getSmallestIntegerContainer()); };
    mark (juce::Rectangle<float>::leftTopRightBottom (blockX(), restY() - 38.0f * u, tipX() + 4.0f, restY() + 31.0f * u));
    if (before.blow != now.blow) mark (juce::Rectangle<float>::leftTopRightBottom (hammerX() - 20.0f * u, restY(), hammerX() + 128.0f * u, parts.getBottom() - 9.0f * u));
    if (before.isHeld != now.isHeld) mark (damper().expanded (2.0f));
}

juce::Rectangle<float> TineDisplay::damper() const
{
    const float u = unit(), x = blockX() + (tipX() - blockX()) * 0.18f;
    return juce::Rectangle<float>::leftTopRightBottom (x - 11.0f * u, restY() + 3.0f * u, x + 11.0f * u, parts.getBottom() - 16.0f * u);
}

juce::Point<float> TineDisplay::pickup() const
{
    const float room = parts.getRight() - tipX();
    return { tipX() + room * (0.10f + 0.0030f * value ("pickupDistance")), restY() + value ("pickupPosition") * 0.40f * unit() };
}

/** A hard hammer stands a little higher, so that it can be set by moving it. */
juce::Point<float> TineDisplay::hammer() const       { return { hammerX(), restY() + (72.0f - value ("hardness") * 0.30f) * unit() }; }

juce::Rectangle<float> TineDisplay::bar() const      { return juce::Rectangle<float>::leftTopRightBottom (blockX(), restY() - 42.0f * unit(), tipX() + 6.0f, restY() + 14.0f * unit()); }

std::vector<DeviceDisplay::Handle> TineDisplay::handles() const
{
    const float room = parts.getRight() - tipX(), u = unit();
    Handle pole { "Pickup", pickup(),
               { "pickupDistance", [from = tipX() + room * 0.10f, room] (float x) { return juce::jlimit (0.0, 100.0, (double) ((x - from) / (room * 0.0030f))); } },
               { "pickupPosition", [from = restY(), u] (float y) { return juce::jlimit (0.0, 100.0, (double) ((y - from) / (0.40f * u))); } } };

    // The point on the hammer goes up with it, so it is drawn there.
    Handle head { "Hammer", hammer().translated (0.0f, 25.0f * u), {},
                  { "hardness", [from = restY(), u] (float y) { return juce::jlimit (0.0, 100.0, (double) ((97.0f - (y - from) / u) / 0.30f)); } } };
    head.isDrawn = false;
    return { std::move (pole), std::move (head) };
}

//==============================================================================
/** What the last note does to the parts, slowed down so that it can be seen. */
TineDisplay::Movement TineDisplay::movement() const
{
    Movement m;
    const auto* note = notes.latest();
    if (note == nullptr) return m;

    // As in the device: low notes ring longer, and the felt stops them once the key is let go.
    const double seconds = (isReed() ? 1.6 : 3.2) * value ("decay") * 0.01 * std::exp2 ((60 - note->key) / 24.0), stop = value ("damper") * 0.001;
    m.swing = note->velocity * (float) (std::exp (-note->age / juce::jmax (0.05, seconds * 0.4)) * std::exp (-5.0 * note->sinceRelease / juce::jmax (0.02, stop)));
    if (m.swing < leastSwing) m.swing = 0.0f;
    m.offset = m.swing * (float) std::sin (juce::MathConstants<double>::twoPi * shownHertz * note->age);
    m.blow = note->age < blowSeconds ? (float) (1.0 - note->age / blowSeconds) : 0.0f;
    m.isHeld = note->isHeld;
    return m;
}

void TineDisplay::drawGround (juce::Graphics& g)
{
    const float u = unit();

    // The rail that everything is screwed to.
    fillShaded (g, { parts.getX() + 10.0f, parts.getBottom() - 16.0f * u, parts.getWidth() - 20.0f, 7.0f * u }, juce::Colour (0xff34383c), 2.0f);
    g.setColour (juce::Colours::white.withAlpha (0.10f));
    g.fillRect (PixelGrid (g).down (parts.getRight(), 12.0f, (float) getHeight() - 24.0f));

    g.setColour (color::text2);
    drawText (g, "What the pickup hears", TextStyle::small, sound.withHeight (14.0f).toNearestInt());
}

void TineDisplay::drawShape (juce::Graphics& g)
{
    drawHolder (g);
    drawPickup (g);

    auto area = sound.withTrimmedTop (16.0f);
    drawWave (g, area.removeFromTop (area.getHeight() * 0.46f));
    area.removeFromTop (6.0f);
    drawSpectrum (g, area);

    const auto words = area.toNearestInt().withHeight (13);
    g.setColour (color::text2);
    drawText (g, "Attack", TextStyle::small, words.withTrimmedRight (30), juce::Justification::centredRight);
    g.setColour (device.color());
    drawText (g, "Ring", TextStyle::small, words, juce::Justification::centredRight);
}

void TineDisplay::draw (juce::Graphics& g)
{
    drawHammer (g);
    drawBar (g);
    drawDamper (g);
}

void TineDisplay::drawBar (juce::Graphics& g) const
{
    const float u = unit(), from = blockX(), tip = tipX(), y = restY(), most = 22.0f * u;
    const auto tint = device.color();
    const auto bent = [&] (float offset, float at) { return y + offset * std::pow ((at - from) / (tip - from), 2.0f); };

    // How far it swings.
    const float reach = juce::jmax (now.swing, 0.14f) * most;
    juce::Path swing;
    swing.startNewSubPath (from + 4.0f * u, y);
    for (int i = 1; i <= 16; ++i) { const float x = from + (tip - from) * (float) i / 16.0f; swing.lineTo (x, bent (-reach, x)); }
    for (int i = 16; i >= 1; --i) { const float x = from + (tip - from) * (float) i / 16.0f; swing.lineTo (x, bent (reach, x)); }
    swing.closeSubPath();
    g.setColour (tint.withAlpha (now.swing > 0.01f ? 0.14f + 0.16f * now.swing : 0.08f));
    g.fillPath (swing);

    juce::Path rod;
    rod.startNewSubPath (from + 4.0f * u, y);
    for (int i = 1; i <= 16; ++i) { const float x = from + (tip - from) * (float) i / 16.0f; rod.lineTo (x, bent (now.offset * most, x)); }
    g.setColour (tint.withAlpha (0.25f));
    g.strokePath (rod, juce::PathStrokeType ((isReed() ? 12.0f : 9.0f) * u));
    g.setColour (isReed() ? steel : tint.interpolatedWith (juce::Colours::white, 0.25f));
    g.strokePath (rod, juce::PathStrokeType ((isReed() ? 6.0f : 3.6f) * u));

    if (isReed())
    {
        // A drop of solder at the end tunes it.
        const float x = tip - 9.0f * u;
        juce::Path drop;
        drop.addTriangle (x - 15.0f * u, bent (now.offset * most, x) - 2.0f * u, x + 8.0f * u, bent (now.offset * most, x) - 2.0f * u, x - 1.0f * u, bent (now.offset * most, x) - 13.0f * u);
        g.setColour (steel.darker (0.25f));
        g.fillPath (drop);
    }
    else
    {
        // The spring that tunes it can be pushed along.
        const float x = from + (tip - from) * 0.84f;
        for (int i = 0; i < 5; ++i)
            fillShaded (g, juce::Rectangle<float> (2.6f * u, 12.0f * u).withCentre ({ x + (float) i * 3.2f * u, bent (now.offset * most, x + (float) i * 3.2f * u) }), copper, 1.0f);
    }
}

/** What holds the bar, and the tone bar over it. */
void TineDisplay::drawHolder (juce::Graphics& g) const
{
    const float u = unit(), from = blockX(), tip = tipX(), y = restY();

    if (! isReed())
    {
        // The tone bar, which rings along above the tine and is twisted where it starts.
        const juce::Rectangle<float> tone (from - 4.0f * u, y - 42.0f * u, (tip - from) * 0.88f, 11.0f * u);
        fillShaded (g, tone, darkSteel, 2.5f * u);
        fillShaded (g, { from - 4.0f * u, y - 38.0f * u, 9.0f * u, 34.0f * u }, darkSteel, 2.0f * u);
        g.setColour (steel.withAlpha (0.5f));
        g.fillRect (tone.reduced (4.0f * u, 0.0f).withHeight (1.0f));
    }

    // The block that holds it, and its screws.
    const juce::Rectangle<float> block (from - 34.0f * u, y - 22.0f * u, 38.0f * u, 44.0f * u);
    fillShaded (g, block, juce::Colour (0xff767d84), 3.0f * u);
    for (float dy : { -11.0f, 11.0f })
    {
        const auto at = block.getCentre().translated (-3.0f * u, dy * u);
        drawDot (g, at, 11.0f * u, juce::Colour (0xff3a3f44));
        g.setColour (steel.withAlpha (0.7f));
        g.drawLine ({ at.translated (-3.0f * u, -1.5f * u), at.translated (3.0f * u, 1.5f * u) }, 1.2f);
    }

    if (parts.getHeight() < 140.0f) return;
    const auto pad = damper();
    g.setColour (color::text2);
    if (! isReed()) drawText (g, "Tone bar", TextStyle::small, { juce::roundToInt (from), juce::roundToInt (y - 58.0f * u) - 4, 90, 14 });
    drawText (g, isReed() ? "Reed" : "Tine", TextStyle::small, { juce::roundToInt (from + (tip - from) * 0.62f), juce::roundToInt (y + 27.0f * u), 60, 14 });
    drawText (g, "Damper", TextStyle::small, { juce::roundToInt (pad.getX()) - 47, juce::roundToInt (parts.getBottom() - 38.0f * u), 50, 14 }, juce::Justification::centredRight);
}

/** The felt lies on the bar until a key is held. */
void TineDisplay::drawDamper (juce::Graphics& g) const
{
    const auto area = damper();
    const float u = unit(), raised = now.isHeld ? 13.0f * u : 0.0f, x = area.getCentreX(), y = restY();
    fillShaded (g, { x - 11.0f * u, y + 3.0f * u + raised, 22.0f * u, 9.0f * u }, felt, 2.0f * u);
    fillShaded (g, { x - 11.0f * u, y + 12.0f * u + raised, 22.0f * u, 4.0f * u }, darkSteel, 1.0f);
    g.setColour (darkSteel);
    g.fillRect (juce::Rectangle<float>::leftTopRightBottom (x - 1.5f * u, y + 16.0f * u + raised, x + 1.5f * u, area.getBottom()));
}

void TineDisplay::drawHammer (juce::Graphics& g) const
{
    const float u = unit(), hard = value ("hardness") * 0.01f;
    const auto rest = hammer();
    const float top = rest.y + (restY() + 3.0f * u - rest.y) * std::sin (now.blow * juce::MathConstants<float>::halfPi);
    const juce::Point<float> joint (rest.x + 118.0f * u, parts.getBottom() - 26.0f * u), head (rest.x, top + 26.0f * u);

    g.setColour (juce::Colour (0xff6e4d33));
    g.drawLine ({ head, joint }, 7.0f * u);
    g.setColour (juce::Colour (0xffa17a55));
    g.drawLine ({ head.translated (0.0f, -2.0f * u), joint.translated (0.0f, -2.0f * u) }, 1.5f);
    drawDot (g, joint, 14.0f * u, darkSteel);
    drawDot (g, joint, 6.0f * u, steel);

    // The wood of the head, and its tip: round felt when it is soft and a small hard block when it isn't.
    fillShaded (g, { rest.x - 11.0f * u, top + 13.0f * u, 22.0f * u, 24.0f * u }, juce::Colour (0xffa67c52), 3.0f * u);
    const float wide = (26.0f - 9.0f * hard) * u;
    fillShaded (g, { rest.x - wide * 0.5f, top, wide, 15.0f * u }, juce::Colour (0xffe8dcc6).interpolatedWith (juce::Colour (0xff2c2e31), hard), (7.5f - 5.0f * hard) * u);
    drawHandle (g, { rest.x, top + 25.0f * u }, color::select, currentHandle() == "Hammer" ? 10.0f : 8.0f);

    if (parts.getHeight() < 140.0f) return;
    g.setColour (color::text2);
    drawText (g, hard < 0.34f ? "Soft hammer" : hard > 0.66f ? "Hard hammer" : "Hammer", TextStyle::small, juce::Rectangle<int> (90, 14).withPosition (juce::roundToInt (rest.x - 18.0f * u) - 90, juce::roundToInt (rest.y + 18.0f * u)), juce::Justification::centredRight);
}

/** Of a tine, a magnet that comes to an edge, in its coil. Of a reed, a plate with a slot that it swings through. */
void TineDisplay::drawPickup (juce::Graphics& g) const
{
    const float u = unit();
    const auto at = pickup();

    if (isReed())
    {
        for (float side : { -1.0f, 1.0f })
            fillShaded (g, { at.x + 8.0f * u, at.y + (side < 0.0f ? -48.0f : 9.0f) * u, 12.0f * u, 39.0f * u }, juce::Colour (0xffc9a15f), 2.0f * u);
        g.setColour (device.color().withAlpha (0.18f));
        g.fillRect (at.x + 8.0f * u, at.y - 9.0f * u, 12.0f * u, 18.0f * u);
    }
    else
    {
        // Lines of its field, closer together where it is strongest.
        for (int i = 1; i <= 3; ++i)
        {
            juce::Path field;
            const float far = (float) i * 9.0f * u;
            field.addCentredArc (at.x + 8.0f * u, at.y, far, far * 1.1f, 0.0f, -2.3f, -0.85f, true);
            g.setColour (device.color().withAlpha (0.42f - 0.11f * (float) i));
            g.strokePath (field, juce::PathStrokeType (1.0f));
        }

        juce::Path pole;
        pole.addTriangle (at.x + 5.0f * u, at.y, at.x + 26.0f * u, at.y - 11.0f * u, at.x + 26.0f * u, at.y + 11.0f * u);
        g.setGradientFill (juce::ColourGradient::vertical (steel, at.y - 11.0f * u, darkSteel, at.y + 11.0f * u));
        g.fillPath (pole);

        const juce::Rectangle<float> coil (at.x + 26.0f * u, at.y - 20.0f * u, 34.0f * u, 40.0f * u);
        fillShaded (g, coil, copper, 2.0f * u);
        g.setColour (juce::Colours::black.withAlpha (0.28f));
        for (float x = coil.getX() + 3.0f; x < coil.getRight() - 1.0f; x += 3.0f) g.fillRect (x, coil.getY(), 1.0f, coil.getHeight());
        for (float x : { coil.getX() - 3.0f * u, coil.getRight() - 1.0f * u }) fillShaded (g, { x, coil.getY() - 4.0f * u, 4.0f * u, coil.getHeight() + 8.0f * u }, juce::Colour (0xff24272a), 1.0f);
    }

    if (parts.getHeight() < 140.0f) return;
    g.setColour (color::text2);
    drawText (g, "Pickup", TextStyle::small, juce::Rectangle<int> (60, 14).withCentre (juce::Point<float> (at.x + (isReed() ? 14.0f : 40.0f) * u, at.y - (isReed() ? 58.0f : 34.0f) * u).roundToInt()), juce::Justification::centred);
}

//==============================================================================
/** Harder toward the end of the bar. */
void TineDisplay::press (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() || ! bar().contains (e.position)) return;
    player.play (playedKey, juce::jlimit (30, 127, juce::roundToInt (juce::jmap (e.position.x, blockX(), tipX(), 40.0f, 127.0f))));
}

void TineDisplay::mouseUp (const juce::MouseEvent& e)
{
    player.release();
    DeviceDisplay::mouseUp (e);
}

Hint TineDisplay::hintAt (juce::Point<int> p, juce::ModifierKeys keys)
{
    const auto hint = DeviceDisplay::hintAt (p, keys);
    if (hint.subject.isEmpty() && bar().contains (p.toFloat())) return { isReed() ? "Reed" : "Tine", { { "Click", "Strike it, harder toward the end" } } };
    return hint;
}
}
