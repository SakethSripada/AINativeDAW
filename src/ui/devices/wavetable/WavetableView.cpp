#include "WavetableView.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
namespace wavetable = dsp::wavetable;
namespace source = dsp::wavetable::source;

void WavetableView::Stack::show (int page)
{
    tabs.setSelected (page);
    for (std::size_t i = 0; i < pages.size(); ++i) pages[i]->setVisible ((int) i == page);
}

void WavetableView::Stack::refresh()
{
    for (auto& p : pages) if (p->isVisible()) p->refresh();
}

void WavetableView::Stack::setBounds (juce::Rectangle<int> area)
{
    tabs.setBounds (area.removeFromTop (size::controlHeight).withWidth (tabs.idealWidth()));
    area.removeFromTop (6);
    for (auto& p : pages) p->setBounds (area);
}

WavetableView::WavetableView (std::unique_ptr<ShownDevice> d)
    : DeviceView (std::move (d)),
      oscillators { { "Oscillators", { { Icon::none, "Osc 1", "Oscillator 1", {} }, { Icon::none, "Osc 2", "Oscillator 2", {} }, { Icon::none, "Osc 3", "Oscillator 3", {} },
                                       { Icon::none, "Sample", "A recorded sound", {} }, { Icon::none, "Grains", "A recorded sound in grains", {} }, { Icon::none, "Sub, noise", "Sub and noise", {} } } }, {} },
      filters { { "Filters", { { Icon::none, "Filter 1", "Filter 1", {} }, { Icon::none, "Filter 2", "Filter 2", {} }, { Icon::none, "Voice", "Voices, glide and level", {} } } }, {} }
{
    for (int i = 1; i <= wavetable::numOscillators; ++i) oscillators.pages.push_back (std::make_unique<OscillatorPage> (device, i));
    for (auto kind : { SoundDisplay::sample, SoundDisplay::grains }) oscillators.pages.push_back (std::make_unique<SoundPage> (device, kind));
    oscillators.pages.push_back (std::make_unique<SubAndNoisePage> (device));
    for (int i : { 1, 2 }) filters.pages.push_back (std::make_unique<SynthFilterPage> (device, i));
    filters.pages.push_back (std::make_unique<VoicePage> (device));
    add (oscillators);
    add (filters);

    for (int i = 1; i <= wavetable::numEnvelopes; ++i) sourcePages.push_back (std::make_unique<SynthEnvelopePage> (device, i));
    for (int i = 1; i <= wavetable::numLfos; ++i) sourcePages.push_back (std::make_unique<SynthLfoPage> (device, i));
    sourcePages.push_back (std::make_unique<MacroPage> (device));
    for (auto& p : sourcePages) addChildComponent (*p);
    addChildComponent (list);

    for (int s = source::envelope; s < source::count; ++s)
    {
        const auto name = s < source::lfo      ? "Env " + juce::String (s - source::envelope + 1)
                          : s < source::macro    ? "LFO " + juce::String (s - source::lfo + 1)
                          : s < source::velocity ? "M" + juce::String (s - source::macro + 1) : s == source::releaseVelocity ? juce::String ("Release") : s == source::wheel ? juce::String ("Wheel") : ModulationMap::nameOfSource (s);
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

    collectKnobs (*this);
    for (auto* k : knobs) modulation.attach (*k);
    showSource (shownSource, false);
}

WavetableView::~WavetableView() = default;

void WavetableView::add (Stack& stack)
{
    addAndMakeVisible (stack.tabs);
    for (auto& p : stack.pages) addChildComponent (*p);
    stack.tabs.onChange = [&stack] (int page) { stack.show (page); };
    stack.show (0);
}

void WavetableView::collectKnobs (juce::Component& parent)
{
    for (auto* c : parent.getChildren())
    {
        if (auto* knob = dynamic_cast<ParameterKnob*> (c)) knobs.push_back (knob);
        else                                               collectKnobs (*c);
    }
}

SourceChip* WavetableView::chip (int s) const
{
    for (auto& c : chips) if (c->id == s) return c.get();
    return nullptr;
}

/** Velocity, note and random have nothing to set. */
int WavetableView::pageOf (int s) const
{
    return s < source::macro ? s - source::envelope : s < source::velocity ? wavetable::numEnvelopes + wavetable::numLfos : -1;
}

void WavetableView::showSource (int s, bool asList)
{
    shownSource = s;
    isListShown = asList;
    for (std::size_t i = 0; i < sourcePages.size(); ++i) sourcePages[i]->setVisible (! asList && (int) i == pageOf (s));
    list.setVisible (asList || pageOf (s) < 0);
    listButton.setToggleState (list.isVisible(), juce::dontSendNotification);
    for (auto& c : chips) c->setChosen (! list.isVisible() && c->id == s);
}

void WavetableView::refresh()
{
    DeviceView::refresh();
    modulation.update();
    oscillators.refresh();
    filters.refresh();
    for (auto& p : sourcePages) if (p->isVisible()) p->refresh();
    if (list.isVisible()) list.refresh();

    for (auto* k : knobs) if (k->isShowing()) modulation.show (*k);
    for (auto& c : chips)
        c->setCount ((int) std::count_if (modulation.list().begin(), modulation.list().end(), [&] (auto& m) { return m.connection.source == c->id; }));
}

void WavetableView::resized()
{
    auto area = getLocalBounds().reduced (margin).withHeight (DeviceView::height - 2 * margin);
    oscillators.setBounds (area.removeFromLeft (440));
    area.removeFromLeft (columnGap);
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
void WavetableView::dragSource (int s, juce::Point<int> screenPosition)
{
    const auto at = getLocalPoint (nullptr, screenPosition);
    ParameterKnob* over = nullptr;
    for (auto* c = getComponentAt (at); c != nullptr && c != this; c = c->getParentComponent())
        if (auto* knob = dynamic_cast<ParameterKnob*> (c); knob != nullptr && ModulationMap::targetFor (knob->id) != 0) over = knob;

    connecting = Connecting { s, at, over };
    repaint();
}

void WavetableView::dropSource()
{
    const auto was = std::exchange (connecting, std::nullopt);
    repaint();
    if (was && was->over != nullptr) modulation.connect (was->source, ModulationMap::targetFor (was->over->id));
}

void WavetableView::paint (juce::Graphics& g)
{
    DeviceView::paint (g);
    drawSunk (g, sourceArea.toFloat(), size::radiusControl);
}

/** While a source is dragged, every knob that can take it has an outline. */
void WavetableView::paintOverChildren (juce::Graphics& g)
{
    if (! connecting) return;
    const auto tint = ModulationMap::colorOf (connecting->source);

    for (auto* k : knobs)
        if (k->isShowing() && ModulationMap::targetFor (k->id) != 0)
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
