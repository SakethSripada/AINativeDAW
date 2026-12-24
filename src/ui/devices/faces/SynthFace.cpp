#include "SynthFace.h"

namespace daw::ui
{
namespace source = dsp::polysynth::source;

std::vector<Segmented::Option> SynthFace::optionsFor (std::vector<Part> own, Part movers)
{
    own.push_back ({ "Filters", "Filters, voices, glide and macros" });
    own.push_back (movers);
    own.push_back ({ "LFOs", "Slow movements" });
    own.push_back ({ "Connections", "What moves what" });

    std::vector<Segmented::Option> options;
    for (auto& p : own) options.push_back ({ Icon::none, p.name, p.help, {} });
    return options;
}

SynthFace::SynthFace (std::unique_ptr<ShownDevice> d, const dsp::polysynth::ParameterTable& table, std::vector<Part> own, Part movers)
    : DeviceFace (std::move (d)), modulation (device, table), numOwn ((int) own.size()), tabs ("Part of the settings", optionsFor (own, movers)), parts (own.size() + numShared)
{
    addAndMakeVisible (tabs);
    addAndMakeVisible (sources);
    tabs.onChange = [this] (int) { resized(); refresh(); };

    // A click on a source shows its settings, or its connections if it has none.
    sources.onChoose = [this] (int s)
    {
        showPart (numOwn + (s < source::lfo ? envelopes : s < source::macro ? lfos : s < source::velocity ? filters : connections));
        if (page() == Page::simple && onPage != nullptr) onPage (Page::full);
    };
}

void SynthFace::showPart (int part)
{
    tabs.setSelected (part);
    resized();
}

void SynthFace::attachKnobs (juce::Component& parent)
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

SynthFace::Pages SynthFace::makeShared (Shared part)
{
    namespace p = dsp::polysynth;
    Pages pages;
    switch (part)
    {
        case filters:
            for (int i = 1; i <= p::numFilters; ++i) pages.push_back (std::make_unique<SynthFilterPage> (device, i));
            pages.push_back (std::make_unique<VoicePage> (device));
            pages.push_back (std::make_unique<MacroPage> (device));
            break;
        case envelopes:     for (int i = 1; i <= p::numEnvelopes; ++i) pages.push_back (std::make_unique<SynthEnvelopePage> (device, i)); break;
        case lfos:          for (int i = 1; i <= p::numLfos; ++i) pages.push_back (std::make_unique<SynthLfoPage> (device, i)); break;
        case connections:   pages.push_back (std::make_unique<ConnectionsPage> (device, modulation)); break;
        case numShared:     break;
    }
    return pages;
}

void SynthFace::layOutParts()
{
    putComponent (tabs, { 12, 46, tabs.idealWidth(), 24 });
    putComponent (sources, { 24 + tabs.idealWidth(), 46, partWidth - 12 - tabs.idealWidth(), SourceStrip::smallHeight });

    const int part = tabs.getSelected();
    const bool isOwn = part < numOwn;
    auto& pages = parts[(std::size_t) part];
    if (pages.empty())
    {
        pages = isOwn ? makePart (part) : makeShared ((Shared) (part - numOwn));
        for (auto& p : pages) attachKnobs (*p);
    }

    if (isOwn) layOutPart (part, pages);
    else       layOutShared ((Shared) (part - numOwn), pages);
}

void SynthFace::putPage (ControlGroup& page, juce::Rectangle<int> group, const char* title)
{
    putGroup (group, title);
    putComponent (page, group.withTrimmedTop (24).reduced (10, 0).withTrimmedBottom (6));
}

void SynthFace::putGrid (Pages& pages, int columns, const char* const* titles)
{
    constexpr int gap = 10;
    const int rows = ((int) pages.size() + columns - 1) / columns;
    const auto at = [] (int length, int count, int n) { return n * (length + gap) / count; };       // from the start, so that nothing is left over
    for (int i = 0; i < (int) pages.size(); ++i)
    {
        const int column = i % columns, row = i / columns;
        const auto cell = juce::Rectangle<int>::leftTopRightBottom (at (partWidth, columns, column), at (partHeight, rows, row), at (partWidth, columns, column + 1) - gap, at (partHeight, rows, row + 1) - gap);
        putPage (*pages[(std::size_t) i], cell.translated (edge, partTop), titles[i]);
    }
}

void SynthFace::layOutShared (Shared part, Pages& pages)
{
    static constexpr std::array envelopeTitles { "Envelope 1", "Envelope 2", "Envelope 3", "Envelope 4" };
    static constexpr std::array lfoTitles { "LFO 1", "LFO 2", "LFO 3", "LFO 4", "LFO 5", "LFO 6" };
    if (part == envelopes)       putGrid (pages, 2, envelopeTitles.data());
    else if (part == lfos)       putGrid (pages, 3, lfoTitles.data());
    else if (part == connections) putComponent (*pages.front(), { edge, partTop, partWidth, partHeight });
    else
    {
        putPage (*pages[0], { 12, partTop, 279, partHeight }, "Filter 1");
        putPage (*pages[1], { 301, partTop, 279, partHeight }, "Filter 2");
        putPage (*pages[2], { 590, partTop, 278, 252 }, "Voices and glide");
        putPage (*pages[3], { 590, 340, 278, 186 }, "Macros");
    }
}

void SynthFace::refresh()
{
    const bool isConnectedAnew = modulation.update();
    if (device.read (lastValues) || isConnectedAnew)
        if (onModulation != nullptr) onModulation();

    DeviceFace::refresh();
    sources.refresh();
    for (auto& pages : parts) for (auto& p : pages) if (p->isVisible()) p->refresh();
    for (auto* k : knobs) if (k->isShowing()) modulation.show (*k);
}
}
