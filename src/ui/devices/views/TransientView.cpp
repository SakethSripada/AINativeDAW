#include "TransientView.h"

namespace daw::ui
{
TransientView::TransientView (std::unique_ptr<ShownDevice> d) : DeviceView (std::move (d))
{
    addAndMakeVisible (waves);
    addKnobs ({ { "attackAmount", "Attack" }, { "sustainAmount", "Sustain" }, { "speed", "Speed" }, { "split", "Split" }, { "mix", "Mix" }, { "output", "Output" } });
    addChoice ("focus", "Shapes");
    addChoice ("lookahead", "Lookahead");
    addSwitch ("softClip", "Soft clip");
}

void TransientView::refresh()
{
    DeviceView::refresh();
    waves.refresh();
    setUsed ("split", device.choice ("focus") != 0);
}

void TransientView::resized()
{
    auto area = getLocalBounds().reduced (margin);
    auto choices = area.removeFromBottom (size::controlHeight);
    area.removeFromBottom (8);
    placeKnobs (area.removeFromBottom (ParameterKnob::cellHeight), { "attackAmount", "sustainAmount", "speed", "split", "mix", "output" });
    area.removeFromBottom (8);
    waves.setBounds (area);

    place ("softClip", choices.removeFromRight (74));
    choices.removeFromRight (10);
    place ("focus", choices.removeFromLeft (160));
    choices.removeFromLeft (10);
    place ("lookahead", choices.removeFromLeft (150));
}
}
