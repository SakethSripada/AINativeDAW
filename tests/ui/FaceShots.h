#pragma once

#include "UiFixture.h"
#include "devices/Catalog.h"
#include "ui/devices/DevicePanel.h"
#include "ui/devices/frame/DeviceFrame.h"

namespace daw::test
{
/** Pictures of single devices, still and while they play, in the chain and on both pages of their window, at 100 and 200 %. */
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
        }
        return 0;
    }

private:
    void saveState (const std::string& name, ui::DevicePanel& panel, ui::DeviceFrame& frame)
    {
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
