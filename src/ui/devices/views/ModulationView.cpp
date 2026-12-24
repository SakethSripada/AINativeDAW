#include "ModulationView.h"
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

std::vector<std::string_view> knobsFor (Type type)
{
    switch (type)
    {
        case Type::chorus:          return { "rate", "depth", "delay", "voices", "spread" };
        case Type::ensemble:
        case Type::dimension:       return { "rate", "depth", "delay", "spread" };
        case Type::flanger:         return { "rate", "depth", "flangerDelay", "feedback", "spread" };
        case Type::phaser:          return { "rate", "centre", "range", "stages", "feedback", "spread" };
        case Type::vibrato:         return { "pulseRate", "depth" };
        case Type::tremolo:
        case Type::harmonicTremolo: return { "pulseRate", "depth", "panning" };
        case Type::rotary:          return { "drive", "spread" };
        case Type::doubler:         return { "detune", "delay", "pairs", "spread" };
    }

    return {};
}
}

MovementDisplay::MovementDisplay (ShownDevice& d) : DeviceDisplay (d), spare (dsp::ModulationDevice::create())
{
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
    return device.workspace.scene.tempo() / 60.0 / dsp::LfoLength::beats (device.choice (isPulse ? "pulseDivision" : "division"));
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
            if (type() == Type::phaser) return { { "Centre and feedback", { axis.xOf (value ("centre")), y }, { "centre", [axis] (float x) { return axis.frequencyAt (x); } }, back } };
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

void MovementDisplay::draw (juce::Graphics& g)
{
    if (isNotches())                    drawNotches (g);
    else if (isCopies())                drawCopies (g);
    else if (type() == Type::rotary)    drawSpeakers (g);
    else                                drawLevels (g);
}

/** Time to the right, lateness downwards. */
void MovementDisplay::drawCopies (juce::Graphics& g)
{
    const auto width = (float) getWidth(), height = (float) getHeight() - 2.0f * edge;
    const auto movements = dsp::modulation::Copies::movementsFor (type(), allValues(), cyclesPerSecond());
    const double span = longestDelay();
    const bool canOvertake = movements.ahead > 0;
    const auto yOf = [&] (double seconds) { return edge + height * (float) (canOvertake ? 0.5 + 0.5 * seconds / span : seconds / span); };

    const PixelGrid grid (g);
    g.setColour (colour::lineBar);
    for (int i = 1; i <= 4; ++i) g.fillRect (grid.across (0.0f, edge + height * (float) i * 0.25f, width));
    g.setColour (colour::outlineHover);
    g.fillRect (grid.across (0.0f, yOf (0.0), width));

    const auto movement = (Shape) device.choice ("shape");
    const int numSides = type() == Type::vibrato || canOvertake ? 1 : 2;

    for (int side = numSides; --side >= 0;)
    {
        g.setColour (side == 0 ? device.colour() : colour::text2.withAlpha (0.55f));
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
            g.strokePath (path, juce::PathStrokeType (1.5f));
        }
    }

    if (position > 0.0f)
    {
        g.setColour (colour::select);
        g.fillRect (grid.down (position * width, 0.0f, (float) getHeight()));
    }

    g.setColour (colour::text3);
    if (type() != Type::ensemble && type() != Type::vibrato) drawText (g, "Original", TextStyle::small, { getWidth() - 64, juce::roundToInt (yOf (0.0)) + 1, 60, 14 }, juce::Justification::centredRight);
    drawText (g, timeText (span * 1000.0), TextStyle::small, { getWidth() - 64, getHeight() - 15, 60, 14 }, juce::Justification::centredRight);
    const juce::String duration = timeText (1000.0 * (type() == Type::doubler ? doublerSpan : 1.0 / cyclesPerSecond()));
    drawText (g, duration, TextStyle::small, { 4, getHeight() - 15, 70, 14 });
    if (numSides == 2)
    {
        g.setColour (device.colour());
        drawText (g, "Left", TextStyle::small, { getWidth() / 2 - 40, getHeight() - 15, 36, 14 }, juce::Justification::centredRight);
        g.setColour (colour::text2);
        drawText (g, "Right", TextStyle::small, { getWidth() / 2 + 4, getHeight() - 15, 40, 14 });
    }
}

void MovementDisplay::drawNotches (juce::Graphics& g)
{
    const FrequencyAxis axis { (float) getWidth() };
    const bool isPhaser = type() == Type::phaser;

    // What is swept: the middle of the phaser, or the lowest notch of the flanger.
    const double middle = isPhaser ? value ("centre") : 500.0 / value ("flangerDelay");
    const double octaves = isPhaser ? value ("range") * 0.5 : value ("depth") * 0.025;
    const bool isSwept = isPhaser || ! device.isOn ("throughZero");
    const auto xOf = [&] (double hz) { return axis.xOf (juce::jlimit (20.0, 20000.0, hz)); };

    if (isSwept)
    {
        g.setColour (device.colour().withAlpha (0.1f));
        const float from = xOf (middle * std::exp2 (-octaves)), to = xOf (middle * std::exp2 (octaves));
        g.fillRect (from, 0.0f, to - from, (float) getHeight());
    }

    FrequencyAxis::drawGrid (g, getLocalBounds());
    g.setColour (colour::line);
    g.fillRect (PixelGrid (g).across (0.0f, (float) getHeight() * 0.35f, (float) getWidth()));
    drawCurve (g, line, device.colour(), 0.0f, (float) getHeight());

    if (position > 0.0f && isSwept)
    {
        const double moved = octaves * shapeAt (position) * (isPhaser ? 1.0 : -1.0);
        g.setColour (colour::select);
        g.fillRect (PixelGrid (g).down (xOf (middle * std::exp2 (moved)), 0.0f, (float) getHeight()));
    }
}

/** One cycle, from the beat. */
void MovementDisplay::drawLevels (juce::Graphics& g)
{
    const auto width = (float) getWidth(), height = (float) getHeight() - 2.0f * edge;
    const PixelGrid grid (g);
    g.setColour (colour::lineBar);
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
        g.setColour (colour::text2.withAlpha (0.7f));
        g.strokePath (curve (true), juce::PathStrokeType (1.5f));
    }
    drawCurve (g, curve (false), device.colour(), 0.0f, (float) getHeight());

    if (position > 0.0f)
    {
        g.setColour (colour::select);
        g.fillRect (grid.down (position * width, 0.0f, (float) getHeight()));
    }

    if (turn == 0.0) return;
    g.setColour (device.colour());
    drawText (g, isHarmonic ? "Lows" : "Left", TextStyle::small, { 4, getHeight() - 15, 40, 14 });
    g.setColour (colour::text2);
    drawText (g, isHarmonic ? "Highs" : "Right", TextStyle::small, { 36, getHeight() - 15, 40, 14 });
}

/** The horn and the drum from above, with the microphones in front of them. */
void MovementDisplay::drawSpeakers (juce::Graphics& g)
{
    const auto width = (float) getWidth(), height = (float) getHeight();
    const float radius = height * 0.27f, apart = 0.5f * value ("spread") * 0.01f;

    const auto rotor = [&] (float x, float size, float angle, const char* name)
    {
        const juce::Point<float> centre (x, height * 0.47f);
        const auto at = [&] (float turns, float far) { return centre + juce::Point<float> (std::sin (turns * juce::MathConstants<float>::twoPi), std::cos (turns * juce::MathConstants<float>::twoPi)) * far; };

        g.setColour (colour::outline);
        g.drawEllipse (juce::Rectangle<float> (2.0f * size, 2.0f * size).withCentre (centre), 1.0f);

        juce::Path mouth;
        mouth.startNewSubPath (centre);
        for (int i = -6; i <= 6; ++i) mouth.lineTo (at (angle + (float) i * 0.012f, size * 0.94f));
        mouth.closeSubPath();
        g.setColour (device.colour());
        g.fillPath (mouth);
        drawDot (g, centre, 7.0f, device.colour());

        for (float side : { -0.5f, 0.5f }) drawDot (g, at (side * apart, radius + 14.0f), 7.0f, colour::text2);

        g.setColour (colour::text3);
        drawText (g, name, TextStyle::small, juce::Rectangle<float> (80.0f, 14.0f).withCentre ({ x, height - 9.0f }).toNearestInt(), juce::Justification::centred);
    };

    rotor (width * 0.3f, radius, position, "Horn");
    rotor (width * 0.7f, radius * 0.8f, drum, "Drum");
}

//==============================================================================
ModulationView::ModulationView (std::unique_ptr<ShownDevice> d) : DeviceView (std::move (d))
{
    addAndMakeVisible (display);
    for (auto* id : { "type", "shape", "division", "pulseDivision", "speed" }) addChoice (id);
    addSwitch ("sync", "Sync");
    addSwitch ("throughZero", "Through zero");
    addKnobs ({ { "rate", "Rate" }, { "pulseRate", "Rate" }, { "depth", "Depth" }, { "delay", "Delay" }, { "flangerDelay", "Delay" }, { "voices", "Voices" },
                { "detune", "Detune" }, { "pairs", "Pairs" }, { "centre", "Centre" }, { "range", "Octaves" }, { "stages", "Stages" }, { "feedback", "Feedback" },
                { "spread", "Spread" }, { "panning", "Panning" }, { "drive", "Drive" },
                { "lowCut", "Low cut" }, { "highCut", "High cut" }, { "age", "Age" }, { "mix", "Mix" }, { "output", "Output" } });
}

int ModulationView::arrangement() const                     { return 4 * device.choice ("type") + 2 * (int) device.isOn ("sync") + (int) device.isOn ("throughZero"); }

bool ModulationView::uses (std::string_view id) const
{
    const auto type = (Type) device.choice ("type");
    const bool hasRate = type != Type::rotary && type != Type::doubler;
    if (id == "type" || id == "mix" || id == "output")      return true;
    if (id == "sync")                                       return hasRate;
    if (id == "division" || id == "pulseDivision")          return hasRate && device.isOn ("sync") && usesPulse (type) == (id == "pulseDivision");
    if (id == "shape")                                      return hasRate && type != Type::ensemble && type != Type::dimension;
    if (id == "speed")                                      return type == Type::rotary;
    if (id == "throughZero")                                return type == Type::flanger || type == Type::doubler;
    if (id == "lowCut")                                     return type != Type::rotary;
    if (id == "highCut")                                    return type != Type::tremolo && type != Type::harmonicTremolo;
    if (id == "age")                                  return hasCopies (type) || type == Type::flanger;
    const auto knobs = knobsFor (type);
    return std::find (knobs.begin(), knobs.end(), id) != knobs.end();
}

void ModulationView::refresh()
{
    if (arrangement() != arranged) resized();
    DeviceView::refresh();
    display.refresh();

    // One voice in the middle has neither a time of its own nor a partner.
    const bool isAlone = device.isOn ("throughZero") && device.choice ("type") == (int) Type::doubler;
    for (auto* id : { "rate", "pulseRate" }) setUsed (id, ! device.isOn ("sync"));
    for (auto* id : { "delay", "detune", "pairs", "spread" }) setUsed (id, ! isAlone);
}

void ModulationView::resized()
{
    arranged = arrangement();
    for (int i = 0; i < device.numParameters(); ++i)
        if (const auto& id = device.info (i).id; id != "bypass") control (id).setVisible (uses (id));

    clearHeadings();
    auto area = getLocalBounds().reduced (margin);
    auto right = area.removeFromRight (180).withHeight (DeviceView::height - 2 * margin);
    area.removeFromRight (columnGap);

    auto choices = area.removeFromTop (size::controlHeight);
    place ("type", choices.removeFromLeft (142));
    choices.removeFromLeft (size::gap);
    place ("speed", choices.withWidth (92));
    if (uses ("throughZero")) place ("throughZero", choices.removeFromRight (96));
    if (uses ("shape")) place ("shape", choices.removeFromLeft (92));
    choices.removeFromLeft (size::gap);
    place ("sync", choices.removeFromLeft (46));
    choices.removeFromLeft (size::gap);
    for (auto* id : { "division", "pulseDivision" }) place (id, choices.withWidth (juce::jmin (72, choices.getWidth())));

    area.removeFromTop (6);
    auto row = area.removeFromBottom (ParameterKnob::cellHeight);
    const int each = row.getWidth() / 6;                    // the most there are, so that they keep their places
    for (auto id : knobsFor ((Type) device.choice ("type"))) placeKnobs (row.removeFromLeft (each), { id });
    area.removeFromBottom (8);
    display.setBounds (area);

    addHeading ("Tone", right.removeFromTop (headingHeight));
    auto tone = right.removeFromTop (ParameterKnob::cellHeight);
    for (auto* id : { "lowCut", "highCut", "age" })
        if (uses (id)) placeKnobs (tone.removeFromLeft (60), { id });
    right.removeFromTop (12);
    addHeading ("Level", right.removeFromTop (headingHeight));
    placeKnobs (right.removeFromTop (ParameterKnob::cellHeight).withWidth (120), { "mix", "output" });
}
}
