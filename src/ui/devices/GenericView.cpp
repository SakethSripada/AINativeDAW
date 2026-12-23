#include "GenericView.h"

namespace daw::ui
{
GenericView::GenericView (std::unique_ptr<ShownDevice> d) : DeviceView (std::move (d))
{
    for (int i = 0; i < device.numParameters(); ++i)
    {
        const auto& info = device.info (i);
        const auto name = std::string (info.name);
        if (info.id == devices::bypassId) continue;                         // the header has it
        if (info.choices.empty()) addSlider (info.id, name.c_str());
        else                      addChoice (info.id, name.c_str());
    }
}

int GenericView::idealWidth() const
{
    const int columns = juce::jmax (1, (getNumChildComponents() + rows - 1) / rows);
    return 2 * margin + columns * columnWidth - 10;
}

void GenericView::resized()
{
    for (int i = 0; i < getNumChildComponents(); ++i)
    {
        const juce::Rectangle<int> cell (margin + i / rows * columnWidth, margin + i % rows * rowHeight, columnWidth - 10, rowHeight - 4);
        getChildComponent (i)->setBounds (cell);
    }
}
}
