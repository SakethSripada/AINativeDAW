#pragma once

#include "UiFixture.h"
#include "devices/DevicePlugin.h"

namespace daw::test
{
/** The mixer of a song that is being mixed, at three sizes and in the states that the user can choose. */
class MixerShots
{
public:
    using Save = std::function<void (juce::Component&, const juce::String& name, float scale)>;

    static constexpr const char* song = R"(k = sound.add('Clean Kick', name='Kick')
b = track.add('Bass')
device.add(b, 'wavetable')
cb = device.add(b, 'compressor')
cb.sidechain = k
device.add(b, 'saturator')
kb = track.add('Rhodes')
device.add(kb, 'wavetable')
device.add(kb, 'eq')
device.add(kb, 'modulation')
off = device.add(kb, 'tape')
off.active = off
pad = track.add('Tape Pad')
device.add(pad, 'wavetable')
device.add(pad, 'filter')
v = track.add('Vocal')
device.add(v, 'eq')
device.add(v, 'deesser')
device.add(v, 'compressor')
device.add(v, 'delay')
bv = track.add('Backing Vocals')
device.add(bv, 'eq')
g = track.group('Vocals', [v, bv])
device.add(g, 'compressor')
r = track.add('Reverb')
device.add(r, 'reverb')
e = track.add('Echo')
device.add(e, 'delay')
send.add(kb, to=r, level=-14)
send.add(pad, to=r, level=-9)
send.add(v, to=r, level=-12, pre=on)
send.add(v, to=e, level=-18)
send.add(bv, to=r, level=-6)
b.vol = -4; kb.vol = -9; kb.pan = -20; pad.vol = -13; pad.width = 140%; v.vol = -3; bv.vol = -11; bv.pan = 30; r.vol = -6; e.vol = -10
bv.mute = on
device.add(master, 'eq')
device.add(master, 'compressor')
device.add(master, 'limiter'))";

    static void saveAll (const Save& save)
    {
        UiFixture ui { song };
        if (! ui.problem.empty()) { std::cerr << ui.problem << "\n"; return; }
        auto& view = *ui.view;
        auto& w = view.state();
        view.setSize (1600, 1000);
        view.views().open (ui::View::mixer);
        auto& mixer = dynamic_cast<ui::MixerView&> (*view.views().pane (ui::View::mixer));
        w.selectTrack (4);
        turnDown (w);

        double now = 10.0;
        for (int i = 0; i < 20; ++i, now += 1.0 / 60.0)
            for (auto& t : w.scene.trackList())
                w.levels.hear (t.number, { -7.0f - (float) (t.number * 5 % 17), -8.0f - (float) (t.number * 7 % 15) }, now);
        for (const int track : { 6, ui::masterChannel }) w.levels.hear (track, { 0.8f, -1.0f }, now);
        const auto show = [&]
        {
            for (auto& t : w.scene.trackList()) if (auto* s = mixer.strip (t.number)) s->showLevels();
            mixer.strip (ui::masterChannel)->showLevels();
        };
        show();

        save (view, "mixer-usual", 2.0f);
        view.setSize (1100, 700);
        save (view, "mixer-small", 2.0f);
        view.setSize (1920, 1080);
        view.views().maximize (ui::View::mixer, true);
        save (view, "mixer-large", 1.0f);

        view.setSize (1600, 700);
        const auto with = [&] (const char* name, const char* choices)
        {
            mixer.setChoices (ui::MixerChoices::fromText (choices));
            save (mixer, name, 1.5f);
        };
        with ("mixer-narrow", "narrow");
        with ("mixer-wide", "wide");
        w.selection.setTracks ({ 3, 4, 5 }, 4);
        mixer.setSendOnFaders (w.scene.receivers().front());
        with ("mixer-send-levels", "stereoWidth noRouting loud");
    }

    /** Lets every dynamics device hear something loud, so that its meter shows what it does. */
    static void turnDown (ui::Workspace& w)
    {
        for (auto& t : w.scene.trackList())
            for (auto& d : w.scene.devicesOn (t.number))
                if (d.showsReduction)
                    if (auto* device = dynamic_cast<devices::DevicePlugin*> (w.session.project().device (d.number)))
                        hearLoudSound (*device->processor());
    }

    static void hearLoudSound (dsp::Processor& processor)
    {
        processor.prepare ({ 48000.0, 512 });
        std::array<std::vector<float>, 2> audio { std::vector<float> (512), std::vector<float> (512) };

        for (int block = 0; block < 60; ++block)
        {
            for (std::size_t i = 0; i < 512; ++i) audio[0][i] = audio[1][i] = 0.9f * std::sin (0.8f * (float) (i + 512 * (std::size_t) block));
            dsp::Block b { audio[0].data(), audio[1].data(), 512 };
            processor.process (b);
        }
    }
};
}
