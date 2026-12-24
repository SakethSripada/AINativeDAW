#include "ArpSteps.h"
#include "ui/support/CanvasDrag.h"
#include "ui/theme/Surface.h"
#include "ui/theme/Text.h"

namespace daw::ui
{
using dsp::arp::Step;
using Kind = Step::Kind;

namespace
{
constexpr const char* patternName = "pattern";
constexpr int widestStep = 44;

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

juce::Rectangle<int> ArpSteps::cell (int step) const
{
    const int width = juce::jmin (widestStep, getWidth() / juce::jmax (1, numCells()));
    return { step * width, 0, width - 2, getHeight() };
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
    g.fillAll (colour::panel);

    for (int i = 0; i < numCells(); ++i)
    {
        const auto box = cell (i);

        if (i == (int) steps.size())
        {
            if (hovered == i) fillRounded (g, box.toFloat(), colour::control, size::radiusItem);
            g.setColour (hovered == i ? colour::text : colour::emptyMark);
            drawText (g, "+", TextStyle::strong, box, juce::Justification::centred);
            continue;
        }

        const auto& s = steps[(std::size_t) i];
        const bool isPlayed = s.kind != Kind::rest && s.kind != Kind::tie;
        const float chance = 0.35f + 0.65f * s.chance;
        drawStep (g, box.toFloat(), { .colour = device.colour().interpolatedWith (colour::panel, 1.0f - chance), .velocity = isPlayed ? juce::jlimit (1, 127, juce::roundToInt (s.velocity * 100.0f)) : 0,
                                      .repeats = s.times, .isEvenBeat = i / 4 % 2 == 0, .isHovered = hovered == i });

        if (s.kind == Kind::tie) drawPill (g, juce::Rectangle<float> ((float) box.getWidth() + 2.0f, 4.0f).withCentre (box.toFloat().getCentre().translated (-3.0f, 0.0f)), device.colour().interpolatedWith (colour::panel, 0.3f));
        if (playing == i + 1)    drawSolidRing (g, box.toFloat(), size::radiusItem);

        if (box.getWidth() < 14) continue;
        g.setColour (colour::ink);
        auto label = box.reduced (1, 3);
        if (s.octave != 0 && isPlayed) drawText (g, (s.octave > 0 ? "+" : "") + juce::String (s.octave), TextStyle::tight, label.removeFromBottom (24).removeFromTop (12), juce::Justification::centred);
        if (s.kind == Kind::chord) drawText (g, "C", TextStyle::smallStrong, box.withTrimmedTop (box.getHeight() - 16), juce::Justification::centred);
        if (s.kind == Kind::key)   drawText (g, juce::String (s.key + 1), TextStyle::smallStrong, box.withTrimmedTop (box.getHeight() - 16), juce::Justification::centred);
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

    if (e.mods.isPopupMenu()) return showMenu (step);
    pressed = step;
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
    if (isRealDrag (e)) return;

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
    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withMinimumWidth (170).withStandardItemHeight (24));
}

Hint ArpSteps::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    const int step = pressed ? *pressed : stepAt (p);
    if (step < 0) return { "Steps of the pattern", {} };
    if (step >= (int) steps.size()) return { "Add a step", {} };
    return { "Step " + juce::String (step + 1) + ", " + describe (steps[(std::size_t) step]), { { "Click", "Play or rest" }, { "Drag", "Velocity" }, { "Right click", "Note, octave, strikes" } } };
}
}
