#include "commands/Session.h"
#include "devices/DevicePlugin.h"
#include "engine/EngineHost.h"
#include "platform/MessageThread.h"
#include <iostream>

/** daw_playback_bench [tracks] [clips on each] [effects on each] [times each edit is made]

    Builds a large song, then times one audio block at a time while it plays, and the edits that
    make the engine build its playback graph again. A block that takes longer than it lasts is a
    dropout. */
namespace
{
namespace te = tracktion;

constexpr int blockSize = 512;
constexpr double rate = 48000, blockMs = 1000.0 * blockSize / rate;

double now()        { return juce::Time::getMillisecondCounterHiRes(); }

struct Blocks
{
    te::HostedAudioDeviceInterface& card;
    std::vector<double> times;

    void play (int count)
    {
        for (int i = 0; i < count; ++i)
        {
            juce::AudioBuffer<float> audio (2, blockSize);
            juce::MidiBuffer midi;
            const auto start = now();
            card.processBlock (audio, midi);
            times.push_back (now() - start);
        }
    }

    void print (const char* name)
    {
        std::sort (times.begin(), times.end());
        const auto at = [&] (double part) { return times[(std::size_t) (part * (double) (times.size() - 1))]; };
        std::cout << juce::String (name).paddedRight (' ', 34) << juce::String (at (0.5), 2).paddedLeft (' ', 8) << juce::String (at (0.99), 2).paddedLeft (' ', 8)
                  << juce::String (times.back(), 2).paddedLeft (' ', 8) << "\n";
        times.clear();
    }
};

void run (daw::commands::Session& session, const std::string& script)
{
    if (const auto done = session.run (script, {}); ! done) { std::cerr << done.error().message << "\n"; std::exit (1); }
}
}

int main (int argc, char* argv[])
{
    const auto number = [&] (int i, int other) { return argc > i ? std::atoi (argv[i]) : other; };
    const int tracks = number (1, 100), clips = number (2, 20), effects = number (3, 2), repeats = number (4, 20);

    const daw::MessageThread messageThread;
    const auto engine = daw::createEngine ("AINativeDAW-bench");
    auto& devices = engine->getDeviceManager();
    devices.setCpuLimitBeforeMuting (1000.0);
    te::HostedAudioDeviceInterface::Parameters card;
    card.sampleRate = rate;
    card.blockSize = blockSize;
    auto& hosted = devices.getHostedAudioDeviceInterface();
    hosted.initialise (card);
    hosted.prepareToPlay (rate, blockSize);
    devices.dispatchPendingUpdates();

    daw::commands::Session session (daw::createProject (*engine));
    std::string script;

    for (int i = 0; i < tracks; ++i)
    {
        const auto name = "T" + std::to_string (i);
        script += "x = track.add('" + name + "')\n";
        script += i % 4 == 0 ? "device.add(x, 'bass808')\n" : i % 4 == 1 ? "device.add(x, 'wavetable')\n" : "device.add(x, 'drum')\n";
        for (int e = 0; e < effects; ++e) script += e % 2 == 0 ? "device.add(x, 'eq')\n" : "device.add(x, 'compressor')\n";
        script += "p = pattern.add(x, notes='C2@1 C2@2.5 C2@3 C2@4.5')\n";
        script += "c = clip.place(p, at=1)\nclip.copy(c, to=2, times=" + std::to_string (clips - 1) + ")\n";
    }

    const auto began = now();
    run (session, script);
    std::cout << tracks << " tracks, " << tracks * clips << " clips, " << tracks * effects << " effects: made in " << juce::roundToInt (now() - began) << " ms\n";

    auto& edit = session.project().edit();
    daw::devices::waitForSamples (edit);
    auto& transport = edit.getTransport();
    transport.ensureContextAllocated();
    transport.play (false);

    std::cout << "\nOne block lasts " << juce::String (blockMs, 2) << " ms.                median     99%     max\n";
    Blocks blocks { hosted, {} };
    blocks.play (200);
    blocks.times.clear();
    blocks.play (1000);
    blocks.print ("playing");

    // The message thread's time is what the person feels; the block after it is what they hear.
    const std::pair<const char*, std::function<std::string (int)>> edits[]
    {
        { "add a note to a pattern used 20x", [] (int i) { return "notes.add(pat1, 'C3@1." + std::to_string (i % 90 + 10) + "')"; } },
        { "move a clip",                      [] (int i) { return "clip.move(c1, to=" + std::to_string (100 + i) + ")"; } },
        { "change a fader",                   [] (int i) { return "t1.vol = -" + std::to_string (i % 20 + 1) + "dB"; } },
        { "add an effect",                    [] (int)   { return std::string ("device.add(t2, 'eq')"); } },
        { "add a track",                      [] (int)   { return std::string ("track.add('New')"); } },
    };

    for (auto& [name, scriptFor] : edits)
    {
        Blocks edited { hosted, {} }, after { hosted, {} };

        for (int i = 0; i < repeats; ++i)
        {
            const auto start = now();
            run (session, scriptFor (i));
            edit.dispatchPendingUpdatesSynchronously();
            edited.times.push_back (now() - start);
            after.play (5);
        }

        edited.print (name);
        after.print ("    blocks after it");
    }

    transport.stop (false, true);
    return 0;
}
