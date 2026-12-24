#include "commands/Session.h"
#include "devices/DevicePlugin.h"
#include "engine/EngineHost.h"
#include "library/TemplateScripts.h"
#include "platform/MessageThread.h"
#include <iostream>
#include <map>
#include <numeric>

/** daw_playback_bench [tracks] [clips on each] [effects on each] [times each edit is made]

    Builds a large song, then times one audio block at a time while it plays, and the edits that
    make the engine build its playback graph again. A block that takes longer than it lasts is a
    dropout.

    daw_playback_bench song [tracks] [threads] [samples in a block] [seconds] [silent]

    Plays the templates on top of each other until there are that many tracks,
    and says what each device costs. With `silent`, no track has notes. */
namespace
{
namespace te = tracktion;

constexpr double rate = 48000;

double now()        { return juce::Time::getMillisecondCounterHiRes(); }

struct Blocks
{
    te::HostedAudioDeviceInterface& card;
    int blockSize;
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

    double mean() const         { return std::accumulate (times.begin(), times.end(), 0.0) / (double) times.size(); }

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

te::HostedAudioDeviceInterface& openCard (te::Engine& engine, int blockSize)
{
    auto& devices = engine.getDeviceManager();
    devices.setCpuLimitBeforeMuting (1000.0);
    te::HostedAudioDeviceInterface::Parameters card;
    card.sampleRate = rate;
    card.blockSize = blockSize;
    auto& hosted = devices.getHostedAudioDeviceInterface();
    hosted.initialise (card);
    hosted.prepareToPlay (rate, blockSize);
    devices.dispatchPendingUpdates();
    return hosted;
}

/** The templates one after another, without what belongs to the whole song in all but the first. */
int stackTemplates (daw::commands::Session& session, int tracks, bool isSilent)
{
    const auto count = [&] { return te::getAudioTracks (session.project().edit()).size(); };

    for (bool isFirst = true; count() < tracks;)
        for (auto& t : daw::library::templateScripts())
        {
            if (count() >= tracks || ! juce::String (t.script).contains ("pattern.use")) continue;
            auto lines = juce::StringArray::fromLines (t.script);
            for (int i = lines.size(); --i >= 0 && ! isFirst;)
                if (lines[i].startsWith ("song.") || lines[i].contains ("master") || lines[i].startsWith ("device.set(l,")) lines.remove (i);
            for (int i = lines.size(); --i >= 0 && isSilent;) if (lines[i].startsWith ("pattern.use") || lines[i].startsWith ("clip.add")) lines.remove (i);
            run (session, lines.joinIntoString ("\n").toStdString());
            isFirst = false;
        }

    return count();
}

void playSong (te::Engine& engine, int tracks, int threads, int blockSize, int seconds, bool isSilent)
{
    const double blockMs = 1000.0 * blockSize / rate;
    daw::setAudioThreads (engine, threads);
    Blocks blocks { openCard (engine, blockSize), blockSize, {} };
    daw::commands::Session session (daw::createProject (engine));
    tracks = stackTemplates (session, tracks, isSilent);
    auto& edit = session.project().edit();
    daw::devices::waitForSamples (edit);
    auto& transport = edit.getTransport();
    transport.setLoopRange ({ te::TimePosition(), te::TimeDuration::fromSeconds (16.0) });
    transport.looping = true;
    transport.ensureContextAllocated();
    transport.play (false);
    blocks.play ((int) ((isSilent ? 15.0 : 1.0) * rate / blockSize));     // what was on its way out has gone
    blocks.times.clear();

    std::map<juce::String, double> ofTracks;
    struct Cost { double sum = 0, most = 0; int count = 0; };
    std::map<juce::String, Cost> costs;
    const auto plugins = te::getAllPlugins (edit, true);
    const int numBlocks = (int) (seconds * rate / blockSize);
    std::vector<double> sums ((std::size_t) plugins.size());

    for (int i = 0; i < numBlocks; ++i)
    {
        blocks.play (1);
        for (int p = 0; p < plugins.size(); ++p) sums[(std::size_t) p] += plugins[p]->getCpuUsage();
    }

    // The engine times each piece of a block, and how many there are depends on where it lies in the song. So
    // the time of whole blocks, nearly all of which goes to devices, is shared out by what it says.
    const double all = std::max (1.0e-9, std::accumulate (sums.begin(), sums.end(), 0.0));

    for (int p = 0; p < plugins.size(); ++p)
    {
        auto& cost = costs[plugins[p]->getName()];
        const double share = 100.0 * sums[(std::size_t) p] / all * blocks.mean() / blockMs;
        cost.sum += share;
        if (const auto* owner = plugins[p]->getOwnerTrack()) ofTracks[owner->itemID.toString() + " " + owner->getName()] += share;
        cost.most = std::max (cost.most, share);
        ++cost.count;
    }

    std::cout << tracks << " tracks at " << blockSize << " samples on " << threads << " threads: a block takes " << juce::String (100.0 * blocks.mean() / blockMs, 1) << " % of its time\n";
    std::cout << "\nOne block lasts " << juce::String (blockMs, 2) << " ms.                median     99%     max\n";
    blocks.print ("playing");

    // However many cores there are, a block can't be done before the longest of its chains. With one thread the
    // devices' times add up to the block's.
    if (const auto dearest = std::ranges::max_element (ofTracks, {}, [] (auto& t) { return t.second; }); threads == 1 && dearest != ofTracks.end())
        std::cout << "\nThe dearest track is " << dearest->first << " with " << juce::String (dearest->second, 1) << " %\n";
    std::vector<std::pair<juce::String, Cost>> sorted (costs.begin(), costs.end());
    std::ranges::sort (sorted, std::greater(), [] (auto& c) { return c.second.sum; });
    std::cout << "\n% of a core                       number     all    each    most\n";
    for (auto& [name, c] : sorted)
        if (c.sum >= 0.01)
            std::cout << name.paddedRight (' ', 34) << juce::String (c.count).paddedLeft (' ', 6) << juce::String (c.sum, 2).paddedLeft (' ', 8)
                  << juce::String (c.sum / c.count, 2).paddedLeft (' ', 8) << juce::String (c.most, 2).paddedLeft (' ', 8) << "\n";
    transport.stop (false, true);
}
}

int main (int argc, char* argv[])
{
    const bool isSong = argc > 1 && std::string_view (argv[1]) == "song";
    const auto number = [&] (int i, int other) { return argc > i ? std::atoi (argv[i]) : other; };
    const int tracks = number (1, 100), clips = number (2, 20), effects = number (3, 2), repeats = number (4, 20);

    const daw::MessageThread messageThread;
    const auto engine = daw::createEngine ("AINativeDAW-bench");
    if (isSong)
    {
        playSong (*engine, number (2, 20), number (3, 1), number (4, 128), number (5, 16), argc > 6);
        return 0;
    }

    constexpr int blockSize = 512;
    constexpr double blockMs = 1000.0 * blockSize / rate;
    auto& hosted = openCard (*engine, blockSize);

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
    Blocks blocks { hosted, blockSize, {} };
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
        Blocks edited { hosted, blockSize, {} }, after { hosted, blockSize, {} };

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
