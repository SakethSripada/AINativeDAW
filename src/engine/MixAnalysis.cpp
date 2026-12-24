#include "MixAnalysis.h"
#include "engine/TrackTap.h"

namespace daw
{
namespace
{
using dsp::BandLevels;

constexpr double sampleRate = 48000;
constexpr std::array<int, MixReport::numBands + 1> bandEdges { 0, 5, 9, 13, 19, 23, 26, 30 };     // third octaves: 20, 63, 160, 400, 1600, 4000, 8000 and 20000 Hz

float inDecibels (double energy)        { return energy > 1.0e-10 ? (float) (10.0 * std::log10 (energy)) : -100.0f; }
}

MixAnalysis::MixAnalysis (std::unique_ptr<juce::TemporaryFile> f, std::unique_ptr<Export> e, std::set<int> among)
    : Thread ("Measuring"), file (std::move (f)), render (std::move (e)), compared (std::move (among)) {}

MixAnalysis::~MixAnalysis()
{
    *isAlive = false;
    render->cancel();
    stopThread (-1);            // the render waits for the message thread at times, and being told to exit ends that
}

Result<std::unique_ptr<MixAnalysis>> MixAnalysis::create (const Project& project, std::pair<notation::Ticks, notation::Ticks> range, std::set<int> among)
{
    auto file = std::make_unique<juce::TemporaryFile> (".wav");
    ExportOptions options;
    options.file = file->getFile();
    options.bitDepth = 32;
    options.sampleRate = sampleRate;
    options.range = range;
    options.ending = ExportOptions::Ending::cut;
    options.allowMissingSamples = true;         // the rest can still be measured; whoever asks is told what is missing

    auto render = Export::create (project, options);
    if (! render) return render.error();

    auto analysis = std::unique_ptr<MixAnalysis> (new MixAnalysis (std::move (file), std::move (*render), std::move (among)));
    auto& copy = analysis->render->renderedProject();
    const auto start = copy.edit().tempoSequence.toTime (te::BeatPosition::fromBeats (notation::toBeats (range.first)));

    const auto listen = [&] (Ref ref, const std::string& name) -> te::Plugin::Ptr
    {
        auto plugin = copy.edit().getPluginCache().createNewPlugin (TrackTap::xmlTypeName, {});
        auto* tap = dynamic_cast<TrackTap*> (plugin.get());
        if (tap == nullptr) return nullptr;
        tap->setStart (start);
        for (auto* d : copy.devicesOn (ref)) if (auto* device = dynamic_cast<devices::DevicePlugin*> (d)) tap->watch (*device);
        const auto* fader = copy.volumeOf (ref);
        copy.deviceListOf (ref)->insertPlugin (plugin, -1, nullptr);
        analysis->channels.push_back ({ ref, name, fader != nullptr ? fader->getVolumeDb() : 0.0f, plugin });
        return plugin;
    };

    for (auto* any : copy.tracks())
    {
        const Ref ref { Kind::track, Project::numberOf (any->state) };
        auto* track = dynamic_cast<te::AudioTrack*> (any);
        if (track != nullptr && ! track->shouldBePlayed()) continue;
        const auto tap = listen (ref, any->getName().toStdString());
        if (tap == nullptr) return Error { "the tracks could not be measured" };
        if (track == nullptr) continue;
        Source source { ref.number, any->getName().toStdString(), 1.0f, tap };

        for (auto* group = track->getParentFolderTrack(); group != nullptr; group = group->getParentFolderTrack())
            if (auto* fader = group->getVolumePlugin()) source.groupGain *= te::dbToGain (fader->getVolumeDb());

        analysis->sources.push_back (std::move (source));
    }

    if (listen ({ Kind::master }, "Master") == nullptr) return Error { "the master could not be measured" };
    return analysis;
}

void MixAnalysis::start (std::function<void (const Result<MixReport>&)> callback)
{
    jassert (! isThreadRunning());
    onFinished = std::move (callback);
    startThread();
}

void MixAnalysis::run()
{
    juce::MessageManager::callAsync ([alive = isAlive, callback = onFinished, result = runNow()] { if (*alive) callback (result); });
}

Result<MixReport> MixAnalysis::runNow()
{
    if (const auto done = render->renderNow(); ! done) return done.error();
    MixReport report;
    if (const auto done = measureMix (report); ! done) return done.error();
    measureTracks (report);
    measureStrips (report);
    return report;
}

Status MixAnalysis::measureMix (MixReport& report) const
{
    const std::unique_ptr<juce::AudioFormatReader> reader (juce::WavAudioFormat().createReaderFor (file->getFile().createInputStream().release(), true));
    if (reader == nullptr) return Error { "the render could not be read back" };

    dsp::SoundMeasurement mix;
    mix.prepare (reader->sampleRate);
    juce::AudioBuffer<float> buffer (2, 1 << 14);

    for (juce::int64 position = 0; position < reader->lengthInSamples; position += buffer.getNumSamples())
    {
        const int length = (int) juce::jmin ((juce::int64) buffer.getNumSamples(), reader->lengthInSamples - position);
        reader->read (&buffer, 0, length, position, true, true);
        mix.process (buffer.getReadPointer (0), buffer.getReadPointer (1), length);
    }

    mix.finish();
    report.loudness = mix.loudness();
    report.loudestShortTerm = mix.loudestShortTerm();
    report.truePeak = mix.truePeak();
    report.range = mix.loudnessRange();
    report.crest = mix.crest();
    report.sideShare = mix.bands().sideShare();
    report.correlation = mix.bands().correlation();
    report.lowCorrelation = mix.bands().correlation (0, bandEdges[2]);

    // Pink noise has as much energy in every third octave.
    double total = 0;
    for (int b = 0; b < BandLevels::numBands; ++b) total += mix.bands().energy (b);

    for (std::size_t i = 0; i < report.bands.size(); ++i)
    {
        double energy = 0;
        for (int b = bandEdges[i]; b < bandEdges[i + 1]; ++b) energy += mix.bands().energy (b);
        report.bands[i] = total > 0 ? inDecibels ((energy / (bandEdges[i + 1] - bandEdges[i])) / (total / BandLevels::numBands)) : 0.0f;
    }

    return Ok {};
}

void MixAnalysis::measureTracks (MixReport& report) const
{
    constexpr float quietest = -70.0f;
    std::vector<const Source*> heard;
    double total = 0;

    const auto measured = [] (const Source& s) -> dsp::SoundMeasurement& { return static_cast<TrackTap&> (*s.tap).measurement(); };
    const auto energyOf = [&] (const Source& s) { return measured (s).weightedEnergy() * s.groupGain * s.groupGain; };

    for (auto& s : sources)
    {
        measured (s).finish();
        if (measured (s).loudness() + te::gainToDb (s.groupGain) < quietest) continue;
        heard.push_back (&s);
        total += energyOf (s);
    }

    for (auto* s : heard)
        report.tracks.push_back ({ s->number, s->name, measured (*s).loudness() + te::gainToDb (s->groupGain), total > 0 ? (float) (energyOf (*s) / total) : 0.0f });

    std::sort (report.tracks.begin(), report.tracks.end(), [] (auto& a, auto& b) { return a.loudness > b.loudness; });

    // What is hardly there is covered by everything, which would hide the cases that matter.
    constexpr double leastShare = 0.01;

    for (auto* covered : heard)
        for (auto* by : heard)
        {
            if (by == covered || energyOf (*covered) < total * leastShare || (! compared.empty() && (compared.count (by->number) == 0 || compared.count (covered->number) == 0))) continue;
            const auto m = dsp::maskingOf (measured (*covered).bands(), measured (*by).bands(), covered->groupGain, by->groupGain);
            if (m.share > 0) report.covers.push_back ({ by->number, covered->number, m.lowest, m.highest, m.share });
        }

    std::sort (report.covers.begin(), report.covers.end(), [] (auto& a, auto& b) { return a.share > b.share; });
}

/** After measureTracks, which finishes the measurements of the tracks. */
void MixAnalysis::measureStrips (MixReport& report) const
{
    for (auto& c : channels)
    {
        auto& tap = static_cast<TrackTap&> (*c.tap);
        // The master's fader comes after everything that can listen there, so for it the whole mix counts.
        const bool isMaster = c.ref.kind == Kind::master;
        const float peak = isMaster ? report.truePeak : tap.measurement().truePeak();
        if (peak < -70.0f) continue;
        report.strips.push_back ({ c.ref, c.name, c.fader, peak, isMaster ? report.loudness : tap.measurement().loudness() });

        for (auto& r : tap.reductions())
            if (r.most >= 0.05f) report.reductions.push_back ({ Project::numberOf (r.device->state), c.ref, r.device->getName().toStdString(), r.most });
    }
}
}
