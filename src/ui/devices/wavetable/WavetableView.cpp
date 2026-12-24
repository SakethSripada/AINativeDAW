#include "WavetableView.h"
#include "dsp/devices/wavetable/Parameters.h"

namespace daw::ui
{
WavetableView::WavetableView (std::unique_ptr<ShownDevice> d)
    : SynthView (std::move (d), dsp::wavetable::parameterTable(), 440),
      oscillators { { "Oscillators", { { Icon::none, "Osc 1", "Oscillator 1", {} }, { Icon::none, "Osc 2", "Oscillator 2", {} }, { Icon::none, "Sub and noise", "Sub and noise", {} } } }, {} }
{
    for (int i : { 1, 2 }) oscillators.pages.push_back (std::make_unique<OscillatorPage> (device, i));
    oscillators.pages.push_back (std::make_unique<SubAndNoisePage> (device));
    add (oscillators);
    attachKnobs();
}

void WavetableView::refresh()
{
    SynthView::refresh();
    oscillators.refresh();
}

void WavetableView::resized()
{
    SynthView::resized();
    oscillators.setBounds (ownArea());
}
}
