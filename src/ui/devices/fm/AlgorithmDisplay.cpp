#include "AlgorithmDisplay.h"
#include "ui/devices/fm/OperatorDisplays.h"
#include "ui/support/CanvasDrag.h"
#include "ui/theme/DeviceSurface.h"
#include "ui/theme/TrackColors.h"

namespace daw::ui
{
namespace fm = dsp::fm;

namespace
{
constexpr float handleReach = 70.0f;                // pixels of a drag over the whole range of an amount
}

AlgorithmDisplay::AlgorithmDisplay (ShownDevice& d) : DeviceDisplay (d)     { keepLayers (0.14f); }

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

void AlgorithmDisplay::refresh()
{
    DeviceDisplay::refresh();
    notes.update (device, secondsNow());

    const int most = juce::roundToInt (device.meter (1)), limit = most > 0 && (float) most < device.value ("voices") ? most : 0;
    if (std::exchange (fewerNotes, limit) != limit) repaint();

    for (int i = 0; i < numOperators; ++i)
    {
        const float now = notes.latest() != nullptr && isOn[(std::size_t) i] ? operatorLevel (device, i, *notes.latest()) : 0.0f;
        if (std::abs (now - open[(std::size_t) i]) < (now == 0.0f ? 1.0e-4f : 0.01f)) continue;
        open[(std::size_t) i] = now;
        repaint (boxOf (i).expanded (13.0f).getSmallestIntegerContainer());
    }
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

    markBackward();
    for (int round = 0; round < numOperators; ++round)
        for (auto& l : lines)
            if (l.by != l.to && ! l.isBackward) column[(std::size_t) l.by] = juce::jmax (column[(std::size_t) l.by], column[(std::size_t) l.to] + 1);

    int last = 0, off = 0;
    for (int i = 0; i < numOperators; ++i) if (isOn[(std::size_t) i]) last = juce::jmax (last, column[(std::size_t) i]);

    const bool hasTray = std::find (isOn.begin(), isOn.end(), false) != isOn.end();
    const float bottom = (float) getHeight() - (hasTray ? trayHeight : 0.0f), height = juce::jmax (1.0f, bottom - top);

    // As large as the fullest column and the number of columns let them be.
    int most = 1;
    for (int c = 0; c <= last; ++c)
    {
        int count = 0;
        for (int i = 0; i < numOperators; ++i) if (isOn[(std::size_t) i] && column[(std::size_t) i] == c) ++count;
        most = juce::jmax (most, count);
    }
    const float across = (outputEdge() - 40.0f) / (float) (last + 1);
    const float each = height / (float) most;
    showsPitch = each - 28.0f >= 38.0f;
    largest = juce::jlimit (22.0f, 72.0f, juce::jmin (each - (showsPitch ? 34.0f : 12.0f), across - 22.0f));

    // Many side by side stand in two rows of their own, where each second one reaches between two others.
    const bool isRow = last == 0 && most > 4;
    if (isRow) largest = juce::jlimit (22.0f, 56.0f, (2.0f * height / (float) (most - 1) - 10.0f) / (1.0f + 2.0f / (float) (most - 1)));
    const float step = juce::jmin (largest * 2.1f, (outputEdge() - largest - 52.0f) / (float) juce::jmax (1, last));
    for (int i = 0; i < numOperators; ++i)
    {
        const float strength = juce::jlimit (0.0f, 1.0f, 1.0f + value (idOf (i, "level")) / 48.0f);
        sizes[(std::size_t) i] = isOn[(std::size_t) i] ? juce::jmax (20.0f, largest * (0.52f + 0.48f * strength)) : traySize;
    }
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
                wanted[(std::size_t) i] = count > 0 ? sum / count : top + height * 0.5f;
                members.push_back (i);
            }

        std::stable_sort (members.begin(), members.end(), [&] (int a, int b) { return wanted[(std::size_t) a] < wanted[(std::size_t) b]; });

        // More than fit below each other stand in a zigzag.
        const int count = (int) members.size();
        const float gap = height / (float) juce::jmax (1, count);
        const bool isZigzag = isRow || gap < largest + 4.0f;
        for (int n = 0; n < count; ++n)
        {
            const auto i = (std::size_t) members[(std::size_t) n];
            const float even = isZigzag ? juce::jmap ((float) n / (float) juce::jmax (1, count - 1), top + largest * 0.5f + 2.0f, bottom - largest * 0.5f - 3.0f) : top + gap * ((float) n + 0.5f);
            const float x = outputEdge() - largest * 0.5f - 26.0f - step * (float) c;
            places[i] = { x - (isZigzag && n % 2 == 1 ? largest + (isRow ? 40.0f : 6.0f) : 0.0f), count == 1 ? juce::jlimit (top + largest * 0.5f + 8.0f, juce::jmax (top + largest * 0.5f + 8.0f, bottom - largest * 0.5f - 6.0f), wanted[i]) : even };
        }
    }

    // A short chain stands nearer the middle, and its outputs lead to the edge.
    float leftmost = outputEdge();
    for (int i = 0; i < numOperators; ++i) if (isOn[(std::size_t) i]) leftmost = juce::jmin (leftmost, places[(std::size_t) i].x - largest * 0.5f);
    for (int i = 0; i < numOperators; ++i) if (isOn[(std::size_t) i]) places[(std::size_t) i].x -= juce::jmax (0.0f, leftmost - 30.0f) * 0.4f;

    for (int i = 0; i < numOperators; ++i)
        if (! isOn[(std::size_t) i]) places[(std::size_t) i] = { 52.0f + (traySize + 8.0f) * (float) off++, (float) getHeight() - trayHeight * 0.5f - 1.0f };

    placeOutputs (bottom);
}

/** Following the sound back from what is heard, a line from an operator that one has come through closes a circle. It
    can't put that operator further left. */
void AlgorithmDisplay::markBackward()
{
    enum class State { unseen, open, done };
    ForEach<State> states {};

    const auto visit = [&] (auto& self, int to) -> void
    {
        states[(std::size_t) to] = State::open;
        for (auto& l : lines)
        {
            if (l.to != to || l.by == to) continue;
            l.isBackward = states[(std::size_t) l.by] == State::open;
            if (states[(std::size_t) l.by] == State::unseen) self (self, l.by);
        }
        states[(std::size_t) to] = State::done;
    };

    for (bool heard : { true, false })
        for (int i = 0; i < numOperators; ++i)
            if (isOn[(std::size_t) i] && states[(std::size_t) i] == State::unseen && (value (idOf (i, "output")) > 0.0f) == heard) visit (visit, i);
}

/** Straight to the right, or below the operators that stand there, and far enough apart to take hold of each. */
void AlgorithmDisplay::placeOutputs (float bottom)
{
    constexpr float apart = 14.0f;
    const float passing = largest * 0.5f + 5.0f;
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
    float free = top + 7.0f;
    for (auto& [y, i] : order)
    {
        y = juce::jmax (y, free);
        free = y + apart;
    }

    // What was pushed out below goes back up.
    float lowest = bottom - 7.0f;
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
        const float size = sizeOf (l.by);
        path.addCentredArc (from.x - size * 0.30f, from.y - size * 0.44f, juce::jmax (7.0f, size * 0.22f), juce::jmax (8.0f, size * 0.24f), -0.5f, -2.5f, 2.5f, true);
        return path;
    }

    const bool goesBack = from.x >= to.x;
    const float bow = goesBack ? largest * 0.9f + (showsPitch ? 26.0f : 0.0f) : 0.0f, reach = goesBack ? -14.0f : (to.x - from.x) * 0.45f;
    path.startNewSubPath (from);
    path.cubicTo (from.x + reach, from.y + bow, to.x - reach, to.y + bow, to.x, to.y);
    return path;
}

juce::Path AlgorithmDisplay::outputOf (int index) const
{
    const auto from = placeOf (index);
    const float y = outputs[(std::size_t) index].value_or (from.y), half = sizeOf (index) * 0.5f, bend = juce::jmin (from.x + half + 16.0f, outputEdge());
    juce::Path path;
    path.startNewSubPath (from);
    path.cubicTo (from.x + half * 0.5f, y, from.x + half, y, bend, y);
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

    for (int i = 0; i < numOperators; ++i)
    {
        if (! isOn[(std::size_t) i]) continue;
        const auto at = gripOf (i);
        const float now = value (idOf (i, "level"));
        Handle h { "Level of " + juce::String (i + 1), at, {}, { idOf (i, "level"), [now, at] (float y) { return juce::jlimit (-60.0, 6.0, (double) now + (at.y - y) * 0.45); } } };
        h.reach = 7.0f;
        h.isDrawn = false;
        result.push_back (std::move (h));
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
    const float length = path.getLength(), at = juce::jmax (0.0f, length - sizeOf (l.to) * 0.5f - 4.0f);
    const auto tip = path.getPointAlongPath (at), before = path.getPointAlongPath (juce::jmax (0.0f, at - 7.0f));
    juce::Path arrow;
    arrow.addArrow ({ before, tip }, 0.0f, 9.0f, 9.0f);
    g.fillPath (arrow);
}

void AlgorithmDisplay::drawOperator (juce::Graphics& g, int i) const
{
    const auto box = boxOf (i);
    const bool on = isOn[(std::size_t) i];
    const auto tint = colorOf (i);
    const float size = box.getWidth();

    if (! on)
    {
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.fillEllipse (box);
        g.setColour (juce::Colours::white.withAlpha (0.22f));
        g.drawEllipse (box.reduced (0.5f), 1.0f);
        g.setColour (color::text2);
        return drawText (g, juce::String (i + 1), TextStyle::small, box.toNearestInt(), juce::Justification::centred);
    }

    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillEllipse (box.translated (0.0f, 2.0f).expanded (1.0f));
    g.setGradientFill (juce::ColourGradient::vertical (tint.interpolatedWith (juce::Colours::white, 0.20f), box.getY(), tint.darker (0.35f), box.getBottom()));
    g.fillEllipse (box);

    if (size >= 38.0f)
    {
        // The envelope in the lower half, and above it the number and the pitch beside the note's.
        const auto area = box.withTrimmedTop (size * 0.52f).withTrimmedBottom (size * 0.20f).reduced (size * 0.16f, 0.0f);
        const auto envelope = smallEnvelope (device, i, area);
        g.setColour (juce::Colours::white.withAlpha (0.32f));
        g.fillPath (envelope);
        g.setColour (color::ink.withAlpha (0.80f));
        g.strokePath (envelope, juce::PathStrokeType (1.2f, juce::PathStrokeType::curved));
        g.setColour (color::ink);
        drawText (g, juce::String (i + 1), TextStyle::title, box.toNearestInt().withTrimmedTop (juce::roundToInt (size * 0.10f)).withHeight (juce::roundToInt (size * 0.36f)), juce::Justification::centred);
    }
    else
    {
        g.setColour (color::ink);
        drawText (g, juce::String (i + 1), TextStyle::strong, box.toNearestInt(), juce::Justification::centred);
    }

    if (! showsPitch) return;
    const bool isFixed = device.choice (idOf (i, "tuning")) == (int) fm::Tuning::fixed;
    const auto id = idOf (i, isFixed ? "hertz" : "ratio");
    const auto pitch = parameterText (device.info (device.indexOf (id)), value (id));
    g.setColour (color::text);
    drawText (g, isFixed ? pitch : juce::String (juce::CharPointer_UTF8 ("\xc3\x97")) + " " + pitch, TextStyle::small,
              juce::Rectangle<int> (60, 13).withCentre ({ juce::roundToInt (box.getCentreX()), juce::roundToInt (box.getBottom()) + 12 }), juce::Justification::centred);
}

void AlgorithmDisplay::drawGround (juce::Graphics& g)
{
    // What reaches this edge is heard.
    const auto edge = juce::Rectangle<float> (outputEdge(), 0.0f, outputWidth, (float) getHeight());
    g.setGradientFill (juce::ColourGradient (device.color().withAlpha (0.10f), edge.getX(), 0.0f, device.color().withAlpha (0.24f), edge.getRight(), 0.0f, false));
    g.fillRect (edge);
    g.setColour (device.color().withAlpha (0.55f));
    g.fillRect (PixelGrid (g).down (edge.getX(), 0.0f, edge.getHeight()));

    const juce::Graphics::ScopedSaveState state (g);
    g.addTransform (juce::AffineTransform::rotation (-juce::MathConstants<float>::halfPi, edge.getCentreX(), edge.getCentreY()));
    g.setColour (color::text);
    drawText (g, "Heard", TextStyle::small, juce::Rectangle<int> (60, 14).withCentre (edge.getCentre().toInt()), juce::Justification::centred);
}

void AlgorithmDisplay::drawShape (juce::Graphics& g)
{
    if (std::find (isOn.begin(), isOn.end(), false) != isOn.end())
    {
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.fillRect (PixelGrid (g).across (10.0f, (float) getHeight() - trayHeight, outputEdge() - 20.0f));
        g.setColour (color::text2);
        drawText (g, "Off", TextStyle::small, { 14, getHeight() - (int) trayHeight, 30, (int) trayHeight - 2 });
    }

    for (int i = 0; i < numOperators; ++i)
        if (outputs[(std::size_t) i])
        {
            const float output = value (idOf (i, "output"));
            g.setColour (colorOf (i).withAlpha (0.40f + 0.0060f * output));
            g.strokePath (outputOf (i), juce::PathStrokeType (1.2f + output * 0.045f, juce::PathStrokeType::curved));
        }

    for (auto& l : lines) drawLine (g, l);
    for (int i = 0; i < numOperators; ++i) drawOperator (g, i);
}

void AlgorithmDisplay::draw (juce::Graphics& g)
{
    if (fewerNotes > 0)
    {
        g.setColour (color::text);
        drawText (g, "At most " + juce::String (fewerNotes) + " notes at once", TextStyle::small,
                  juce::Rectangle<int>::leftTopRightBottom ((int) outputEdge() - 160, 8, (int) outputEdge() - 8, 24), juce::Justification::centredRight);
    }

    // Rings of light while an envelope is open.
    for (int i = 0; i < numOperators; ++i)
        if (const float bright = open[(std::size_t) i]; bright > 0.0f)
            for (float out : { 2.0f, 5.0f, 9.0f })
            {
                g.setColour (colorOf (i).interpolatedWith (juce::Colours::white, 0.35f).withAlpha (bright * (0.75f - 0.07f * out)));
                g.drawEllipse (boxOf (i).expanded (out), 3.0f);
            }

    g.setColour (color::select);
    g.drawEllipse (boxOf (shown).expanded (3.0f), 1.6f);

    const auto current = currentHandle();
    for (int i = 0; i < numOperators; ++i)
        if (isOn[(std::size_t) i] && (i == shown || current == "Level of " + juce::String (i + 1)))
            drawHandle (g, gripOf (i), color::select, current == "Level of " + juce::String (i + 1) ? 9.0f : 7.0f);

    if (! pulling || ! pulling->hasMoved) return;
    if (pulling->at.x > outputEdge())
    {
        g.setColour (device.color().withAlpha (0.35f));
        g.fillRect (juce::Rectangle<float> (outputEdge(), 0.0f, outputWidth, (float) getHeight()));
    }
    const auto over = operatorAt (pulling->at);
    g.setColour (colorOf (pulling->from));
    g.drawLine ({ placeOf (pulling->from), over ? placeOf (*over) : pulling->at }, 2.5f);
    if (over) g.drawEllipse (boxOf (*over).expanded (4.0f), 2.5f);
}

/** On the rim, up and to the right. */
juce::Point<float> AlgorithmDisplay::gripOf (int index) const      { return placeOf (index).getPointOnCircumference (sizeOf (index) * 0.5f + 1.5f, 0.85f); }

bool AlgorithmDisplay::isGripAt (juce::Point<float> p) const
{
    for (int i = 0; i < numOperators; ++i) if (isOn[(std::size_t) i] && gripOf (i).getDistanceFrom (p) < 7.0f) return true;
    return false;
}

//==============================================================================
std::optional<int> AlgorithmDisplay::operatorAt (juce::Point<float> p) const
{
    for (int i = 0; i < numOperators; ++i)
        if (placeOf (i).getDistanceFrom (p) <= sizeOf (i) * 0.5f + 2.0f && ! isGripAt (p)) return i;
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
