#include "SynthView.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
namespace polysynth = dsp::polysynth;
namespace source = dsp::polysynth::source;

void SynthView::Stack::show (int page)
{
    tabs.setSelected (page);
    for (std::size_t i = 0; i < pages.size(); ++i) pages[i]->setVisible ((int) i == page);
}

void SynthView::Stack::refresh()
{
    for (auto& p : pages) if (p->isVisible()) p->refresh();
}

void SynthView::Stack::setBounds (juce::Rectangle<int> area)
{
    tabs.setBounds (area.removeFromTop (size::controlHeight).withWidth (tabs.idealWidth()));
    area.removeFromTop (6);
    for (auto& p : pages) p->setBounds (area);
}

SynthView::SynthView (std::unique_ptr<ShownDevice> d, const polysynth::ParameterTable& table, int width)
    : DeviceView (std::move (d)), modulation (device, table), ownWidth (width),
      filters { { "Filters", { { Icon::none, "Filter 1", "Filter 1", {} }, { Icon::none, "Filter 2", "Filter 2", {} }, { Icon::none, "Voice", "Voices, glide and level", {} } } }, {} }
{
    for (int i : { 1, 2 }) filters.pages.push_back (std::make_unique<SynthFilterPage> (device, i));
    filters.pages.push_back (std::make_unique<VoicePage> (device));
    add (filters);

    for (int i = 1; i <= polysynth::numEnvelopes; ++i) sourcePages.push_back (std::make_unique<SynthEnvelopePage> (device, i));
    for (int i = 1; i <= polysynth::numLfos; ++i) sourcePages.push_back (std::make_unique<SynthLfoPage> (device, i));
    sourcePages.push_back (std::make_unique<MacroPage> (device));
    for (auto& p : sourcePages) addChildComponent (*p);
    addChildComponent (list);

    for (int s = source::envelope; s < source::count; ++s)
    {
        const auto name = s < source::lfo      ? "Env " + juce::String (s - source::envelope + 1)
                          : s < source::macro    ? "LFO " + juce::String (s - source::lfo + 1)
                          : s < source::velocity ? "M" + juce::String (s - source::macro + 1) : s == source::releaseVelocity ? juce::String ("Release") : s == source::wheel ? juce::String ("Wheel") : modulation.nameOfSource (s);
        chips.push_back (std::make_unique<SourceChip> (s, name, ModulationMap::colorOf (s)));
        auto& c = *chips.back();
        addAndMakeVisible (c);
        c.onChoose = [this, s] { showSource (s, pageOf (s) < 0); };
        c.onDrag = [this, s] (juce::Point<int> p) { dragSource (s, p); };
        c.onDrop = [this] { dropSource(); };
    }

    addAndMakeVisible (listButton);
    listButton.setToggleable (true);
    listButton.onClick = [this] { showSource (shownSource, ! isListShown); };

    showSource (shownSource, false);
}

void SynthView::attachKnobs()
{
    collectKnobs (*this);
    for (auto* k : knobs) modulation.attach (*k);
}

juce::Rectangle<int> SynthView::ownArea() const
{
    return getLocalBounds().reduced (margin).withHeight (DeviceView::height - 2 * margin).withWidth (ownWidth);
}

SynthView::~SynthView() = default;

void SynthView::add (Stack& stack)
{
    addAndMakeVisible (stack.tabs);
    for (auto& p : stack.pages) addChildComponent (*p);
    stack.tabs.onChange = [&stack] (int page) { stack.show (page); };
    stack.show (0);
}

void SynthView::collectKnobs (juce::Component& parent)
{
    for (auto* c : parent.getChildren())
    {
        if (auto* knob = dynamic_cast<ParameterKnob*> (c)) knobs.push_back (knob);
        else                                               collectKnobs (*c);
    }
}

SourceChip* SynthView::chip (int s) const
{
    for (auto& c : chips) if (c->id == s) return c.get();
    return nullptr;
}

/** Velocity, note and random have nothing to set. */
int SynthView::pageOf (int s) const
{
    return s < source::macro ? s - source::envelope : s < source::velocity ? polysynth::numEnvelopes + polysynth::numLfos : -1;
}

void SynthView::showSource (int s, bool asList)
{
    shownSource = s;
    isListShown = asList;
    for (std::size_t i = 0; i < sourcePages.size(); ++i) sourcePages[i]->setVisible (! asList && (int) i == pageOf (s));
    list.setVisible (asList || pageOf (s) < 0);
    listButton.setToggleState (list.isVisible(), juce::dontSendNotification);
    for (auto& c : chips) c->setChosen (! list.isVisible() && c->id == s);
}

void SynthView::refresh()
{
    DeviceView::refresh();
    modulation.update();
    filters.refresh();
    for (auto& p : sourcePages) if (p->isVisible()) p->refresh();
    if (list.isVisible()) list.refresh();

    for (auto* k : knobs) if (k->isShowing()) modulation.show (*k);
    for (auto& c : chips)
        c->setCount ((int) std::count_if (modulation.list().begin(), modulation.list().end(), [&] (auto& m) { return m.connection.source == c->id; }));
}

void SynthView::resized()
{
    auto area = getLocalBounds().reduced (margin).withHeight (DeviceView::height - 2 * margin);
    area.removeFromLeft (ownWidth + columnGap);
    filters.setBounds (area.removeFromLeft (240));
    area.removeFromLeft (columnGap);

    const auto placeChips = [&] (int first, int last, juce::Rectangle<int> row)
    {
        // Long names get more room, and all the same space around them.
        const auto nameWidth = [&] (int s) { return textWidth (chip (s)->name(), TextStyle::smallStrong); };
        float names = 0;
        for (int s = first; s < last; ++s) names += nameWidth (s);
        const float space = ((float) row.getWidth() + 1.0f - names) / (float) (last - first);

        for (float x = (float) row.getX(); first < last; ++first)
        {
            const float end = x + nameWidth (first) + space;
            chip (first)->setBounds (juce::roundToInt (x), row.getY(), juce::roundToInt (end) - juce::roundToInt (x) - 1, row.getHeight());
            x = end;
        }
    };
    constexpr int cellHeight = 19;
    sourceArea = area.removeFromTop (3 * cellHeight + 7);
    auto cells = sourceArea.withTrimmedBottom (1).reduced (2);
    placeChips (source::envelope, source::macro, cells.removeFromTop (cellHeight));
    cells.removeFromTop (1);
    auto second = cells.removeFromTop (cellHeight);
    listButton.setBounds (second.removeFromRight (40));
    placeChips (source::macro, source::velocity, second.withTrimmedRight (1));
    placeChips (source::velocity, source::count, cells.withTrimmedTop (1));
    area.removeFromTop (6);
    for (auto& p : sourcePages) p->setBounds (area);
    list.setBounds (area);
}

//==============================================================================
void SynthView::dragSource (int s, juce::Point<int> screenPosition)
{
    const auto at = getLocalPoint (nullptr, screenPosition);
    ParameterKnob* over = nullptr;
    for (auto* c = getComponentAt (at); c != nullptr && c != this; c = c->getParentComponent())
        if (auto* knob = dynamic_cast<ParameterKnob*> (c); knob != nullptr && modulation.targetFor (knob->id) != 0) over = knob;

    connecting = Connecting { s, at, over };
    repaint();
}

void SynthView::dropSource()
{
    const auto was = std::exchange (connecting, std::nullopt);
    repaint();
    if (was && was->over != nullptr) modulation.connect (was->source, modulation.targetFor (was->over->id));
}

void SynthView::paint (juce::Graphics& g)
{
    DeviceView::paint (g);
    drawSunk (g, sourceArea.toFloat(), size::radiusControl);
}

/** While a source is dragged, every knob that can take it has an outline. */
void SynthView::paintOverChildren (juce::Graphics& g)
{
    if (! connecting) return;
    const auto tint = ModulationMap::colorOf (connecting->source);

    for (auto* k : knobs)
        if (k->isShowing() && modulation.targetFor (k->id) != 0)
        {
            const auto box = getLocalArea (k, k->getLocalBounds()).toFloat().reduced (1.0f);
            drawSolidRing (g, box, size::radiusControl, k == connecting->over ? tint : tint.withAlpha (0.35f));
        }

    const auto name = modulation.nameOfSource (connecting->source);
    const auto label = juce::Rectangle<int> (juce::roundToInt (textWidth (name, TextStyle::small)) + 12, 18).withPosition (connecting->at.translated (10, 10)).constrainedWithin (getLocalBounds());
    drawRaised (g, label.toFloat(), shade::of (tint), size::radiusItem);
    g.setColour (color::ink);
    drawText (g, name, TextStyle::small, label, juce::Justification::centred);
}
}
