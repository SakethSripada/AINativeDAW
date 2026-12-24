#pragma once

#include "UiFixture.h"
#include "devices/Catalog.h"
#include "ui/devices/DevicePanel.h"
#include "ui/devices/frame/DeviceFrame.h"

namespace daw::test
{
/** Pictures of single devices, still and while they play, in the chain, also in a tall panel, and on both pages of their window, at 100 and 200 %. */
struct FaceShots
{
    std::function<std::string (const std::string& device)> settings;
    std::function<void (const ui::ShownDevice&, juce::Random&, int position)> play;     // a fortieth of a second of sound
    std::function<void (juce::Component&, const juce::String& name, float scale)> save;
    std::function<void()> runMessages;

    int saveAll (const juce::StringArray& wanted)
    {
        for (auto& type : devices::catalog())
        {
            const auto id = std::string (type.id);
            if (! wanted.isEmpty() && ! wanted.contains (juce::String (id))) continue;
            UiFixture ui { "t = track.add('" + id + "')\nd = device.add(t, '" + id + "')\n" + settings (id) };
            if (! ui.problem.empty()) { std::cerr << id << ": " << ui.problem << "\n"; return 1; }

            auto& w = ui.view->state();
            const auto& item = *w.scene.device (1);
            ui::DevicePanel panel (w, item);
            panel.setSize (panel.idealWidth(), ui::DevicePanel::headerHeight + ui::DeviceView::height);
            ui::DeviceFrame frame (w, item);
            ui::ShownDevice shown (w, 1);
            const auto refresh = [&] { panel.body()->refresh(); frame.refresh(); };

            // The first block also prepares the device, which can have something to work out before it is played.
            juce::Random random (3);
            play (shown, random, 0);
            for (int i = 0; i < 25; ++i) { refresh(); juce::Thread::sleep (10); runMessages(); }
            saveState (id + "-quiet", panel, frame);

            // At the pace of the sound, since some drawings go by the clock.
            w.transport.play();
            for (int i = 0; i < 120; ++i)
            {
                const auto start = juce::Time::getMillisecondCounterHiRes();
                play (shown, random, i * 1200);
                refresh();
                runMessages();
                juce::Thread::sleep (juce::jmax (1, (int) (25.0 - (juce::Time::getMillisecondCounterHiRes() - start))));
            }
            saveState (id + "-playing", panel, frame);

            // What looks quite different with another setting.
            int variant = 0;
            for (auto& [device, script] : variants())
            {
                if (device != id) continue;
                if (const auto done = ui.session.run (script, {}); ! done) { std::cerr << id << ": " << done.error().message << "\n"; return 1; }
                for (int i = 0; i < shown.numParameters(); ++i) shown.processor<dsp::Processor>()->setParameter ((std::size_t) i, shown.value (i));
                for (int i = 0; i < 40; ++i) { play (shown, random, (120 + i) * 1200); refresh(); runMessages(); juce::Thread::sleep (15); }
                save (frame, juce::String (id) + "-variant" + juce::String (++variant), 1.0f);
            }
        }
        return 0;
    }

private:
    static std::vector<std::pair<std::string, std::string>> variants()
    {
        return { { "tape", "device.set(d1, 'medium=Reel; speed=15 ips')" }, { "tape", "device.set(d1, 'medium=Record; crackle=60')" },
                 { "amp", "device.set(d1, 'cabinet=8x10 Bass; model=High Gain; room=70; spread=80; micDistance=60; micPosition=80')" }, { "amp", "device.set(d1, 'cabinet=2x12 Open; model=Clean')" }, { "amp", "device.set(d1, 'cabinet=Off')" },
                 { "deesser", "device.set(d1, 'mode=Spectral; range=16; threshold=-20')" }, { "graindelay", "device.set(d1, 'freeze=On')" },
                 { "convolution", "device.set(d1, 'length=45; attack=120')" }, { "character", "device.set(d1, 'model=Variable Mu')" },
                 { "reverb", "device.set(d1, 'shimmer=70; decay=6; early=80')" }, { "reverb", "device.set(d1, 'mode=Plate; decay=3; shimmer=0')" }, { "reverb", "device.set(d1, 'mode=Ambient; decay=12; shimmer=40; highDecay=0.2')" },
                 { "reverb", "device.set(d1, 'mode=Room; size=40; decay=0.6; shimmer=0')" }, { "delay", "device.set(d1, 'mode=Ping-pong; feedback=70; highCut=3000; diffusion=40')" }, { "delay", "device.set(d1, 'mode=Mid/side; sync=off; leftTime=90 ms; rightTime=60 ms; freeze=off; feedback=80; diffusion=0')" },
                 { "saturator", "device.set(d1, 'curve=Fold; drive=20; ceiling=-6')" }, { "saturator", "device.set(d1, 'curve=Diode; drive=16; ceiling=0; bias=40')" }, { "limiter", "device.set(d1, 'gain=12; ceiling=-1')" },
                 { "eq", "device.set(d1, 'b4.dynamicRange=-6; b4.type=Notch; b3.gain=9; b3.dynamicRange=-8')" } };
    }

    void saveState (const std::string& name, ui::DevicePanel& panel, ui::DeviceFrame& frame)
    {
        // The panel of devices can be maximized, and then each is far higher than it asks for.
        const int usual = panel.getHeight();
        panel.setSize (panel.getWidth(), 640);
        panel.body()->refresh();
        save (panel, juce::String (name) + "-tall-100", 1.0f);
        panel.setSize (panel.getWidth(), usual);
        panel.body()->refresh();

        for (const float scale : { 1.0f, 2.0f })
        {
            const auto end = juce::String (scale > 1.0f ? "-200" : "-100");
            save (panel, juce::String (name) + "-docked" + end, scale);
            for (auto page : { ui::Page::simple, ui::Page::full })
            {
                frame.setPage (page);
                frame.refresh();
                save (frame, juce::String (name) + (page == ui::Page::simple ? "-simple" : "-full") + end, scale);
            }
        }
        frame.setPage (ui::Page::simple);
    }
};
}
