#include "ShapeView.h"
#include "modulation/Shapes.h"
#include "ui/modulation/ModulationActions.h"
#include "ui/modulation/Movement.h"

namespace daw::ui
{
using namespace modulation;

namespace
{
constexpr int trailLength = 180;            // frames
bool followsSomething (Type type)       { return type == Type::follower || type == Type::notes || type == Type::macro; }

std::string printSteps (const std::vector<float>& steps)
{
    juce::StringArray words;
    for (const float s : steps) words.add (juce::String (juce::roundToInt (s * 100.0f)));
    return words.joinIntoString (" ").toStdString();
}
}

ShapeView::ShapeView (ShownDevice& d) : device (d)
{
    addChildComponent (cycle);
    cycle.onBegin = [this] { device.begin ("Change shape"); };
    cycle.onChange = [this] (const dsp::PointCurve& c) { device.changeProperties ({ { device.ref, "curve", c.toString() } }); };
    cycle.onEnd = [this] (bool shouldKeep) { device.end (shouldKeep); };
}

float ShapeView::lowest() const
{
    const auto* m = device.modulator();
    return m != nullptr ? reachOf (*m).getStart() : 0.0f;
}

float ShapeView::yOf (float level) const
{
    const float low = lowest();
    return juce::jmap (juce::jlimit (low, 1.0f, level), low, 1.0f, graph().getBottom(), graph().getY());
}

juce::String ShapeView::textOfData() const
{
    const auto* m = device.modulator();
    return m == nullptr ? juce::String() : m->state[m->type() == Type::steps ? ids::modulatorValues : ids::modulatorCurve].toString();
}

std::vector<float> ShapeView::steps() const
{
    auto parsed = parseSteps (textOfData().toStdString());
    return parsed && ! parsed->empty() ? *parsed : std::vector<float> { 0.0f };
}

void ShapeView::setNumSteps (int wanted)
{
    const auto before = steps();
    std::vector<float> after ((std::size_t) wanted);
    for (std::size_t i = 0; i < after.size(); ++i) after[i] = before[i % before.size()];
    device.setProperty ("values", toJuce (printSteps (after)));
}

/** One picture for each type: a cycle, a held note, or 16 random values. */
float ShapeView::shapeAt (double x) const
{
    const auto* m = device.modulator();
    if (m == nullptr) return 0.0f;

    if (m->type() == Type::lfo)
    {
        const auto shape = (LfoShape) device.choice ("shape");
        const bool isRandom = shape == LfoShape::random || shape == LfoShape::smoothRandom;
        const double level = cycleValue (shape, nullptr, device.choice ("seed"), x * (isRandom ? 8.0 : 1.0) + (isRandom ? 0.0 : device.value ("phase") * 0.01), 0.0);
        return (float) (device.isOn ("polarity") ? 0.5 + 0.5 * level : level);
    }

    if (m->type() == Type::random)
    {
        const double level = randomValue ({ device.choice ("seed"), device.value ("smooth") * 0.01, device.value ("chance") * 0.01, device.choice ("levels") }, x * 16.0);
        return (float) (device.isOn ("polarity") ? 0.5 + 0.5 * level : level);
    }

    // The note is held for as long as it takes to reach the sustain level, and a little more.
    const EnvelopeSettings e { device.value ("delay"), device.value ("attack") * 0.001, device.value ("hold") * 0.001, device.value ("decay") * 0.001, device.value ("release") * 0.001, device.value ("sustain") * 0.01 };
    const double held = (e.delay + e.attack + e.hold + e.decay) * 1.25, whole = held + e.release;
    const SongNote note { 0, held };
    return (float) envelopeValue (e, { &note, 1 }, x * whole);
}

void ShapeView::makeLine()
{
    line.clear();
    const auto* m = device.modulator();
    if (m == nullptr || m->type() == Type::steps) return;

    const auto area = graph();
    const int count = followsSomething (m->type()) ? (int) trail.size() : (int) area.getWidth() * 2;
    for (int i = 0; i < count; ++i)
    {
        const double x = (double) i / juce::jmax (1, (followsSomething (m->type()) ? trailLength : count) - 1);
        const float level = followsSomething (m->type()) ? trail[(std::size_t) i] : shapeAt (juce::jmin (x, 0.999999));
        const juce::Point<float> p { area.getX() + (float) x * area.getWidth(), yOf (level) };
        if (i == 0) line.startNewSubPath (p); else line.lineTo (p);
    }
}

void ShapeView::refresh()
{
    auto* m = device.modulator();
    if (m == nullptr) return;

    const bool isCustom = m->type() == Type::lfo && (LfoShape) device.choice ("shape") == LfoShape::custom;
    bool isNew = device.read (values);
    if (auto data = textOfData(); data != text) { text = std::move (data); isNew = true; }

    if (isNew && isCustom) cycle.setCurve (dsp::PointCurve::parse (text.toStdString()).curve);
    if (cycle.isVisible() != isCustom) { cycle.setVisible (isCustom); isNew = true; }
    if (isCustom) cycle.setColor (colorOf (*m));

    const float level = m->getCurrentValue();
    const bool hasMoved = std::abs (std::exchange (now, level) - level) > 0.002f;

    // Once it has stood still for the whole width, there is nothing more to draw.
    if (followsSomething (m->type()) && ((int) trail.size() < trailLength || std::ranges::any_of (trail, [&] (float t) { return t != level; })))
    {
        trail.push_back (level);
        if ((int) trail.size() > trailLength) trail.erase (trail.begin());
        isNew = true;
    }

    if (isNew) { makeLine(); repaint(); }
    else if (hasMoved) repaint (getWidth() - nowWidth, 0, nowWidth, getHeight());
}

void ShapeView::resized()
{
    cycle.setBounds (getLocalBounds().withTrimmedRight (nowWidth));
    makeLine();
}

void ShapeView::paint (juce::Graphics& g)
{
    g.fillAll (color::well);
    const auto* m = device.modulator();
    if (m == nullptr) return;

    const auto tint = colorOf (*m);
    const auto area = graph();

    if (lowest() < 0.0f)
    {
        g.setColour (color::line);
        g.fillRect (PixelGrid (g).across (area.getX(), yOf (0.0f), area.getWidth()));
    }

    if (m->type() == Type::steps)
    {
        const auto list = steps();
        const float each = area.getWidth() / (float) list.size(), middle = yOf (0.0f);
        for (std::size_t i = 0; i < list.size(); ++i)
        {
            const float y = yOf (list[i]);
            const auto bar = juce::Rectangle<float>::leftTopRightBottom (area.getX() + (float) i * each, std::min (y, middle), area.getX() + (float) (i + 1) * each - 1.0f, std::max (y, middle));
            g.setColour ((int) i == hoveredStep ? tint.brighter (0.2f) : tint);
            g.fillRect (bar.getHeight() < 2.0f ? bar.withSizeKeepingCentre (bar.getWidth(), 2.0f) : bar);
        }
    }
    else if (! cycle.isVisible())
    {
        drawCurve (g, line, tint, area.getY(), lowest() < 0.0f ? yOf (0.0f) : area.getBottom(), lowest() >= 0.0f);
    }

    g.setColour (tint);
    g.fillEllipse (juce::Rectangle<float> (6.0f, 6.0f).withCentre ({ (float) getWidth() - 6.0f, yOf (now) }));
    finishWell (g, getLocalBounds().toFloat(), color::panel);
}

//==============================================================================
int ShapeView::stepAt (float x) const
{
    const auto* m = device.modulator();
    if (m == nullptr || m->type() != Type::steps) return -1;
    const int count = (int) steps().size();
    return juce::jlimit (0, count - 1, (int) ((x - graph().getX()) / graph().getWidth() * (float) count));
}

void ShapeView::mouseMove (const juce::MouseEvent& e)
{
    if (const int step = stepAt (e.position.x); std::exchange (hoveredStep, step) != step) repaint();
}

void ShapeView::mouseExit (const juce::MouseEvent&)     { if (std::exchange (hoveredStep, -1) >= 0) repaint(); }

void ShapeView::mouseDown (const juce::MouseEvent& e)
{
    ValueControl::finishWheelEdit();
    if (e.mods.isPopupMenu() || stepAt (e.position.x) < 0) return;
    drawnSteps = steps();
    lastDrawn = stepAt (e.position.x);
    device.begin ("Draw steps");
    drawTo (e.position);
}

/** The step under the pointer takes its height, and so do those that a quick movement has passed. */
void ShapeView::drawTo (juce::Point<float> p)
{
    if (! device.isChanging() || drawnSteps.empty()) return;
    const float level = juce::jmap (juce::jlimit (graph().getY(), graph().getBottom(), p.y), graph().getBottom(), graph().getY(), -1.0f, 1.0f);
    const int step = stepAt (p.x), from = std::exchange (lastDrawn, step);
    for (int i = std::min (from, step); i <= std::max (from, step); ++i) drawnSteps[(std::size_t) i] = std::abs (level) < 0.04f ? 0.0f : level;
    device.changeProperties ({ { device.ref, "values", printSteps (drawnSteps) } });
}

void ShapeView::mouseDrag (const juce::MouseEvent& e)   { drawTo (e.position); mouseMove (e); }

void ShapeView::mouseUp (const juce::MouseEvent&)
{
    if (! drawnSteps.empty() && device.isChanging()) device.end (true);
    drawnSteps.clear();
}

Hint ShapeView::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    const int step = stepAt ((float) p.x);
    if (step < 0) return {};
    return { "Step " + juce::String (step + 1) + ", " + juce::String (juce::roundToInt (steps()[(std::size_t) step] * 100.0f)) + " %", { { "Drag", "Draw values" } } };
}
}
