#pragma once

#include "UiFixture.h"
#include "ui/browser/PresetPicker.h"
#include "ui/devices/DevicesView.h"

namespace daw::test
{
/** Pictures of what a sound is made of: macros, what moves it, and choosing another. */
struct SoundShots
{
    using Save = std::function<void (juce::Component&, const juce::String& name, float scale)>;

    static void saveAll (const Save& save)
    {
        UiFixture ui { R"(a = track.add('Growl')
d = device.add(a, 'wavetable', preset='Talking Growl')
l = mod.add(a, 'lfo', name='Wobble')
mod.route(l, d.filter1.cutoff, 30%)
s = mod.add(a, 'steps', name='Accents')
mod.route(s, d.osc1.pan, 20%)
e = mod.add(a, 'envelope', name='Pluck')
f = device.add(a, 'filter')
mod.route(l, f.cutoff, 40%)
mod.route(e, f.resonance, 25%)
automation.set(f.mix, '1=20% 5=100%')
b = track.add('Bass')
device.add(b, 'bass808', preset='Warehouse Rumble')
n = track.add('Arp')
sound.use('Neon Runner', on=n)
v = track.add('Voice')
device.add(v, 'tune')
device.add(v, 'harmony')
device.add(v, 'vocoder'))" };
        if (! ui.problem.empty()) { std::cerr << ui.problem << "\n"; return; }

        auto& view = *ui.view;
        view.setVisible (true);
        view.setSize (1600, 900);
        view.state().selectTrack (1);
        view.editors().show (ui::Editor::devices);
        auto& devices = *UiFixture::find<ui::DevicesView> (view);
        auto& pane = devices.modulation();
        const auto both = [&] (juce::Component& c, const juce::String& name) { save (c, name, 1.0f); save (c, name + "-200", 2.0f); };
        const auto frame = [&] { pane.refresh(); for (auto& d : view.state().scene.devicesOn (1)) if (auto* p = devices.panel (d.number)) p->refresh(); };

        frame();
        both (devices, "sound");

        const auto modulators = ui::modulatorsOn (view.state(), 1);
        for (auto* m : modulators)
        {
            if (m->type() == modulation::Type::macro && m != modulators.front()) continue;
            pane.choose (Project::numberOf (m->state));
            frame();
            both (*pane.chosen(), "modulator-" + juce::String (m->getName()).toLowerCase());
        }

        view.setSize (1100, 700);
        frame();
        both (devices, "sound-narrow");
        view.setSize (1600, 900);
        pane.choose (0);

        // A source on its way to a knob.
        auto& chip = *pane.sound().chip (Project::numberOf (modulators.back()->state));
        const auto targets = ui::targetsIn (devices);
        const auto target = std::ranges::find_if (targets, [] (auto& t) { return t.key.property == "resonance" && t.key.ref == ui::deviceRef (2); });
        const auto to = target != targets.end() ? chip.getLocalPoint (&devices, target->area.getCentre()) : juce::Point<int> (500, 0);
        UiFixture::drag (chip, { 5, 5 }, to, juce::ModifierKeys::leftButtonModifier, false);
        both (devices, "sound-drag");
        pane.cancelDrag();

        ui::PresetPicker picker (view.state(), 1);
        both (picker, "presets");
        picker.chooseCategory ("bass");
        picker.keyPressed (juce::KeyPress (juce::KeyPress::downKey));
        both (picker, "presets-bass");
        picker.searchFor ("dark pad");
        both (picker, "presets-search");

        for (auto [track, name] : { std::pair (3, "sound-notes"), std::pair (4, "sound-voice") })
        {
            view.state().selectTrack (track);
            for (auto& d : view.state().scene.devicesOn (track)) if (auto* p = devices.panel (d.number)) p->refresh();
            pane.refresh();
            both (devices, name);
        }

        const auto voice = view.state().scene.devicesOn (4).front().number;
        ui::PresetPicker tune (view.state(), voice);
        both (tune, "presets-tune");
    }
};
}
