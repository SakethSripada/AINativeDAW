#include "MovementDisplay.h"
#include "dsp/devices/modulation/Copies.h"
#include "dsp/devices/modulation/ModulationDevice.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
using namespace dsp::modulation;

namespace
{
constexpr double doublerSpan = 6.0;                     // seconds
constexpr float edge = 12.0f;                           // above and below curves
}

MovementDisplay::MovementDisplay (ShownDevice& d) : DeviceDisplay (d), spare (dsp::ModulationDevice::create())
{
    keepLayers (0.12f);
    spare->prepare ({ d.sampleRate(), 512 });
}

Values MovementDisplay::allValues() const
{
    Values all {};
    for (std::size_t i = 0; i < all.size(); ++i) all[i] = device.value ((int) i);
    return all;
}

double MovementDisplay::cyclesPerSecond() const
{
    const bool isPulse = usesPulse (type());
    if (! device.isOn ("sync")) return value (isPulse ? "pulseRate" : "rate");
    return device.workspace.scene.tempoAt (device.workspace.transport.position()) / 60.0 / dsp::LfoLength::beats (device.choice (isPulse ? "pulseDivision" : "division"));
}

double MovementDisplay::shapeAt (double cycles) const   { return dsp::modulation::shapeAt ((Shape) device.choice ("shape"), cycles); }

double MovementDisplay::longestDelay() const
{
    const auto m = dsp::modulation::Copies::movementsFor (type(), allValues(), cyclesPerSecond());
    const double latest = m.ahead > 0 ? m.ahead : type() == Type::doubler ? 1.4 * m.base + 0.019 + m.swing : 1.2 * juce::jmax (m.base, m.swing) + 1.1 * m.swing;
    double span = 0.0025;
    while (span < latest) span *= 2.0;
    return span;
}

void MovementDisplay::valuesChanged()
{
    if (! isNotches()) return;

    for (int i = 0; i < device.numParameters(); ++i)
    {
        const auto& id = device.info (i).id;
        const bool isStill = id == "sync" || id == "range" || id == "age" || id == "bypass" || (id == "depth" && ! device.isOn ("throughZero"));
        spare->setParameter ((std::size_t) i, isStill ? 0.0f : id == "rate" ? 0.01f : id == "throughZero" ? 0.0f : device.value (i));
    }

    spare->reset();
    response.measure (device.sampleRate(), [this] (float* left, float* right)
    {
        for (int at = 0; at < MeasuredResponse::length; at += 512)
        {
            dsp::Block block { left + at, right + at, 512 };
            spare->process (block);
        }
    });

    line = response.pathFor ((float) getWidth(), (float) getHeight() * 0.35f, (float) getHeight() / 50.0f);
}

void MovementDisplay::refresh()
{
    if (const double now = device.workspace.scene.tempoAt (device.workspace.transport.position()); std::exchange (shownTempo, now) != now) renewShape();
    DeviceDisplay::refresh();

    const bool isPlaying = device.workspace.transport.isPlaying() && type() != Type::doubler;
    const float now = isPlaying ? device.meter (0) : 0.0f, drumNow = isPlaying ? device.meter (1) : 0.0f;
    if (now == position && drumNow == drum) return;
    position = now;
    drum = drumNow;
    repaint();
}

std::vector<DeviceDisplay::Handle> MovementDisplay::handles() const
{
    const auto width = (float) getWidth(), height = (float) getHeight();
    const FrequencyAxis axis { width };
    const auto percentAt = [height] (float y) { return juce::jlimit (0.0, 100.0, 100.0 * (y - edge) / (height - 2.0f * edge)); };

    switch (type())
    {
        case Type::phaser:
        case Type::flanger:
        {
            // Up and down from the middle is feedback of either sign.
            const float y = height * (0.5f - 0.4f * value ("feedback") * 0.01f);
            const Axis back { "feedback", [height] (float at) { return (double) (0.5f - at / height) * 250.0; } };
            if (type() == Type::phaser) return { { "Center and feedback", { axis.xOf (value ("center")), y }, { "center", [axis] (float x) { return axis.frequencyAt (x); } }, back } };
            return { { "Delay and feedback", { axis.xOf (juce::jlimit (20.0, 20000.0, 500.0 / value ("flangerDelay"))), y },
                       { "flangerDelay", [axis] (float x) { return 500.0 / axis.frequencyAt (x); } }, back } };
        }

        case Type::tremolo:
        case Type::harmonicTremolo:
            return { { "Depth", { width * 0.5f, edge + (height - 2.0f * edge) * value ("depth") * 0.01f }, {}, { "depth", percentAt } } };

        case Type::chorus:
        case Type::ensemble:
        case Type::dimension:
        case Type::doubler:
        {
            if (type() == Type::doubler && device.isOn ("throughZero")) return {};
            const double span = longestDelay();
            return { { "Delay", { 12.0f, edge + (float) (value ("delay") * 0.001 / span) * (height - 2.0f * edge) }, {},
                       { "delay", [span, height] (float y) { return juce::jmax (0.1, (double) (y - edge) / (height - 2.0f * edge) * span * 1000.0); } } } };
        }

        case Type::vibrato:
        case Type::rotary:
            return {};
    }

    return {};
}

void MovementDisplay::drawShape (juce::Graphics& g)
{
    if (isNotches())                    return drawNotches (g);
    if (isCopies())                     return drawCopies (g);
    if (type() != Type::rotary)         return drawLevels (g);

    // The cabinet from above, with the microphones in front of it.
    for (bool isDrum : { false, true })
    {
        const auto r = rotor (isDrum);
        const auto disc = juce::Rectangle<float> (2.0f * r.radius, 2.0f * r.radius).withCentre (r.center);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff5a4030), disc.getTopLeft(), juce::Colour (0xff2c1f18), disc.getBottomRight(), false));
        g.fillRoundedRectangle (disc.expanded (r.radius * 0.26f), 8.0f);
        g.setColour (juce::Colour (0xff100d0c));
        g.fillEllipse (disc.expanded (r.radius * 0.06f));
        g.setColour (juce::Colours::white.withAlpha (0.10f));
        g.drawEllipse (disc, 1.0f);
        for (float side : { -0.5f, 0.5f })
        {
            const float turns = side * 0.5f * value ("spread") * 0.01f * juce::MathConstants<float>::twoPi;
            drawDot (g, r.center + juce::Point<float> (std::sin (turns), std::cos (turns)) * (r.radius * 1.42f), 9.0f, side < 0.0f ? device.color() : color::text2);
        }
        g.setColour (color::text2);
        drawText (g, isDrum ? "Drum, for the lows" : "Horn, for the highs", TextStyle::small, juce::Rectangle<float> (140.0f, 14.0f).withCentre ({ r.center.x, (float) getHeight() - 12.0f }).toNearestInt(), juce::Justification::centred);
    }
}

void MovementDisplay::draw (juce::Graphics& g)
{
    if (type() == Type::rotary)
    {
        for (bool isDrum : { false, true }) drawRotor (g, isDrum);
        return;
    }
    if (position <= 0.0f) return;

    float x = position * (float) getWidth();
    if (isNotches())
    {
        const auto sweep = swept();
        if (! sweep) return;
        x = xOf (sweep->middle * std::exp2 (sweep->octaves * shapeAt (position) * (type() == Type::phaser ? 1.0 : -1.0)));
    }
    g.setGradientFill (juce::ColourGradient::horizontal (color::select.withAlpha (0.0f), x - 16.0f, color::select.withAlpha (0.16f), x));
    g.fillRect (juce::Rectangle<float> (x - 16.0f, 0.0f, 16.0f, (float) getHeight()));
    g.setColour (color::select);
    g.fillRect (PixelGrid (g).down (x, 0.0f, (float) getHeight()));
}

std::optional<MovementDisplay::Sweep> MovementDisplay::swept() const
{
    // The middle of the phaser, or the lowest notch of the flanger.
    if (type() == Type::phaser) return Sweep { value ("center"), value ("range") * 0.5 };
    if (type() == Type::flanger && ! device.isOn ("throughZero")) return Sweep { 500.0 / value ("flangerDelay"), value ("depth") * 0.025 };
    return {};
}

float MovementDisplay::xOf (double hz) const            { return FrequencyAxis { (float) getWidth() }.xOf (juce::jlimit (20.0, 20000.0, hz)); }

/** Time to the right, lateness downward. */
void MovementDisplay::drawCopies (juce::Graphics& g)
{
    const auto width = (float) getWidth(), height = (float) getHeight() - 2.0f * edge;
    const auto movements = dsp::modulation::Copies::movementsFor (type(), allValues(), cyclesPerSecond());
    const double span = longestDelay();
    const bool canOvertake = movements.ahead > 0;
    const auto yOf = [&] (double seconds) { return edge + height * (float) (canOvertake ? 0.5 + 0.5 * seconds / span : seconds / span); };

    const PixelGrid grid (g);
    g.setColour (juce::Colours::white.withAlpha (0.05f));
    for (int i = 1; i <= 4; ++i) g.fillRect (grid.across (0.0f, edge + height * (float) i * 0.25f, width));
    g.setColour (color::outlineHover);
    g.fillRect (grid.across (0.0f, yOf (0.0), width));

    const auto movement = (Shape) device.choice ("shape");
    const int numSides = type() == Type::vibrato || canOvertake ? 1 : 2;

    for (int side = numSides; --side >= 0;)
    {
        g.setColour (side == 0 ? device.color() : color::text2.withAlpha (0.55f));
        for (int v = 0; v < movements.numVoices; ++v)
        {
            juce::Path path;
            for (float x = 0.0f; x <= width; x += 2.0f)
            {
                const double at = x / width;
                const float y = yOf (movements.delayAt (v, side, movement, at, at * doublerSpan));
                if (x == 0.0f) path.startNewSubPath (x, y);
                else           path.lineTo (x, y);
            }
            if (side == 0)
            {
                g.setColour (device.color().withAlpha (0.16f));
                g.strokePath (path, juce::PathStrokeType (5.0f));
                g.setColour (device.color());
            }
            g.strokePath (path, juce::PathStrokeType (side == 0 ? 1.7f : 1.3f));
        }
    }

    g.setColour (color::text3);
    if (type() != Type::ensemble && type() != Type::vibrato) drawText (g, "Original", TextStyle::small, { getWidth() - 64, juce::roundToInt (yOf (0.0)) + 1, 60, 14 }, juce::Justification::centredRight);
    drawText (g, timeText (span * 1000.0), TextStyle::small, { getWidth() - 64, getHeight() - 15, 60, 14 }, juce::Justification::centredRight);
    const juce::String duration = timeText (1000.0 * (type() == Type::doubler ? doublerSpan : 1.0 / cyclesPerSecond()));
    drawText (g, duration, TextStyle::small, { 4, getHeight() - 15, 70, 14 });
    if (numSides == 2)
    {
        g.setColour (device.color());
        drawText (g, "Left", TextStyle::small, { getWidth() / 2 - 40, getHeight() - 15, 36, 14 }, juce::Justification::centredRight);
        g.setColour (color::text2);
        drawText (g, "Right", TextStyle::small, { getWidth() / 2 + 4, getHeight() - 15, 40, 14 });
    }
}

void MovementDisplay::drawNotches (juce::Graphics& g)
{
    if (const auto sweep = swept())
    {
        const float from = xOf (sweep->middle * std::exp2 (-sweep->octaves)), to = xOf (sweep->middle * std::exp2 (sweep->octaves));
        g.setColour (device.color().withAlpha (0.10f));
        g.fillRect (from, 0.0f, to - from, (float) getHeight());
    }

    FrequencyAxis::drawGrid (g, getLocalBounds());
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.fillRect (PixelGrid (g).across (0.0f, (float) getHeight() * 0.35f, (float) getWidth()));
    drawLitCurve (g, line, device.color(), 0.0f, (float) getHeight());
}

/** One cycle, from the beat. */
void MovementDisplay::drawLevels (juce::Graphics& g)
{
    const auto width = (float) getWidth(), height = (float) getHeight() - 2.0f * edge;
    const PixelGrid grid (g);
    g.setColour (juce::Colours::white.withAlpha (0.05f));
    for (int i = 0; i < 5; ++i) g.fillRect (grid.across (0.0f, edge + height * (float) i * 0.25f, width));
    for (int i = 1; i < 4; ++i) g.fillRect (grid.down (width * (float) i * 0.25f, 0.0f, (float) getHeight()));

    const bool isHarmonic = type() == Type::harmonicTremolo;
    const double depth = value ("depth") * 0.01, turn = isHarmonic ? 0.5 : value ("panning") * 0.005;
    const auto shape = (Shape) device.choice ("shape");
    const double start = shape == Shape::square ? 0.036 : 0.25;

    const auto curve = [&] (bool isSecond)
    {
        juce::Path path;
        for (float x = 0.0f; x <= width; x += 1.0f)
        {
            const double at = x / width, level = shape == Shape::random ? (isSecond ? 1.0 - 4.0 * turn : 1.0) * shapeAt (at)
                                                                        : shapeAt (at + start + (isSecond ? turn : 0.0));
            const float y = edge + height * (float) (depth * 0.5 * (1.0 - level));
            if (x == 0.0f) path.startNewSubPath (x, y);
            else           path.lineTo (x, y);
        }
        return path;
    };

    if (turn > 0.0)
    {
        g.setColour (color::text2.withAlpha (0.7f));
        g.strokePath (curve (true), juce::PathStrokeType (1.5f));
    }
    drawLitCurve (g, curve (false), device.color(), 0.0f, (float) getHeight());

    if (turn == 0.0) return;
    g.setColour (device.color());
    drawText (g, isHarmonic ? "Lows" : "Left", TextStyle::small, { 4, getHeight() - 15, 40, 14 });
    g.setColour (color::text2);
    drawText (g, isHarmonic ? "Highs" : "Right", TextStyle::small, { 36, getHeight() - 15, 40, 14 });
}

MovementDisplay::Rotor MovementDisplay::rotor (bool isDrum) const
{
    const float size = juce::jmin ((float) getHeight() * 0.27f, (float) getWidth() * 0.14f);
    return { { (float) getWidth() * (isDrum ? 0.70f : 0.30f), (float) getHeight() * 0.44f }, isDrum ? size * 0.86f : size };
}

/** What turns: a horn with its mouth and the closed end across from it, or a drum with an opening. */
void MovementDisplay::drawRotor (juce::Graphics& g, bool isDrum) const
{
    const auto r = rotor (isDrum);
    const float turns = (isDrum ? drum : position) * juce::MathConstants<float>::twoPi;
    const auto turned = juce::AffineTransform::rotation (juce::MathConstants<float>::pi - turns).translated (r.center);
    const float s = r.radius;
    juce::Path body;

    // The light that comes out of its mouth falls to where it points.
    juce::Path beam;
    beam.addPieSegment (-s * 1.42f, -s * 1.42f, 2.84f * s, 2.84f * s, -0.36f, 0.36f, 0.45f);
    g.setGradientFill (juce::ColourGradient (device.color().withAlpha (0.38f), r.center, device.color().withAlpha (0.0f), r.center.translated (s * 1.42f, 0.0f), true));
    g.fillPath (beam, turned);

    if (isDrum)
    {
        body.addPieSegment (-s * 0.92f, -s * 0.92f, 1.84f * s, 1.84f * s, 0.55f, juce::MathConstants<float>::twoPi - 0.55f, 0.55f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffa9825c), r.center.translated (-s, -s), juce::Colour (0xff5c4230), r.center.translated (s, s), false));
    }
    else
    {
        body.startNewSubPath (-s * 0.10f, 0.0f);
        body.quadraticTo (-s * 0.12f, -s * 0.55f, -s * 0.36f, -s * 0.92f);
        body.lineTo (s * 0.36f, -s * 0.92f);
        body.quadraticTo (s * 0.12f, -s * 0.55f, s * 0.10f, 0.0f);
        body.lineTo (s * 0.17f, s * 0.80f);
        body.lineTo (-s * 0.17f, s * 0.80f);
        body.closeSubPath();
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffd9d6cf), r.center.translated (-s, -s), juce::Colour (0xff77746e), r.center.translated (s, s), false));
    }
    g.fillPath (body, turned);
    drawDot (g, r.center, s * 0.26f, juce::Colour (0xff2b2725));
    drawDot (g, r.center, s * 0.12f, device.color());
}
}
