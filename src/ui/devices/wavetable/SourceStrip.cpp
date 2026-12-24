#include "SourceStrip.h"
#include "ui/theme/Surface.h"
#include "ui/theme/Text.h"

namespace daw::ui
{
namespace source = dsp::polysynth::source;

namespace
{
juce::String shortName (const ModulationMap& map, int s)
{
    if (s < source::lfo)              return "Env " + juce::String (s - source::envelope + 1);
    if (s < source::macro)            return "LFO " + juce::String (s - source::lfo + 1);
    if (s < source::velocity)         return "M" + juce::String (s - source::macro + 1);
    if (s == source::wheel)           return "Wheel";
    if (s == source::releaseVelocity) return "Release";
    return map.nameOfSource (s);
}

std::vector<int> between (int from, int to)
{
    std::vector<int> all;
    for (int s = from; s < to; ++s) all.push_back (s);
    return all;
}
}

SourceStrip::SourceStrip (ModulationMap& m, juce::Component& p) : map (m), page (p)
{
    for (int s = source::envelope; s < source::count; ++s)
    {
        chips.push_back (std::make_unique<SourceChip> (s, shortName (map, s), ModulationMap::colorOf (s)));
        auto& c = *chips.back();
        addAndMakeVisible (c);
        c.onChoose = [this, s] { if (onChoose != nullptr) onChoose (s); };
        c.onDrag = [this, s] (juce::Point<int> at) { drag (s, at); };
        c.onDrop = [this] { drop(); };
    }
}

SourceChip& SourceStrip::chip (int s) const         { return *chips[(std::size_t) (s - source::envelope)]; }

void SourceStrip::refresh()
{
    for (auto& c : chips) c->setCount ((int) std::ranges::count_if (map.list(), [&] (auto& used) { return used.connection.source == c->id; }));
}

/** Long names get more room, and all the same space around them. */
void SourceStrip::placeRow (juce::Rectangle<int> row, const std::vector<int>& sources)
{
    const auto widthOf = [this] (int s) { return textWidth (chip (s).name(), TextStyle::smallStrong); };
    float names = 0.0f;
    for (int s : sources) names += widthOf (s);
    const float space = ((float) row.getWidth() + 1.0f - names) / (float) sources.size();

    float x = (float) row.getX();
    for (int s : sources)
    {
        const float end = x + widthOf (s) + space;
        chip (s).setBounds (juce::roundToInt (x), row.getY(), juce::roundToInt (end) - juce::roundToInt (x) - 1, row.getHeight());
        x = end;
    }
}

void SourceStrip::resized()
{
    auto cells = getLocalBounds().withTrimmedBottom (1).reduced (2);
    const bool hasAll = getHeight() >= fullHeight;
    for (auto& c : chips) c->setVisible (hasAll || c->id < source::macro);

    auto first = between (source::envelope, source::macro);
    if (! hasAll) return placeRow (cells, first);

    for (int s : between (source::velocity, source::pressure)) first.push_back (s);
    auto second = between (source::macro, source::velocity);
    for (int s : between (source::pressure, source::count)) second.push_back (s);
    placeRow (cells.removeFromTop ((cells.getHeight() - 1) / 2), first);
    placeRow (cells.withTrimmedTop (1), second);
}

void SourceStrip::paint (juce::Graphics& g)         { drawSunk (g, getLocalBounds().toFloat(), size::radiusControl); }

//==============================================================================
void SourceStrip::drag (int s, juce::Point<int> screenPosition)
{
    const auto at = page.getLocalPoint (nullptr, screenPosition);
    ParameterKnob* over = nullptr;
    for (auto* c = page.getComponentAt (at); c != nullptr && c != &page; c = c->getParentComponent())
        if (auto* knob = dynamic_cast<ParameterKnob*> (c); knob != nullptr && map.targetFor (knob->id) != 0) over = knob;

    dragged = Dragged { s, at, over };
    page.repaint();
}

void SourceStrip::drop()
{
    const auto was = std::exchange (dragged, std::nullopt);
    page.repaint();
    if (was && was->over != nullptr) map.connect (was->source, map.targetFor (was->over->id));
}

bool SourceStrip::cancelDrag()
{
    if (! dragged) return false;
    chip (dragged->source).cancelDrag();
    dragged.reset();
    page.repaint();
    return true;
}

void SourceStrip::outline (juce::Graphics& g, const juce::Component& parent) const
{
    const auto tint = ModulationMap::colorOf (dragged->source);
    for (auto* child : parent.getChildren())
    {
        if (! child->isVisible()) continue;
        if (const auto* knob = dynamic_cast<const ParameterKnob*> (child))
        {
            if (map.targetFor (knob->id) != 0)
                drawSolidRing (g, page.getLocalArea (knob, knob->getLocalBounds()).toFloat().reduced (1.0f), size::radiusControl, knob == dragged->over.getComponent() ? tint : tint.withAlpha (0.35f));
        }
        else outline (g, *child);
    }
}

void SourceStrip::paintOver (juce::Graphics& g) const
{
    if (! dragged) return;
    outline (g, page);

    const auto name = map.nameOfSource (dragged->source);
    const auto label = juce::Rectangle<int> (juce::roundToInt (textWidth (name, TextStyle::small)) + 12, 18).withPosition (dragged->at.translated (10, 10)).constrainedWithin (page.getLocalBounds());
    drawRaised (g, label.toFloat(), shade::of (ModulationMap::colorOf (dragged->source)), size::radiusItem);
    g.setColour (color::ink);
    drawText (g, name, TextStyle::small, label, juce::Justification::centred);
}
}
