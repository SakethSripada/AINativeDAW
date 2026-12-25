#include "ArpSteps.h"
#include "ui/support/CanvasDrag.h"
#include "ui/support/PointerMenu.h"
#include "ui/theme/Surface.h"
#include "ui/theme/Text.h"

namespace daw::ui
{
using dsp::arp::Step;
using Kind = Step::Kind;

namespace
{
constexpr const char* patternName = "pattern";

juce::String nameOf (const Step& s)
{
    switch (s.kind)
    {
        case Kind::next:    return "next note";
        case Kind::chord:   return "whole chord";
        case Kind::key:     return "key " + juce::String (s.key + 1) + " from the lowest";
        case Kind::tie:     return "holds the note before";
        case Kind::rest:    break;
    }

    return "rest";
}

juce::String describe (const Step& s)
{
    auto text = nameOf (s);
    if (s.kind == Kind::tie || s.kind == Kind::rest) return text;
    if (s.octave != 0) text << ", " << (s.octave > 0 ? "+" : "") << s.octave << (std::abs (s.octave) == 1 ? " octave" : " octaves");
    text << ", " << juce::roundToInt (s.velocity * 100.0f) << " %";
    if (s.chance < 1.0f) text << ", chance " << juce::roundToInt (s.chance * 100.0f) << " %";
    return text;
}
}

juce::Rectangle<int> ArpSteps::cell (int column) const
{
    const int all = columns();
    return juce::Rectangle<int>::leftTopRightBottom (column * getWidth() / all, 0, (column + 1) * getWidth() / all, getHeight()).reduced (1, 0);
}

void ArpSteps::setChoosing (bool c)
{
    if (std::exchange (isChoosing, c) != c) repaint();
}

void ArpSteps::changeChosen (const std::function<void (Step&)>& change)
{
    auto changed = steps;
    if (changed.empty()) return;
    change (changed[(std::size_t) chosen()]);
    device.changeProperties ({ { deviceRef (device.number), patternName, dsp::arp::printPattern (changed) } });
}

void ArpSteps::setChosen (const std::function<void (Step&)>& change)
{
    auto changed = steps;
    if (changed.empty()) return;
    change (changed[(std::size_t) chosen()]);
    apply (changed);
}

int ArpSteps::stepAt (juce::Point<int> p) const
{
    for (int i = 0; i < numCells(); ++i) if (cell (i).contains (p)) return i;
    return -1;
}

void ArpSteps::setHovered (int step)
{
    if (std::exchange (hovered, step) != step) repaint();
}

void ArpSteps::refresh()
{
    const auto* plugin = device.builtIn();
    if (plugin == nullptr || plugin->processor() == nullptr) return;

    if (const auto now = plugin->dataText (0); now != text)
    {
        text = now;
        const auto data = std::dynamic_pointer_cast<const dsp::arp::Pattern> (dsp::arp::parsePattern (now).data);
        steps = data != nullptr ? Steps (data->steps.begin(), data->steps.begin() + data->size) : Steps { {} };
        repaint();
    }

    if (const int now = juce::roundToInt (device.meter (0)); std::exchange (playing, now) != now) repaint();
}

void ArpSteps::paint (juce::Graphics& g)
{
    const auto accent = device.color();
    const int size = (int) steps.size();

    for (int i = 0; i < columns(); ++i)
    {
        const auto box = cell (i);
        const auto area = box.toFloat();
        const bool isPlus = i == size && size < dsp::arp::Pattern::maxSteps, isRepeat = i >= size;
        fillRounded (g, area, juce::Colours::white.withAlpha (hovered == i ? 0.09f : 0.04f), size::radiusNote);

        if (isPlus)
        {
            g.setColour (hovered == i ? color::text : color::text3);
            drawText (g, "+", TextStyle::strong, box, juce::Justification::centred);
            continue;
        }
        if (size == 0) continue;

        const auto& s = steps[(std::size_t) (i % size)];
        const float faint = isRepeat ? 0.28f : 1.0f;
        const bool isSounding = ! isRepeat && playing == i + 1;
        if (s.kind == Kind::rest || s.kind == Kind::tie)
        {
            g.setColour (color::text3.withMultipliedAlpha (faint));
            if (box.getWidth() >= 20) drawText (g, s.kind == Kind::tie ? "Tie" : "Rest", TextStyle::tiny, box, juce::Justification::centred);
            else if (s.kind == Kind::tie) drawPill (g, juce::Rectangle<float> (area.getWidth(), 3.0f).withCentre (area.getCentre()), color::text3.withMultipliedAlpha (faint));
        }
        else
        {
            // As high as it is loud, and as strong as it is likely.
            const auto bar = area.withTop (area.getBottom() - area.getHeight() * juce::jlimit (0.05f, 1.0f, s.velocity));
            const float strong = faint * (0.35f + 0.65f * s.chance);
            const auto tint = isSounding ? accent.interpolatedWith (juce::Colours::white, 0.45f) : accent;
            g.setGradientFill (juce::ColourGradient::vertical (tint.withAlpha (0.95f * strong), bar.getY(), tint.withAlpha ((isSounding ? 0.9f : 0.45f) * strong), area.getBottom()));
            g.fillRoundedRectangle (bar, size::radiusNote);

            g.setColour (juce::Colour (0xff1c1419).withAlpha (0.8f * faint));
            for (int k = 1; k < s.times; ++k) g.fillRect (area.getX() + area.getWidth() * (float) k / (float) s.times - 0.5f, bar.getY(), 1.0f, bar.getHeight());

            if (box.getWidth() >= 14)
            {
                g.setColour (isRepeat ? color::text3 : s.velocity > 0.35f ? color::ink : color::text);
                const auto word = s.kind == Kind::chord ? juce::String ("C") : s.kind == Kind::key ? juce::String (s.key + 1) : juce::String();
                drawText (g, word, TextStyle::smallStrong, box.withTrimmedTop (box.getHeight() - 15), juce::Justification::centred);
                if (s.octave != 0) drawText (g, (s.octave > 0 ? "+" : "") + juce::String (s.octave), TextStyle::tiny, box.withTrimmedTop (box.getHeight() - (word.isEmpty() ? 15 : 27)).withHeight (13), juce::Justification::centred);
            }
        }
        if (isChoosing && ! isRepeat && i == chosen()) drawSolidRing (g, area, size::radiusNote);
    }
}

void ArpSteps::apply (const Steps& changed)
{
    device.setProperty (patternName, toJuce (dsp::arp::printPattern (changed)));
}

void ArpSteps::mouseDown (const juce::MouseEvent& e)
{
    const int step = stepAt (e.getPosition());
    if (step < 0) return;

    if (step == (int) steps.size())
    {
        auto longer = steps;
        longer.push_back ({});
        return apply (longer);
    }

    const bool wasChosen = step == chosen();
    current = step;
    repaint();
    if (e.mods.isPopupMenu()) return showMenu (step);
    pressed = step;
    isFirstClick = isChoosing && ! wasChosen;
    startVelocity = steps[(std::size_t) step].velocity;
}

void ArpSteps::mouseDrag (const juce::MouseEvent& e)
{
    if (! pressed || *pressed >= (int) steps.size()) return;
    auto changed = steps;
    auto& s = changed[(std::size_t) *pressed];
    if (s.kind == Kind::rest || s.kind == Kind::tie) return;

    if (! device.isChanging())
    {
        if (! isRealDrag (e)) return;
        device.begin ("Step velocity");
    }

    s.velocity = juce::jlimit (0.05f, 1.27f, startVelocity - (float) e.getDistanceFromDragStartY() / (float) getHeight());
    device.changeProperties ({ { deviceRef (device.number), patternName, dsp::arp::printPattern (changed) } });
}

void ArpSteps::mouseUp (const juce::MouseEvent& e)
{
    const auto step = std::exchange (pressed, std::nullopt);
    if (! step || *step >= (int) steps.size()) return;
    if (device.isChanging()) return device.end (true);
    if (isRealDrag (e) || isFirstClick) return;

    auto changed = steps;
    auto& s = changed[(std::size_t) *step];
    s.kind = s.kind == Kind::rest ? Kind::next : Kind::rest;
    apply (changed);
}

void ArpSteps::showMenu (int index)
{
    const auto& now = steps[(std::size_t) index];
    juce::PopupMenu menu, keys, octaves, times, chances;

    const auto item = [&] (juce::PopupMenu& to, const juce::String& name, auto&& change)
    {
        auto changed = steps;
        change (changed[(std::size_t) index]);
        to.addItem (name, true, changed == steps, [safe = SafePointer (this), changed] { if (safe != nullptr) safe->apply (changed); });
    };

    item (menu, "Next note", [] (Step& s) { s.kind = Kind::next; });
    item (menu, "Whole chord", [] (Step& s) { s.kind = Kind::chord; });
    for (int key = 0; key < 8; ++key)
        item (keys, key == 0 ? juce::String ("1, the lowest") : juce::String (key + 1), [key] (Step& s) { s.kind = Kind::key; s.key = key; });
    menu.addSubMenu ("One key", keys);
    item (menu, "Hold the note before", [] (Step& s) { s.kind = Kind::tie; });
    item (menu, "Rest", [] (Step& s) { s.kind = Kind::rest; });

    menu.addSeparator();
    const bool isPlayed = now.kind != Kind::rest && now.kind != Kind::tie;
    for (int octave = 2; octave >= -2; --octave) item (octaves, (octave > 0 ? "+" : "") + juce::String (octave), [octave] (Step& s) { s.octave = octave; });
    for (int n : { 1, 2, 3, 4, 6, 8 })           item (times, n == 1 ? juce::String ("Once") : juce::String (n) + " times", [n] (Step& s) { s.times = n; });
    for (int percent : { 100, 75, 50, 25 })      item (chances, juce::String (percent) + " %", [percent] (Step& s) { s.chance = (float) percent * 0.01f; });
    menu.addSubMenu ("Octave", octaves, isPlayed);
    menu.addSubMenu ("Strike", times, isPlayed);
    menu.addSubMenu ("Chance", chances, isPlayed);

    menu.addSeparator();
    auto shorter = steps, twice = steps;
    shorter.erase (shorter.begin() + index);
    twice.insert (twice.end(), steps.begin(), steps.end());
    menu.addItem ("Remove step", steps.size() > 1, false, [safe = SafePointer (this), shorter] { if (safe != nullptr) safe->apply (shorter); });
    menu.addItem ("Double the pattern", twice.size() <= (std::size_t) dsp::arp::Pattern::maxSteps, false, [safe = SafePointer (this), twice] { if (safe != nullptr) safe->apply (twice); });
    menu.addItem ("Clear", [safe = SafePointer (this)] { if (safe != nullptr) safe->apply ({}); });
    menu.showMenuAsync (menuAtPointer().withMinimumWidth (170).withStandardItemHeight (24));
}

Hint ArpSteps::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    const int step = pressed ? *pressed : stepAt (p);
    if (step < 0) return { "Steps of the pattern", {} };
    if (step >= (int) steps.size()) return { "Add a step", {} };
    return { "Step " + juce::String (step + 1) + ", " + describe (steps[(std::size_t) step]), { { "Click", "Play or rest" }, { "Drag", "Velocity" }, { "Right click", "Note, octave, strikes" } } };
}
}
