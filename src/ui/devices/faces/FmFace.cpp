#include "FmFace.h"
#include "commands/SynthCommands.h"
#include "dsp/devices/fm/FmAlgorithms.h"

namespace daw::ui
{
namespace fm = dsp::fm;

FmFace::FmFace (std::unique_ptr<ShownDevice> d)
    : SynthFace (std::move (d), fm::parameterTable(),
                 { { "Operators", "Pitch and level of every operator" }, { "Envelopes", "Envelope of every operator" },
                   { "Keys", "How every operator follows the keys" }, { "Matrix", "Who modulates whom" } },
                 { "Modulators", "Four more envelopes that move other settings" })
{
    for (auto* c : std::initializer_list<juce::Component*> { &picture, &ready }) addAndMakeVisible (c);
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

    addKnobs ({ { "brightness", "Brightness" }, { "times", "Times" }, { "unison", "Unison" }, { "unisonDetune", "Detune" }, { "velocity", "Dynamics" } });
    attachKnobs (*this);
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

SynthFace::Pages FmFace::makePart (int part)
{
    Pages pages;
    switch ((Own) part)
    {
        case Own::tones:         pages.push_back (OperatorTable::ofTones (device)); break;
        case Own::envelopes:     pages.push_back (OperatorTable::ofEnvelopes (device)); break;
        case Own::keys:          pages.push_back (OperatorTable::ofKeys (device)); break;
        case Own::matrix:        pages.push_back (std::make_unique<MatrixPage> (device)); break;
    }
    return pages;
}

void FmFace::layOutPart (int, Pages& pages)
{
    putComponent (*pages.front(), { edge, partTop, partWidth, partHeight });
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

    layOutParts();
}

void FmFace::refresh()
{
    SynthFace::refresh();
    if (auto& p = panel (picture.chosen()); p.isVisible()) p.refresh();
    setUsed ("unisonDetune", device.value ("unison") > 1.5f);

    // The menu names the algorithm while the connections are still those of one.
    std::vector<float> now;
    device.read (now);
    const auto same = std::ranges::find_if (fm::algorithms(), [&] (auto& a) { return fm::changesFor (a, now).empty(); });
    ready.setSelected (same != fm::algorithms().end() ? (int) (same - fm::algorithms().begin()) + 1 : 0);
}
}
