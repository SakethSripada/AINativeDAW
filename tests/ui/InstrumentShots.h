#pragma once

#include "PaintMarks.h"
#include "UiFixture.h"
#include "devices/DevicePlugin.h"
#include "devices/SampleLoader.h"
#include "dsp/devices/drum/DrumParameters.h"
#include "dsp/devices/mallet/MalletParameters.h"
#include "sampled/Packs.h"
#include "ui/devices/DevicePanel.h"
#include "ui/devices/faces/DeviceFace.h"
#include "ui/devices/frame/DeviceFrame.h"
#include <chrono>
#include <iostream>
#include <set>

/** Pictures and times of the faces of devices, quiet and with a chord. */
namespace daw::test
{
inline constexpr std::array instrumentFaces { "wavetable", "bass808", "drum", "sampler", "instrument", "fm", "epiano", "mallet", "organ", "kit", "rotary" };

/** What has reached the device, as if the audio thread had just handed it over. */
inline void playNotes (ui::ShownDevice& device, std::initializer_list<int> keys, float velocity = 0.9f)
{
    std::vector<dsp::NoteEvent> events;
    for (int key : keys) events.push_back ({ .type = dsp::NoteEvent::Type::on, .noteId = key + 1, .pitch = (float) key, .velocity = velocity });
    device.builtIn()->playedKeys().take (events);
}

inline void endNotes (ui::ShownDevice& device)          { device.builtIn()->playedKeys().releaseAll(); }

inline void playUsual (ui::ShownDevice& device, const std::string& type)
{
    if (type == "kit") playNotes (device, { 36, 42, 49 });
    else               playNotes (device, { 31, 60, 64, 67, 79 });
}

/** Lets an effect run, as it would while a song plays. Nothing has prepared it, because no sound card is running. */
class Running
{
public:
    explicit Running (ui::ShownDevice& d) : processor (d.builtIn()->isSynth() ? nullptr : d.processor<dsp::Processor>())
    {
        if (processor == nullptr) return;
        processor->prepare ({ 48000.0, frame });
        for (int i = 0; i < d.numParameters(); ++i) processor->setParameter ((std::size_t) i, d.value (i));
        processor->reset();
    }

    /** A sixtieth of a second each. */
    void next (int frames = 1)
    {
        for (int i = 0; processor != nullptr && i < frames; ++i)
        {
            std::array<float, frame> left {}, right {};
            dsp::Block block { left.data(), right.data(), frame };
            processor->process (block);
        }
    }

private:
    static constexpr int frame = 800;
    dsp::Processor* processor;
};

inline juce::Image pictureOf (juce::Component& c, float scale)
{
    juce::Image image (juce::Image::ARGB, juce::roundToInt ((float) c.getWidth() * scale), juce::roundToInt ((float) c.getHeight() * scale), true, juce::SoftwareImageType());
    juce::Graphics g (image);
    g.addTransform (juce::AffineTransform::scale (scale));
    c.paintEntireComponent (g, true);
    return image;
}

/** Settings with which a face looks quite different. */
inline std::vector<std::string> otherLooks (const std::string& type)
{
    std::vector<std::string> scripts;
    if (type == "epiano") scripts.push_back ("d1.model = 'Reed'");
    if (type == "fm") for (auto* name : { "All alone", "Stack of six", "Circle of three", "One into five" }) scripts.push_back ("device.algorithm(d1, '" + std::string (name) + "')");
    if (type == "mallet") for (auto model : dsp::mallet::modelNames) scripts.push_back ("d1.model = '" + std::string (model) + "'");
    if (type == "drum") for (auto model : dsp::drum::models) scripts.push_back ("d1.model = '" + std::string (model) + "'");
    if (type == "instrument")
    {
        // One sound of each category that is installed, see DAW_SOUNDS.
        std::set<std::string> seen;
        for (auto& pack : sampled::installedPacks()) for (auto& sound : pack.sounds) if (seen.insert (sound.category).second) scripts.push_back ("d1.sound = '" + sound.id + "'");
    }
    return scripts;
}

/** The device in the chain and in its window, on each page and part. `settings` is the script that sets it up. */
inline int saveInstruments (const juce::File& folder, const juce::String& only, const std::function<std::string (const std::string&)>& settings)
{
    folder.createDirectory();
    const auto save = [&] (juce::Component& c, const juce::String& name)
    {
        for (float scale : { 1.0f, 2.0f })
        {
            const auto file = folder.getChildFile (name + (scale == 1.0f ? "-100.png" : "-200.png"));
            file.deleteFile();
            juce::FileOutputStream out (file);
            juce::PNGImageFormat().writeImageToStream (pictureOf (c, scale), out);
        }
    };

    for (const std::string type : instrumentFaces)
    {
        if (only.isNotEmpty() && only != juce::String (type)) continue;
        UiFixture ui { "t = track.add('One')\nd = device.add(t, '" + type + "')\n" + settings (type) };
        if (! ui.problem.empty()) { std::cerr << type << ": " << ui.problem << "\n"; return 1; }
        auto& state = ui.view->state();
        const auto& item = *state.scene.device (1);
        ui::ShownDevice shown (state, 1);
        ui::DeviceFrame frame (state, item);
        ui::DevicePanel docked (state, item);
        Running running (shown);
        docked.setSize (docked.idealWidth(), ui::DevicePanel::headerHeight + ui::DeviceView::height);

        for (bool plays : { false, true })
        {
            const juce::String name = juce::String (type) + (plays ? "-playing" : "");
            const auto show = [&] (auto& view)
            {
                view.refresh();
                if (plays) playUsual (shown, type);
                if (plays) running.next (41);
                view.refresh();
                juce::Thread::sleep (plays ? 70 : 0);
                view.refresh();
            };
            show (docked);
            save (docked, name + "-docked");
            frame.setPage (ui::Page::simple);
            show (frame);
            save (frame, name + "-simple");
            if (plays) continue;

            frame.setPage (ui::Page::full);
            auto& face = dynamic_cast<ui::DeviceFace&> (*frame.simplePage());
            for (int part = 0; part < face.numParts(); ++part)
            {
                face.showPart (part);
                show (frame);
                save (frame, name + "-full" + (face.numParts() > 1 ? juce::String (part + 1) : juce::String()));
            }
        }

        frame.setPage (ui::Page::simple);
        endNotes (shown);
        int number = 0;
        for (auto& script : otherLooks (type))
        {
            if (const auto done = ui.session.run (script, {}); ! done) { std::cerr << script << ": " << done.error().message << "\n"; return 1; }
            devices::waitForSamples (ui.session.project().edit());
            frame.refresh();
            if (type == "instrument") playNotes (shown, { 45, 60, 64, 67 });
            frame.refresh();
            juce::Thread::sleep (30);
            frame.refresh();
            save (frame, juce::String (type) + "-look" + juce::String (++number).paddedLeft ('0', 2));
        }
    }
    return 0;
}

/** Each frame of a face that moves with a chord, at double density: only what was marked is painted, as in a window. */
inline int measureInstruments (const std::function<std::string (const std::string&)>& settings)
{
    std::cout << juce::String ("milliseconds a frame while a chord plays").paddedRight (' ', 44) << "   median      95%      max   frames painted\n";
    for (const std::string type : instrumentFaces)
    {
        UiFixture ui { "t = track.add('One')\nd = device.add(t, '" + type + "')\n" + settings (type) };
        auto& state = ui.view->state();
        ui::ShownDevice shown (state, 1);
        ui::DeviceFrame frame (state, *state.scene.device (1));
        frame.refresh();
        pictureOf (frame, 2.0f);
        auto picture = pictureOf (frame, 2.0f);
        PaintMarks marks (frame);
        Running running (shown);
        playUsual (shown, type);

        std::vector<double> times;
        int painted = 0;
        for (int i = 0; i < 90; ++i)
        {
            running.next();
            const auto start = std::chrono::steady_clock::now();
            frame.refresh();
            if (const auto area = marks.take(); ! area.isEmpty())
            {
                juce::Graphics g (picture);
                g.addTransform (juce::AffineTransform::scale (2.0f));
                g.reduceClipRegion (area);
                frame.paintEntireComponent (g, true);
                ++painted;
            }
            times.push_back (std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - start).count());
            juce::Thread::sleep (8);
        }
        std::ranges::sort (times);
        std::cout << juce::String (type).paddedRight (' ', 44);
        for (double share : { 0.5, 0.95, 1.0 }) std::cout << juce::String (times[(std::size_t) (share * (double) (times.size() - 1))], 2).paddedLeft (' ', 9);
        std::cout << "   " << painted << "\n";
    }
    return 0;
}
}
