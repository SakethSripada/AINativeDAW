#pragma once

#include "AlgorithmDisplay.h"
#include "FmPages.h"
#include "ui/devices/wavetable/SynthView.h"

namespace daw::ui
{
/** The FM synth: how its operators are connected, and the settings of the one that is chosen, beside the
    filters and sources that every synth has. */
class FmView final : public SynthView
{
public:
    explicit FmView (std::unique_ptr<ShownDevice>);

    void refresh() override;
    void resized() override;

    AlgorithmDisplay& algorithm()           { return picture; }
    Segmented& pageTabs()                   { return tabs; }

private:
    AlgorithmDisplay picture;
    Dropdown ready { "Ready algorithms" };
    CommonPage common;
    Segmented tabs;
    std::vector<std::unique_ptr<OperatorPages>> pages;      // one for each operator

    void show();
};
}
