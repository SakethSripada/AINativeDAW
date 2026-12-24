#include "FmFace.h"
#include "commands/SynthCommands.h"
#include "dsp/devices/fm/FmAlgorithms.h"

namespace daw::ui
{
namespace fm = dsp::fm;

FmFace::FmFace (std::unique_ptr<ShownDevice> d)
    : DeviceFace (std::move (d)), modulation (device, fm::parameterTable()),
      tabs ("Part of the settings", { { Icon::none, "Operators", "Pitch and level of every operator", {} }, { Icon::none, "Envelopes", "Envelope of every operator", {} },
                                      { Icon::none, "Keys", "How every operator follows the keys", {} },
                                      { Icon::none, "Matrix", "Who modulates whom", {} }, { Icon::none, "Filters", "Filters, voices, glide and macros", {} },
                                      { Icon::none, "Modulators", "Four more envelopes that move other settings", {} }, { Icon::none, "LFOs", "Slow movements", {} },
                                      { Icon::none, "Connections", "What moves what", {} } })
{
    for (auto* c : std::initializer_list<juce::Component*> { &picture, &ready, &tabs, &sources }) addAndMakeVisible (c);
    picture.onChoose = [this] (int index)
    {
        resized();
        panel (index).refresh();
    };

    std::vector<Dropdown::Item> items;
    for (auto& a : fm::algorithms()) items.push_back ({ (int) items.size() + 1, toJuce (a.name) });
    ready.setItems (std::move (items));
    ready.setTextWhenNone ("Ready algorithms");
    ready.onChange = [this] (int id)
    {
        device.workspace.perform<commands::DeviceAlgorithm> ({ { device.number }, std::string (fm::algorithms()[(std::size_t) (id - 1)].name) });
    };

    // A click on a source shows its settings, or its connections if it has none.
    sources.onChoose = [this] (int source)
    {
        namespace s = dsp::polysynth::source;
        showPart (source < s::lfo ? modulators : source < s::macro ? lfos : source < s::velocity ? filters : connections);
        if (page() == Page::simple && onPage != nullptr) onPage (Page::full);
    };

    tabs.onChange = [this] (int) { resized(); refresh(); };
    addKnobs ({ { "brightness", "Brightness" }, { "times", "Times" }, { "unison", "Unison" }, { "unisonDetune", "Detune" }, { "velocity", "Dynamics" } });
    attachKnobs (*this);
}

void FmFace::showPart (int part)
{
    tabs.setSelected (part);
    resized();
}

/** Lets the synth's own sources move the knobs of a page. */
void FmFace::attachKnobs (juce::Component& parent)
{
    for (auto* child : parent.getChildren())
    {
        if (auto* k = dynamic_cast<ParameterKnob*> (child))
        {
            modulation.attach (*k);
            knobs.push_back (k);
        }
        else attachKnobs (*child);
    }
}

OperatorPanel& FmFace::panel (int index)
{
    auto& p = panels[(std::size_t) index];
    if (p == nullptr)
    {
        p = std::make_unique<OperatorPanel> (device, index);
        attachKnobs (*p);
    }
    return *p;
}

void FmFace::makePart (Part part)
{
    auto& pages = parts[(std::size_t) part];
    if (! pages.empty()) return;

    switch (part)
    {
        case tones:         pages.push_back (OperatorTable::ofTones (device)); break;
        case envelopes:     pages.push_back (OperatorTable::ofEnvelopes (device)); break;
        case keys:          pages.push_back (OperatorTable::ofKeys (device)); break;
        case matrix:        pages.push_back (std::make_unique<MatrixPage> (device)); break;
        case filters:
            for (int i = 1; i <= dsp::polysynth::numFilters; ++i) pages.push_back (std::make_unique<SynthFilterPage> (device, i));
            pages.push_back (std::make_unique<VoicePage> (device, false));
            pages.push_back (std::make_unique<MacroPage> (device));
            break;
        case modulators:    for (int i = 1; i <= dsp::polysynth::numEnvelopes; ++i) pages.push_back (std::make_unique<SynthEnvelopePage> (device, i)); break;
        case lfos:          for (int i = 1; i <= dsp::polysynth::numLfos; ++i) pages.push_back (std::make_unique<SynthLfoPage> (device, i)); break;
        case connections:   pages.push_back (std::make_unique<ConnectionsPage> (device, modulation)); break;
        case count:         break;
    }

    for (auto& p : pages) attachKnobs (*p);
}

void FmFace::layOut (Page page, juce::Point<int> size)
{
    if (page == Page::docked)
    {
        const int extra = size.y - 300;
        picture.setTop (30.0f);
        putComponent (picture, { 8, 38, 340, 164 + extra });
        putComponent (ready, { 14, 44, 150, 24 });
        ready.toFront (false);
        putKnobs ({ 8, 266 + extra, 340, 0 }, Knob::Size::medium, { "brightness", "times", "unison", "unisonDetune", "velocity" });
        putComponent (panel (picture.chosen()), { 360, 40, size.x - 368, size.y - 48 });
        return;
    }

    if (page == Page::simple)
    {
        picture.setTop (34.0f);
        putComponent (picture, { 12, 48, 500, 310 });
        putComponent (sources, { 12, 366, 500, SourceStrip::fullHeight });
        putComponent (ready, { 20, 56, 170, 24 });
        ready.toFront (false);
        putGroup ({ 12, 430, 500, 94 }, "All operators");
        putKnobs ({ 108, 492, 400, 0 }, Knob::Size::medium, { "brightness", "times", "unison", "unisonDetune", "velocity" });
        putGroup ({ 522, 48, 346, 476 }, "");
        putComponent (panel (picture.chosen()), { 534, 56, 322, 460 });
        return;
    }

    putComponent (tabs, { 12, 46, tabs.idealWidth(), 24 });
    putComponent (sources, { 24 + tabs.idealWidth(), 46, 844 - tabs.idealWidth(), SourceStrip::smallHeight });
    const auto part = (Part) tabs.getSelected();
    makePart (part);
    layOutPart (part);
}

void FmFace::layOutPart (Part part)
{
    auto& pages = parts[(std::size_t) part];
    const juce::Rectangle<int> area (12, 78, 856, 448);

    const auto grid = [&] (int columns, auto&& titleOf)
    {
        constexpr int gap = 10;
        const int rows = ((int) pages.size() + columns - 1) / columns;
        for (int i = 0; i < (int) pages.size(); ++i)
        {
            const auto at = [] (int length, int count, int n) { return n * (length + gap) / count; };       // from the start, so that nothing is left over
            const int column = i % columns, row = i / columns;
            const auto cell = juce::Rectangle<int>::leftTopRightBottom (at (area.getWidth(), columns, column), at (area.getHeight(), rows, row), at (area.getWidth(), columns, column + 1) - gap, at (area.getHeight(), rows, row + 1) - gap) + area.getPosition();
            putGroup (cell, titleOf (i));
            putComponent (*pages[(std::size_t) i], cell.withTrimmedTop (24).reduced (10, 0).withTrimmedBottom (6));
        }
    };

    static constexpr std::array envelopeTitles { "Envelope 1", "Envelope 2", "Envelope 3", "Envelope 4" };
    static constexpr std::array lfoTitles { "LFO 1", "LFO 2", "LFO 3", "LFO 4", "LFO 5", "LFO 6" };
    if (part == filters)
    {
        struct Place { const char* title; juce::Rectangle<int> area; };
        const std::array<Place, 4> places { { { "Filter 1", { 12, 78, 279, 448 } }, { "Filter 2", { 301, 78, 279, 448 } }, { "Voices and glide", { 590, 78, 278, 252 } }, { "Macros", { 590, 340, 278, 186 } } } };
        for (std::size_t i = 0; i < places.size(); ++i)
        {
            putGroup (places[i].area, places[i].title);
            putComponent (*pages[i], places[i].area.withTrimmedTop (24).reduced (10, 0).withTrimmedBottom (4));
        }
    }
    else if (part == modulators)    grid (2, [] (int i) { return envelopeTitles[(std::size_t) i]; });
    else if (part == lfos)          grid (3, [] (int i) { return lfoTitles[(std::size_t) i]; });
    else                            putComponent (*pages.front(), area);
}

void FmFace::refresh()
{
    DeviceFace::refresh();
    modulation.update();
    sources.refresh();
    if (auto& p = panel (picture.chosen()); p.isVisible()) p.refresh();
    for (auto& pages : parts) for (auto& p : pages) if (p->isVisible()) p->refresh();
    for (auto* k : knobs) if (k->isShowing()) modulation.show (*k);
    setUsed ("unisonDetune", device.value ("unison") > 1.5f);

    // The menu names the algorithm while the connections are still those of one.
    std::vector<float> now;
    device.read (now);
    const auto same = std::ranges::find_if (fm::algorithms(), [&] (auto& a) { return fm::changesFor (a, now).empty(); });
    ready.setSelected (same != fm::algorithms().end() ? (int) (same - fm::algorithms().begin()) + 1 : 0);
}
}
