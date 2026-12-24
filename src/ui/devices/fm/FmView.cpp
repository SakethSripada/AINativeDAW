#include "FmView.h"
#include "commands/SynthCommands.h"
#include "dsp/devices/fm/FmAlgorithms.h"

namespace daw::ui
{
namespace fm = dsp::fm;

FmView::FmView (std::unique_ptr<ShownDevice> d)
    : SynthView (std::move (d), fm::parameterTable(), 340 + 20 + 420), picture (device), common (device),
      tabs ("Settings of the operator", { { Icon::none, "Tone", "Pitch, level and output", {} }, { Icon::none, "Envelope", "Envelope", {} },
                                          { Icon::none, "Keys", "Velocity and scaling over the keys", {} }, { Icon::none, "Modulated by", "What modulates it, and feedback", {} } })
{
    addAndMakeVisible (picture);
    picture.onChoose = [this] (int) { show(); };

    std::vector<Dropdown::Item> items;
    for (auto& a : fm::algorithms()) items.push_back ({ (int) items.size() + 1, toJuce (a.name) });
    ready.setItems (std::move (items));
    ready.setTextWhenNone ("Ready algorithms");
    ready.onChange = [this] (int id)
    {
        device.workspace.perform<commands::DeviceAlgorithm> ({ { device.number }, std::string (fm::algorithms()[(std::size_t) (id - 1)].name) });
    };
    addAndMakeVisible (ready);
    addAndMakeVisible (common);

    for (int i = 0; i < fm::numOperators; ++i)
    {
        pages.push_back (std::make_unique<OperatorPages> (device, i));
        addChildComponent (*pages.back());
    }

    addAndMakeVisible (tabs);
    tabs.onChange = [this] (int) { show(); };
    show();
    attachKnobs();
}

void FmView::show()
{
    for (int i = 0; i < (int) pages.size(); ++i)
    {
        pages[(std::size_t) i]->setVisible (i == picture.chosen());
        pages[(std::size_t) i]->show ((OperatorPages::Page) tabs.getSelected());
    }
}

void FmView::refresh()
{
    SynthView::refresh();
    picture.refresh();
    common.refresh();
    for (auto& p : pages) if (p->isVisible()) p->refresh();

    // The menu names the algorithm while the connections are still those of one.
    std::vector<float> now;
    device.read (now);
    int selected = 0;
    for (std::size_t a = 0; a < fm::algorithms().size() && selected == 0; ++a)
        if (fm::changesFor (fm::algorithms()[a], now).empty()) selected = (int) a + 1;
    ready.setSelected (selected);
}

void FmView::resized()
{
    SynthView::resized();
    auto area = ownArea();
    auto left = area.removeFromLeft (340);
    area.removeFromLeft (20);

    ready.setBounds (left.removeFromTop (size::controlHeight).withWidth (200));
    left.removeFromTop (6);
    common.setBounds (left.removeFromBottom (ParameterKnob::cellHeight));
    left.removeFromBottom (6);
    picture.setBounds (left);

    tabs.setBounds (area.removeFromTop (size::controlHeight).withWidth (tabs.idealWidth()));
    area.removeFromTop (6);
    for (auto& p : pages) p->setBounds (area);
}
}
