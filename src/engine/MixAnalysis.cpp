#include "MixAnalysis.h"
#include "engine/TrackTap.h"

namespace daw
{
namespace
{
using dsp::BandLevels;

constexpr double sampleRate = 48000;
constexpr std::array<int, MixReport::numBands + 1> bandEdges { 0, 5, 9, 13, 19, 23, 26, 30 };     // third octaves: 20, 63, 160, 400, 1600, 4000, 8000 and 20000 Hz

constexpr int lowestOnPhone = 12;                   // 320 Hz

float inDecibels (double energy)        { return energy > 1.0e-10 ? (float) (10.0 * std::log10 (energy)) : -100.0f; }

std::unique_ptr<juce::AudioFormatReader> readerFor (const juce::File& file)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    return std::unique_ptr<juce::AudioFormatReader> (formats.createReaderFor (file));
}

/** Calls back with each block between two samples of a file, until that returns false. */
template <class Function>
void read (juce::AudioFormatReader& reader, juce::int64 start, juce::int64 end, Function&& use)
{
    juce::AudioBuffer<float> buffer (2, 1 << 14);

    for (auto position = start; position < end; position += buffer.getNumSamples())
    {
        const int length = (int) juce::jmin ((juce::int64) buffer.getNumSamples(), end - position);
        reader.read (&buffer, 0, length, position, true, true);
        if (! use (buffer.getReadPointer (0), buffer.getReadPointer (1), length)) return;
    }
}

SoundReport measured (juce::AudioFormatReader& reader, juce::int64 start, juce::int64 end)
{
    dsp::SoundMeasurement measurement;
    measurement.prepare (reader.sampleRate);
    read (reader, start, end, [&] (const float* left, const float* right, int length) { measurement.process (left, right, length); return true; });
    measurement.finish();
    return SoundReport::of (measurement);
}

/** Where the loudest stretch of a length starts, to about a third of a second. */
juce::int64 loudestStretch (juce::AudioFormatReader& reader, juce::int64 length, const std::function<bool()>& isCanceled)
{
    dsp::LoudnessMeter meter;
    meter.prepare (reader.sampleRate);
    std::vector<double> sums { 0.0 };                   // of the energy up to each block

    read (reader, 0, reader.lengthInSamples, [&] (const float* left, const float* right, int samples)
    {
        meter.process (left, right, samples);
        sums.push_back (sums.back() + std::pow (10.0, meter.momentary() / 10.0));
        return ! isCanceled();
    });

    constexpr juce::int64 block = 1 << 14;
    const auto blocks = (std::size_t) juce::jmax ((juce::int64) 1, length / block);
    std::size_t best = 0;
    for (std::size_t i = 0; i + blocks < sums.size(); ++i) if (sums[i + blocks] - sums[i] > sums[best + blocks] - sums[best]) best = i;
    return (juce::int64) best * block;
}
}

MixAnalysis::MixAnalysis (std::unique_ptr<juce::TemporaryFile> f, std::unique_ptr<Export> e, Options o)
    : Thread ("Measuring"), file (std::move (f)), render (std::move (e)), options (std::move (o)) {}

MixAnalysis::~MixAnalysis()
{
    *isAlive = false;
    render->cancel();
    stopThread (-1);            // the render waits for the message thread at times, and being told to exit ends that
}

Result<std::unique_ptr<MixAnalysis>> MixAnalysis::create (const Project& project, std::pair<notation::Ticks, notation::Ticks> range, Options wanted)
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

    auto analysis = std::unique_ptr<MixAnalysis> (new MixAnalysis (std::move (file), std::move (*render), std::move (wanted)));
    auto& copy = analysis->render->renderedProject();
    const auto timeOf = [&] (notation::Ticks t) { return copy.edit().tempoSequence.toTime (te::BeatPosition::fromBeats (notation::toBeats (t))); };
    const auto start = timeOf (range.first);
    std::vector<te::TimePosition> parts;

    for (const auto part : analysis->options.parts)
    {
        parts.push_back (timeOf (part));
        analysis->partStarts.push_back ((parts.back() - start).inSeconds());
    }

    const auto listen = [&] (Ref ref, const std::string& name) -> te::Plugin::Ptr
    {
        auto plugin = copy.edit().getPluginCache().createNewPlugin (TrackTap::xmlTypeName, {});
        auto* tap = dynamic_cast<TrackTap*> (plugin.get());
        if (tap == nullptr) return nullptr;
        tap->setStart (start);
        tap->setParts (parts);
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
    if (const auto done = measureReference (report); ! done) return done.error();
    return report;
}

SoundReport SoundReport::of (const dsp::SoundMeasurement& m)
{
    SoundReport report;
    report.loudness = m.loudness();
    report.loudestShortTerm = m.loudestShortTerm();
    report.truePeak = m.truePeak();
    report.range = m.loudnessRange();
    report.crest = m.crest();
    report.sideShare = m.bands().sideShare();
    report.correlation = m.bands().correlation();
    report.lowCorrelation = m.bands().correlation (0, bandEdges[2]);
    report.lostInMono = -inDecibels (1.0 - report.sideShare);

    // Pink noise has as much energy in every third octave.
    double total = 0, onPhone = 0;
    for (int b = 0; b < BandLevels::numBands; ++b)
    {
        total += m.bands().energy (b);
        if (b >= lowestOnPhone) onPhone += m.bands().energy (b);
    }

    if (total <= 0) return report;
    report.lostOnPhone = -inDecibels (onPhone / total);

    for (std::size_t i = 0; i < report.bands.size(); ++i)
    {
        double energy = 0;
        for (int b = bandEdges[i]; b < bandEdges[i + 1]; ++b) energy += m.bands().energy (b);
        report.bands[i] = inDecibels ((energy / (bandEdges[i + 1] - bandEdges[i])) / (total / BandLevels::numBands));
    }

    return report;
}

Status MixAnalysis::measureMix (MixReport& report) const
{
    const auto reader = readerFor (file->getFile());
    if (reader == nullptr) return Error { "the render could not be read back" };
    static_cast<SoundReport&> (report) = measured (*reader, 0, reader->lengthInSamples);

    for (std::size_t i = 0; i < partStarts.size(); ++i)
    {
        if (threadShouldExit()) return Error { "canceled" };
        const auto sampleAt = [&] (double seconds) { return juce::jlimit ((juce::int64) 0, reader->lengthInSamples, (juce::int64) std::llround (seconds * reader->sampleRate)); };
        report.parts.push_back ({ measured (*reader, sampleAt (partStarts[i]), i + 1 < partStarts.size() ? sampleAt (partStarts[i + 1]) : reader->lengthInSamples), {} });
    }

    return Ok {};
}

/** The mix is held against as much of the other recording as was rendered. */
Status MixAnalysis::measureReference (MixReport& report) const
{
    if (! options.reference) return Ok {};
    const auto reader = readerFor (options.reference->file);
    if (reader == nullptr || reader->lengthInSamples < (juce::int64) reader->sampleRate) return Error { options.reference->file.getFileName().toStdString() + " could not be read, or is shorter than a second" };

    const auto length = juce::jmin (reader->lengthInSamples, (juce::int64) std::llround (render->seconds() * reader->sampleRate));
    const auto latest = reader->lengthInSamples - length;
    const auto start = options.reference->start ? juce::jlimit ((juce::int64) 0, latest, (juce::int64) std::llround (*options.reference->start * reader->sampleRate))
                                                : juce::jmin (latest, loudestStretch (*reader, length, [this] { return threadShouldExit(); }));
    if (threadShouldExit()) return Error { "canceled" };
    report.reference = MixReport::Reference { measured (*reader, start, start + length), (double) start / reader->sampleRate, (double) (start + length) / reader->sampleRate };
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
    {
        auto sound = SoundReport::of (measured (*s));
        for (auto* level : { &sound.loudness, &sound.loudestShortTerm, &sound.truePeak }) *level += te::gainToDb (s->groupGain);
        report.tracks.push_back ({ s->number, s->name, sound.loudness, total > 0 ? (float) (energyOf (*s) / total) : 0.0f, sound });
    }

    for (std::size_t i = 0; i < report.parts.size(); ++i)
    {
        auto& levels = report.parts[i].tracks;
        for (auto* s : heard)
            if (const float loudness = static_cast<TrackTap&> (*s->tap).loudnessOfPart (i) + te::gainToDb (s->groupGain); loudness > quietest) levels.emplace_back (s->number, loudness);
        std::sort (levels.begin(), levels.end(), [] (auto& a, auto& b) { return a.second > b.second; });
    }

    std::sort (report.tracks.begin(), report.tracks.end(), [] (auto& a, auto& b) { return a.loudness > b.loudness; });

    // What is hardly there is covered by everything, which would hide the cases that matter.
    constexpr double leastShare = 0.01;
    const auto& among = options.among;

    for (auto* covered : heard)
        for (auto* by : heard)
        {
            if (by == covered || energyOf (*covered) < total * leastShare || (! among.empty() && (among.count (by->number) == 0 || among.count (covered->number) == 0))) continue;
            const auto m = dsp::maskingOf (measured (*covered).bands(), measured (*by).bands(), covered->groupGain, by->groupGain);
            if (m.share > 0) report.covers.push_back ({ by->number, covered->number, m.lowest, m.highest, m.share });
        }

    std::sort (report.covers.begin(), report.covers.end(), [] (auto& a, auto& b) { return a.share > b.share; });
    findLowClashes (report, heard);
}

/** Only among tracks that carry the low end, which are few. */
void MixAnalysis::findLowClashes (MixReport& report, const std::vector<const Source*>& heard) const
{
    constexpr double leastShare = 0.1, leastSeconds = 0.5;
    constexpr float leastLoss = -0.7f, leastGain = 1.0f;
    const auto tapOf = [] (const Source& s) -> TrackTap& { return static_cast<TrackTap&> (*s.tap); };

    const auto lowEnergy = [&] (const Source& s)
    {
        double sum = 0;
        for (const float x : tapOf (s).lowEnd().samples()) sum += (double) x * x;
        return sum * s.groupGain * s.groupGain;
    };

    std::vector<std::pair<const Source*, double>> low;
    double total = 0;
    for (auto* s : heard) { low.emplace_back (s, lowEnergy (*s)); total += low.back().second; }
    std::erase_if (low, [&] (auto& l) { return l.second < total * leastShare; });
    std::ranges::sort (low, {}, [] (auto& l) { return l.first->number; });

    for (std::size_t i = 0; i < low.size(); ++i)
        for (std::size_t k = i + 1; k < low.size(); ++k)
        {
            const auto &a = *low[i].first, &b = *low[k].first;
            const auto found = dsp::alignmentOf (tapOf (a).lowEnd(), tapOf (b).lowEnd(), a.groupGain, b.groupGain);
            if (found.seconds >= leastSeconds && found.now <= leastLoss && std::max (found.best, found.flipped) - found.now >= leastGain)
                report.lowClashes.push_back ({ a.number, b.number, found.now, found.best, found.delay, found.flipped });
        }

    std::ranges::sort (report.lowClashes, {}, &MixReport::LowClash::now);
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
