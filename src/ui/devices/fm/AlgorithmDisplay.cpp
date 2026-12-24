#include "AlgorithmDisplay.h"
#include "ui/support/CanvasDrag.h"
#include "ui/theme/Surface.h"
#include "ui/theme/TrackColors.h"

namespace daw::ui
{
namespace fm = dsp::fm;

namespace
{
constexpr float handleReach = 60.0f;                // pixels of a drag over the whole range of an amount
}

AlgorithmDisplay::AlgorithmDisplay (ShownDevice& d) : DeviceDisplay (d) {}

juce::Colour AlgorithmDisplay::colorOf (int index)      { return trackPalette()[(std::size_t) index].color; }

std::string AlgorithmDisplay::amountId (int to, int by)
{
    return to == by ? idOf (to, "feedback") : idOf (to, "from") + std::to_string (by + 1);
}

void AlgorithmDisplay::choose (int index)
{
    if (std::exchange (shown, index) == index) return;
    repaint();
    if (onChoose != nullptr) onChoose (index);
}

/** Each operator stands one column left of what it modulates, and as near to it as there is room. Those
    that are off wait in a row below. */
void AlgorithmDisplay::valuesChanged()
{
    lines.clear();
    std::array<int, (std::size_t) numOperators> column {};

    for (int i = 0; i < numOperators; ++i) isOn[(std::size_t) i] = device.isOn (idOf (i, "on"));
    for (int to = 0; to < numOperators; ++to)
        for (int by = 0; by < numOperators; ++by)
            if (isOn[(std::size_t) to] && isOn[(std::size_t) by])
                if (const float amount = value (amountId (to, by)); amount > 0.0f) lines.push_back ({ to, by, amount });

    // Lines that go up in number close a circle or come from a lower operator, and only push others back while there is room.
    for (int round = 0; round < numOperators; ++round)
        for (auto& l : lines)
            if (l.by != l.to && column[(std::size_t) l.by] <= column[(std::size_t) l.to] && column[(std::size_t) l.to] + 1 < numOperators)
            {
                const bool isBack = std::any_of (lines.begin(), lines.end(), [&] (auto& other) { return other.to == l.by && other.by == l.to && l.by < l.to; });
                if (! isBack) column[(std::size_t) l.by] = column[(std::size_t) l.to] + 1;
            }

    int last = 0, off = 0;
    for (int i = 0; i < numOperators; ++i) if (isOn[(std::size_t) i]) last = juce::jmax (last, column[(std::size_t) i]);

    const bool hasTray = std::find (isOn.begin(), isOn.end(), false) != isOn.end();
    const float height = (float) getHeight() - (hasTray ? trayHeight : 0.0f), step = juce::jmin (64.0f, (outputEdge() - 34.0f) / (float) juce::jmax (1, last + 1));
    std::array<float, (std::size_t) numOperators> wanted {};

    for (int c = 0; c <= last; ++c)
    {
        std::vector<int> members;
        for (int i = 0; i < numOperators; ++i)
            if (isOn[(std::size_t) i] && column[(std::size_t) i] == c)
            {
                float sum = 0, count = 0;
                for (auto& l : lines)
                    if (l.by == i && l.to != i && column[(std::size_t) l.to] < c) { sum += places[(std::size_t) l.to].y; ++count; }
                wanted[(std::size_t) i] = count > 0 ? sum / count : height * 0.5f;
                members.push_back (i);
            }

        std::stable_sort (members.begin(), members.end(), [&] (int a, int b) { return wanted[(std::size_t) a] < wanted[(std::size_t) b]; });

        // More than fit below each other stand in a zigzag.
        const int count = (int) members.size();
        const float gap = height / (float) juce::jmax (1, count);
        const bool isZigzag = gap < nodeSize + 6.0f;
        for (int n = 0; n < count; ++n)
        {
            const auto i = (std::size_t) members[(std::size_t) n];
            const float even = gap * ((float) n + 0.5f), x = outputEdge() - 26.0f - step * (float) c;
            places[i] = { x - (isZigzag && n % 2 == 1 ? nodeSize + 6.0f : 0.0f), count == 1 ? juce::jlimit (nodeSize, height - nodeSize, wanted[i]) : even };
        }
    }

    for (int i = 0; i < numOperators; ++i)
        if (! isOn[(std::size_t) i]) places[(std::size_t) i] = { 52.0f + (nodeSize + 6.0f) * (float) off++, (float) getHeight() - trayHeight * 0.5f };

    placeOutputs (height);
}

/** Straight to the right, or below the operators that stand there, and far enough apart to take hold of each. */
void AlgorithmDisplay::placeOutputs (float height)
{
    constexpr float apart = 14.0f, passing = nodeSize * 0.5f + 5.0f;
    std::vector<std::pair<float, int>> order;
    outputs.fill ({});

    for (int i = 0; i < numOperators; ++i)
    {
        if (! isOn[(std::size_t) i] || value (idOf (i, "output")) <= 0.0f) continue;
        const auto from = placeOf (i);
        bool isBlocked = false;
        for (int other = 0; other < numOperators; ++other)
            isBlocked = isBlocked || (isOn[(std::size_t) other] && placeOf (other).x > from.x && std::abs (placeOf (other).y - from.y) < passing);
        order.push_back ({ from.y + (isBlocked ? passing : 0.0f), i });
    }

    std::sort (order.begin(), order.end());
    float free = 7.0f;
    for (auto& [y, i] : order)
    {
        y = juce::jmax (y, free);
        free = y + apart;
    }

    // What was pushed out below goes back up.
    float lowest = height - 7.0f;
    for (auto at = order.rbegin(); at != order.rend(); ++at)
    {
        at->first = juce::jmin (at->first, lowest);
        lowest = at->first - apart;
        outputs[(std::size_t) at->second] = at->first;
    }
}

//==============================================================================
juce::Path AlgorithmDisplay::pathOf (const Line& l) const
{
    const auto from = placeOf (l.by), to = placeOf (l.to);
    juce::Path path;

    if (l.by == l.to)
    {
        path.addCentredArc (from.x, from.y - nodeSize * 0.62f, 7.0f, 8.0f, 0.0f, -2.5f, 2.5f, true);
        return path;
    }

    const bool goesBack = from.x >= to.x;
    const float bow = goesBack ? 26.0f : 0.0f, reach = goesBack ? -14.0f : (to.x - from.x) * 0.45f;
    path.startNewSubPath (from);
    path.cubicTo (from.x + reach, from.y + bow, to.x - reach, to.y + bow, to.x, to.y);
    return path;
}

juce::Path AlgorithmDisplay::outputOf (int index) const
{
    const auto from = placeOf (index);
    const float y = outputs[(std::size_t) index].value_or (from.y), bend = juce::jmin (from.x + 24.0f, outputEdge());
    juce::Path path;
    path.startNewSubPath (from);
    path.cubicTo (from.x + 8.0f, y, from.x + 12.0f, y, bend, y);
    path.lineTo (outputEdge(), y);
    return path;
}

juce::Point<float> AlgorithmDisplay::pointOn (const Line& l, float share) const
{
    const auto path = pathOf (l);
    return path.getPointAlongPath (path.getLength() * share);
}

std::vector<DeviceDisplay::Handle> AlgorithmDisplay::handles() const
{
    std::vector<Handle> result;

    const auto along = [this] (std::string id, juce::Point<float> at)
    {
        const float now = value (id);
        return Axis { std::move (id), [now, at] (float y) { return juce::jlimit (0.0, 100.0, (double) now + (at.y - y) * 100.0 / handleReach); } };
    };

    for (auto& l : lines)
    {
        const auto at = pointOn (l, 0.5f);
        const auto name = l.to == l.by ? "Feedback of " + juce::String (l.to + 1) : juce::String (l.by + 1) + " modulates " + juce::String (l.to + 1);
        result.push_back ({ name, at, {}, along (amountId (l.to, l.by), at) });
    }

    for (int i = 0; i < numOperators; ++i)
        if (const auto y = outputs[(std::size_t) i])
        {
            const juce::Point<float> at { outputEdge() - 4.0f, *y };
            result.push_back ({ "Output of " + juce::String (i + 1), at, {}, along (idOf (i, "output"), at) });
        }

    return result;
}

void AlgorithmDisplay::drawLine (juce::Graphics& g, const Line& l) const
{
    const auto path = pathOf (l);
    const auto tint = colorOf (l.by);
    g.setColour (tint.withAlpha (0.35f + 0.65f * juce::jmin (1.0f, l.amount * 0.02f)));
    g.strokePath (path, juce::PathStrokeType (1.0f + l.amount * 0.035f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    if (l.by == l.to) return;

    // An arrow just before the operator that it turns.
    const float length = path.getLength(), at = juce::jmax (0.0f, length - nodeSize * 0.5f - 3.0f);
    const auto tip = path.getPointAlongPath (at), before = path.getPointAlongPath (juce::jmax (0.0f, at - 7.0f));
    juce::Path arrow;
    arrow.addArrow ({ before, tip }, 0.0f, 7.0f, 7.0f);
    g.fillPath (arrow);
}

void AlgorithmDisplay::drawOperator (juce::Graphics& g, int i) const
{
    const auto box = juce::Rectangle<float> (nodeSize, nodeSize).withCentre (placeOf (i));
    const bool on = isOn[(std::size_t) i];
    drawRaised (g, box, on ? shade::of (colorOf (i)) : shade::faceOff, size::radiusControl);
    if (i == shown) drawSolidRing (g, box.expanded (2.5f), size::radiusControl + 2.0f);
    g.setColour (on ? color::ink : color::text3);
    drawText (g, juce::String (i + 1), TextStyle::strong, box.toNearestInt(), juce::Justification::centred);
}

void AlgorithmDisplay::draw (juce::Graphics& g)
{
    const auto edge = juce::Rectangle<float> (outputEdge(), 0.0f, outputWidth, (float) getHeight());
    const bool isTarget = pulling && pulling->hasMoved && pulling->at.x > outputEdge();
    g.setColour (isTarget ? color::outline : color::recess);
    g.fillRect (edge);
    g.setColour (color::text3);
    {
        const juce::Graphics::ScopedSaveState state (g);
        g.addTransform (juce::AffineTransform::rotation (-juce::MathConstants<float>::halfPi, edge.getCentreX(), edge.getCentreY()));
        drawText (g, "Heard", TextStyle::small, juce::Rectangle<int> (60, 14).withCentre (edge.getCentre().toInt()), juce::Justification::centred);
    }

    if (std::find (isOn.begin(), isOn.end(), false) != isOn.end())
    {
        g.setColour (color::text3);
        drawText (g, "Off", TextStyle::small, { 8, getHeight() - (int) trayHeight, 40, (int) trayHeight });
    }

    for (int i = 0; i < numOperators; ++i)
        if (outputs[(std::size_t) i])
        {
            const float output = value (idOf (i, "output"));
            g.setColour (colorOf (i).withAlpha (0.35f + 0.0065f * output));
            g.strokePath (outputOf (i), juce::PathStrokeType (1.0f + output * 0.035f, juce::PathStrokeType::curved));
        }

    for (auto& l : lines) drawLine (g, l);
    for (int i = 0; i < numOperators; ++i) drawOperator (g, i);

    if (pulling && pulling->hasMoved)
    {
        g.setColour (colorOf (pulling->from));
        const auto over = operatorAt (pulling->at);
        g.drawLine ({ placeOf (pulling->from), over ? placeOf (*over) : pulling->at }, 2.0f);
        if (over) drawSolidRing (g, juce::Rectangle<float> (nodeSize, nodeSize).withCentre (placeOf (*over)).expanded (2.5f), size::radiusControl + 2.0f, colorOf (pulling->from));
    }
}

//==============================================================================
std::optional<int> AlgorithmDisplay::operatorAt (juce::Point<float> p) const
{
    for (int i = 0; i < numOperators; ++i)
        if (juce::Rectangle<float> (nodeSize + 4.0f, nodeSize + 4.0f).withCentre (placeOf (i)).contains (p)) return i;
    return {};
}

void AlgorithmDisplay::mouseDown (const juce::MouseEvent& e)
{
    const auto found = operatorAt (e.position);
    if (! found || e.mods.isPopupMenu()) return DeviceDisplay::mouseDown (e);

    ValueControl::finishWheelEdit();
    choose (*found);
    if (e.getNumberOfClicks() == 1) pulling = Pulling { *found, e.position };
}

void AlgorithmDisplay::mouseDrag (const juce::MouseEvent& e)
{
    if (! pulling) return DeviceDisplay::mouseDrag (e);
    if (! pulling->hasMoved && ! isRealDrag (e)) return;
    pulling->hasMoved = true;
    pulling->at = e.position;
    repaint();
}

void AlgorithmDisplay::mouseUp (const juce::MouseEvent& e)
{
    if (! pulling) return DeviceDisplay::mouseUp (e);
    const auto was = *std::exchange (pulling, std::nullopt);
    repaint();
    if (! was.hasMoved) return;

    if (const auto to = operatorAt (e.position)) connect (was.from, *to);
    else if (e.position.x > outputEdge() && value (idOf (was.from, "output")) == 0.0f)
        device.set ({ { idOf (was.from, "on"), 1 }, { idOf (was.from, "output"), 100 } }, "Hear operator " + juce::String (was.from + 1));
}

/** One step for all that it takes to hear the connection. */
void AlgorithmDisplay::connect (int by, int to)
{
    const auto id = amountId (to, by);
    if (isOn[(std::size_t) by] && isOn[(std::size_t) to] && value (id) > 0.0f) return;

    std::vector<ShownDevice::Value> changes { { id, by == to ? 25.0 : 35.0 } };
    for (int i : { by, to }) if (! isOn[(std::size_t) i]) changes.push_back ({ idOf (i, "on"), 1 });
    device.set (std::move (changes), by == to ? juce::String ("Add feedback") : "Connect operators");
}

void AlgorithmDisplay::mouseMove (const juce::MouseEvent& e)
{
    DeviceDisplay::mouseMove (e);
    if (operatorAt (e.position)) setMouseCursor (juce::MouseCursor::DraggingHandCursor);
}

void AlgorithmDisplay::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (const auto found = operatorAt (e.position))
        return device.set (idOf (*found, "on"), isOn[(std::size_t) *found] ? 0 : 1);
    DeviceDisplay::mouseDoubleClick (e);
}

Hint AlgorithmDisplay::hintAt (juce::Point<int> p, juce::ModifierKeys keys)
{
    if (const auto found = operatorAt (p.toFloat()))
        return { "Operator " + juce::String (*found + 1), { { "Drag to another", "Modulate it" }, { "Drag to the edge", "Hear it" }, { "Double-click", isOn[(std::size_t) *found] ? "Off" : "On" } } };
    return DeviceDisplay::hintAt (p, keys);
}
}
