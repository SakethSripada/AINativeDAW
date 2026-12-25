#include "StepRows.h"
#include "dsp/devices/steps/StepsDevice.h"
#include "ui/support/PointerMenu.h"
#include "ui/theme/DeviceSurface.h"
#include "ui/theme/Text.h"
#include <algorithm>
#include <numeric>

namespace daw::ui
{
namespace steps = dsp::steps;

namespace
{
/** Rows of switches need less height than those with levels. */
constexpr int shares[] { 10, 10, 10, 10, 9, 5 };

const steps::LaneInfo& infoOf (int row)     { return steps::lanes[(std::size_t) row]; }

juce::String describe (int row, float v)
{
    const auto number = juce::String (juce::roundToInt (std::abs (v)));
    switch ((steps::Lane) row)
    {
        case steps::volume:     return number + " %";
        case steps::filter:     return v == 0.0f ? juce::String ("open") : v < 0.0f ? "low pass " + number : "high pass " + number;
        case steps::pan:        return v == 0.0f ? juce::String ("center") : number + (v < 0.0f ? " left" : " right");
        case steps::pitch:      return (v > 0.0f ? "+" : v < 0.0f ? "-" : "") + number + " st";
        case steps::repeat:     return v == 1.0f ? juce::String ("once") : number + " times";
        case steps::reverse:    return v > 0.5f ? "backward" : "forward";
        case steps::numLanes:   break;
    }
    return {};
}
}

juce::Rectangle<int> StepRows::rowIn (juce::Point<int> size, int row)
{
    const int all = std::accumulate (std::begin (shares), std::end (shares), 0), height = size.y - gap * (numRows - 1) - ruler - margin;
    const int before = std::accumulate (shares, shares + row, 0);
    const int top = before * height / all, bottom = (before + shares[row]) * height / all;
    return { margin, ruler + top + row * gap, size.x - 2 * margin, bottom - top };
}

int StepRows::numColumns() const
{
    std::size_t most = 1;
    for (auto& r : rows) most = std::max (most, r.values.size());
    return (int) most;
}

juce::Rectangle<int> StepRows::cell (int row, int step) const
{
    auto area = rowArea (row).withTrimmedLeft (nameWidth);
    const int columns = numColumns(), left = step * area.getWidth() / columns, right = (step + 1) * area.getWidth() / columns;
    return area.withX (area.getX() + left).withWidth (juce::jmax (2, right - left - 2));
}

StepRows::Cell StepRows::cellAt (juce::Point<int> p) const
{
    for (int row = 0; row < numRows; ++row)
    {
        const auto area = rowArea (row);
        if (! area.contains (p)) continue;
        return { row, p.x < margin + nameWidth ? -1 : juce::jlimit (0, numColumns() - 1, (p.x - margin - nameWidth) * numColumns() / juce::jmax (1, area.getWidth() - nameWidth)) };
    }
    return {};
}

void StepRows::setHovered (Cell c)
{
    if (hovered == c) return;
    hovered = c;
    repaint();
}

void StepRows::refresh()
{
    const auto* plugin = device.builtIn();
    if (plugin == nullptr || plugin->processor() == nullptr) return;

    for (std::size_t i = 0; i < rows.size(); ++i)
        if (auto now = plugin->dataText (i); now != rows[i].text)
        {
            rows[i].text = std::move (now);
            const auto data = std::dynamic_pointer_cast<const steps::LaneSteps> (steps::parseLane ((steps::Lane) i, rows[i].text).data);
            rows[i].values = data != nullptr && ! rows[i].text.empty() ? std::vector<float> (data->values.begin(), data->values.begin() + data->size)
                                                                       : std::vector<float> (usualLength, steps::lanes[i].neutral);
            cells.invalidate();
            repaint();
        }

    if (const int now = juce::roundToInt (device.meter (0)); std::exchange (playing, now) != now) repaint();
}

void StepRows::drawCell (juce::Graphics& g, int row, int step) const
{
    const auto& values = rows[(std::size_t) row].values;
    const auto& info = infoOf (row);
    const float v = values[(std::size_t) step % values.size()];
    const auto box = cell (row, step).toFloat();
    const bool isAgain = step >= (int) values.size(), isNeutral = v == info.neutral;

    // The beats are told apart by their ground.
    fillRounded (g, box, juce::Colours::white.withAlpha (step / 4 % 2 == 0 ? 0.075f : 0.040f), size::radiusNote);
    const auto accent = device.color();
    const float strength = isAgain ? 0.35f : 1.0f;
    g.setColour (accent.withMultipliedAlpha (strength * (isNeutral && row != steps::volume ? 0.45f : 1.0f)));

    if (row == steps::repeat)
    {
        // As many strokes as the ear will hear.
        const int count = juce::roundToInt (v);
        const float each = box.getWidth() / (float) count;
        if (count == 1) return;
        const float gapWithin = each > 5.0f ? 1.5f : 1.0f;
        for (int i = 0; i < count; ++i) g.fillRect (juce::Rectangle<float> (box.getX() + each * (float) i, box.getY() + 3.0f, juce::jmax (1.0f, each - gapWithin), box.getHeight() - 6.0f));
        return;
    }

    if (row == steps::reverse)
    {
        if (v < 0.5f) return;
        juce::Path arrow;
        const auto a = box.withSizeKeepingCentre (juce::jmin (12.0f, box.getWidth() - 2.0f), juce::jmin (11.0f, box.getHeight() - 2.0f));
        arrow.addTriangle (a.getX(), a.getCentreY(), a.getRight(), a.getY(), a.getRight(), a.getBottom());
        return g.fillPath (arrow);
    }

    const auto yOf = [&] (float x) { return juce::jmap (x, info.min, info.max, box.getBottom() - 1.0f, box.getY() + 1.0f); };
    const float from = yOf (row == steps::volume ? info.min : info.neutral), to = yOf (v);
    if (std::abs (from - to) < 1.0f)
    {
        g.fillRect (box.withY (from - 0.75f).withHeight (1.5f));
        return;
    }

    // A bar with a bright end, which is what the mouse moves.
    const auto bar = juce::Rectangle<float>::leftTopRightBottom (box.getX(), juce::jmin (from, to), box.getRight(), juce::jmax (from, to));
    fillRounded (g, bar, accent.withMultipliedAlpha (strength * 0.55f), size::radiusNote);
    fillRounded (g, bar.withHeight (juce::jmin (bar.getHeight(), 2.5f)).withY (to < from ? bar.getY() : bar.getBottom() - juce::jmin (bar.getHeight(), 2.5f)), accent.interpolatedWith (juce::Colours::white, 0.2f).withMultipliedAlpha (strength), 1.0f);
}

void StepRows::drawCells (juce::Graphics& g) const
{
    drawGlass (g, getLocalBounds(), device.look(), 0.12f);

    g.setColour (color::text3);
    for (int step = 0; step < numColumns(); step += 4)
        drawText (g, juce::String (step + 1), TextStyle::tiny, cell (0, step).withY (1).withHeight (ruler - 1).withWidth (24));

    for (int row = 0; row < numRows; ++row)
    {
        const auto& values = rows[(std::size_t) row].values;
        if (values.empty()) continue;
        const bool isIdle = std::ranges::all_of (values, [&] (float v) { return v == infoOf (row).neutral; });
        g.setColour (isIdle ? color::text3 : color::text);
        drawText (g, toJuce (infoOf (row).name), TextStyle::small, rowArea (row).withWidth (nameWidth).withTrimmedLeft (4));
        for (int step = 0; step < numColumns(); ++step) drawCell (g, row, step);
    }

    finishGlass (g, getLocalBounds(), colorBehind (*this, 0), colorBehind (*this, getHeight() - 1));
}

void StepRows::paint (juce::Graphics& g)
{
    cells.paint (g, getLocalBounds(), true, [this] (juce::Graphics& to) { drawCells (to); });

    if (hovered.row >= 0)
        fillRounded (g, (hovered.step < 0 ? rowArea (hovered.row).withWidth (nameWidth - 4) : cell (hovered.row, hovered.step)).toFloat(), juce::Colours::white.withAlpha (0.09f), size::radiusNote);

    drawPlaying (g);
    if (pressed) drawValue (g);
}

/** What is being drawn, beside its step. */
void StepRows::drawValue (juce::Graphics& g) const
{
    const auto& values = rows[(std::size_t) pressed->row].values;
    const auto text = describe (pressed->row, values[(std::size_t) pressed->step % values.size()]);
    const auto box = cell (pressed->row, pressed->step);
    const int width = juce::roundToInt (textWidth (text, TextStyle::strong)) + 14;
    const auto label = juce::Rectangle<int> (width, 18).withCentre (box.getCentre()).withX (box.getRight() + 6 + width < getWidth() ? box.getRight() + 6 : box.getX() - 6 - width);
    fillRounded (g, label.toFloat(), color::on, size::radiusItem);
    g.setColour (color::ink);
    drawText (g, text, TextStyle::strong, label, juce::Justification::centred);
}

void StepRows::drawPlaying (juce::Graphics& g) const
{
    if (playing <= 0) return;
    for (int row = 0; row < numRows; ++row)
        if (const auto& values = rows[(std::size_t) row].values; ! values.empty())
        {
            const auto box = cell (row, (playing - 1) % (int) values.size()).toFloat();
            fillRounded (g, box, color::select.withAlpha (0.20f), size::radiusNote);
            fillRounded (g, box.withTop (box.getBottom() - 2.0f), color::select, 1.0f);
        }

    const auto lamp = cell (0, (playing - 1) % numColumns()).toFloat();
    drawPill (g, lamp.withY (4.0f).withHeight (4.0f), color::select);
}

float StepRows::valueAt (int row, float y) const
{
    const auto& info = infoOf (row);
    const auto area = rowArea (row).toFloat().reduced (0.0f, 1.0f);
    const float share = juce::jlimit (0.0f, 1.0f, (area.getBottom() - y) / area.getHeight());
    const float v = std::round ((info.min + share * (info.max - info.min)) / info.step) * info.step;

    // The middle is easy to hit, since it means that nothing happens. In the pitch each semitone counts.
    const float neutralY = area.getBottom() - (info.neutral - info.min) / (info.max - info.min) * area.getHeight();
    return info.min < 0.0f && row != steps::pitch && std::abs (y - neutralY) <= 2.0f ? info.neutral : v;
}

void StepRows::apply (int row, const std::vector<float>& values, const juce::String& label)
{
    const bool isPlain = values.size() == (std::size_t) usualLength && std::ranges::all_of (values, [&] (float v) { return v == infoOf (row).neutral; });
    const std::vector<commands::Session::PropertyValue> change { { deviceRef (device.number), std::string (infoOf (row).id), isPlain ? std::string() : steps::printLane ((steps::Lane) row, values) } };
    if (device.isChanging()) return device.changeProperties (change);
    device.begin (label);
    device.changeProperties (change);
    device.end (true);
}

/** Everything between two moments of a drag gets the value under the mouse. */
void StepRows::drawAt (Cell from, Cell to)
{
    auto values = rows[(std::size_t) from.row].values;
    const float v = from.row == steps::reverse ? painted : valueAt (from.row, penY);
    for (int step = juce::jmin (from.step, to.step); step <= juce::jmax (from.step, to.step); ++step) values[(std::size_t) step % values.size()] = v;
    apply (from.row, values, "Draw steps");
    refresh();
}

void StepRows::mouseDown (const juce::MouseEvent& e)
{
    const auto at = cellAt (e.getPosition());
    if (at.row < 0 || rows[(std::size_t) at.row].values.empty()) return;
    if (at.step < 0 || e.mods.isPopupMenu()) return showMenu (at.row);

    const auto& values = rows[(std::size_t) at.row].values;
    painted = values[(std::size_t) at.step % values.size()] > 0.5f ? 0.0f : 1.0f;
    pressed = at;
    device.begin ("Draw steps");
    penY = lastY = e.position.y;
    drawAt (at, at);
}

void StepRows::mouseDrag (const juce::MouseEvent& e)
{
    if (! pressed || ! device.isChanging()) return;
    const auto area = rowArea (pressed->row);
    const Cell now { pressed->row, cellAt ({ juce::jlimit (margin + nameWidth, getWidth() - margin - 1, e.x), area.getCentreY() }).step };
    const auto limits = area.toFloat();
    penY = juce::jlimit (limits.getY(), limits.getBottom(), penY + (e.position.y - std::exchange (lastY, e.position.y)) * (e.mods.isShiftDown() ? 0.1f : 1.0f));
    drawAt (*pressed, now);
    pressed = now;
    setHovered (now);
}

void StepRows::mouseUp (const juce::MouseEvent&)
{
    if (std::exchange (pressed, std::nullopt) && device.isChanging()) device.end (true);
    repaint();
}

void StepRows::showMenu (int row)
{
    const auto now = rows[(std::size_t) row].values;
    const float neutral = infoOf (row).neutral;
    juce::PopupMenu menu, lengths;

    const auto item = [&] (juce::PopupMenu& to, const juce::String& name, std::vector<float> values, bool isTicked = false)
    {
        to.addItem (name, true, isTicked, [safe = SafePointer (this), row, name, values = std::move (values)] { if (safe != nullptr) safe->apply (row, values, name); });
    };

    for (int n : { 3, 4, 5, 6, 7, 8, 12, 16, 24, 32 })
    {
        auto values = now;
        for (std::size_t i = now.size(); i < (std::size_t) n; ++i) values.push_back (now[i % now.size()]);
        values.resize ((std::size_t) n);
        item (lengths, juce::String (n) + " steps", values, (int) now.size() == n);
    }
    menu.addSubMenu ("Length", lengths);

    auto earlier = now, later = now;
    std::rotate (earlier.begin(), earlier.begin() + 1, earlier.end());
    std::rotate (later.begin(), later.end() - 1, later.end());
    item (menu, "Move earlier", earlier);
    item (menu, "Move later", later);

    auto random = now;
    auto& source = juce::Random::getSystemRandom();
    const bool isRare = row == steps::repeat || row == steps::reverse || row == steps::pitch;
    static constexpr float intervals[] { -12, -5, 5, 7, 12 }, counts[] { 2, 3, 4, 8 };
    for (auto& v : random)
    {
        const bool isHit = ! isRare || source.nextFloat() < 0.25f;
        v = ! isHit ? neutral : row == steps::pitch ? intervals[source.nextInt (5)] : row == steps::repeat ? counts[source.nextInt (4)] : row == steps::reverse ? 1.0f
            : std::round (infoOf (row).min + source.nextFloat() * (infoOf (row).max - infoOf (row).min));
    }
    item (menu, "Random", random);
    menu.addSeparator();
    item (menu, "Clear", std::vector<float> (now.size(), neutral));
    menu.showMenuAsync (menuAtPointer().withMinimumWidth (140).withStandardItemHeight (24).withDeletionCheck (*this));
}

Hint StepRows::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    const auto at = pressed ? *pressed : cellAt (p);
    if (at.row < 0 || rows[(std::size_t) at.row].values.empty()) return {};
    const auto& values = rows[(std::size_t) at.row].values;
    const auto name = toJuce (infoOf (at.row).name);
    if (at.step < 0) return { name + ", " + juce::String ((int) values.size()) + " steps", { { "Click", "Length, random, clear" } } };
    const auto step = (std::size_t) at.step % values.size();
    return { name + " " + juce::String ((int) step + 1) + ": " + describe (at.row, values[step]), { { at.row == steps::reverse ? "Click" : "Drag", at.row == steps::reverse ? "Turn around" : "Draw" }, { "Shift drag", "Fine" }, { "Right click", "Length, random, clear" } } };
}
}
