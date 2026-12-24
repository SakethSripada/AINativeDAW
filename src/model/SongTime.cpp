#include "SongTime.h"
#include "model/ClipTakes.h"

namespace daw::songtime
{
namespace
{
constexpr float staysUntilNext = 1.0f, straight = 0.0f;

/** Makes these the only nodes of their type, as one change of the project. The song never is
    without any on the way, which the engine couldn't stand. */
void replaceNodes (Project& project, const juce::Identifier& type, const std::vector<juce::ValueTree>& wanted)
{
    auto& sequence = project.edit().tempoSequence;
    auto parent = sequence.getState();
    auto* undo = &project.undo();
    std::vector<juce::ValueTree> present;
    for (auto node : parent) if (node.hasType (type)) present.push_back (node);

    for (std::size_t i = 0; i < std::max (present.size(), wanted.size()); ++i)
    {
        if (i >= wanted.size())       parent.removeChild (present[i], undo);
        else if (i >= present.size()) parent.appendChild (wanted[i], undo);
        else                          present[i].copyPropertiesFrom (wanted[i], undo);
    }

    sequence.updateTempoData();
}

/** Puts everything in the song back on its beats after the way from beats to times has changed. */
class ContentOnBeats
{
public:
    explicit ContentOnBeats (Project& p) : project (p), clipList (clips::all (p))
    {
        engineItems.savePreChangeState (project.edit());

        for (auto& c : clipList)
        {
            readings.push_back (c.audio != nullptr ? std::optional (audioclips::placeOf (*c.audio)) : std::nullopt);
            alignments.push_back (c.audio != nullptr ? takes::alignmentOf (*c.audio) : takes::Alignment());
        }
    }

    void restore()
    {
        engineItems.remapEdit (project.edit());         // automation and the loop; it isn't exact for clips

        for (std::size_t i = 0; i < clipList.size(); ++i)
        {
            const auto& c = clipList[i];
            if (! readings[i]) { patterns::setPosition (project, c.notes, c.start, c.length, c.notes.offset); continue; }
            audioclips::put (*c.audio, c.start, *readings[i]);
            takes::realign (project, *c.audio, alignments[i]);
        }
    }

private:
    Project& project;
    te::EditTimecodeRemapperSnapshot engineItems;
    std::vector<clips::Clip> clipList;
    std::vector<std::optional<audioclips::Place>> readings;
    std::vector<takes::Alignment> alignments;
};
}

std::vector<TempoChange> temposOf (const te::Edit& edit)
{
    std::vector<TempoChange> result;

    for (auto* t : edit.tempoSequence.getTempos())
        result.push_back ({ notation::fromBeats (t->startBeatNumber.get().inBeats()), t->bpm.get(), std::abs (t->curve.get()) < 1.0f });

    result.back().glides = false;
    return result;
}

bool hasOneTempo (const te::Edit& edit)                 { return edit.tempoSequence.getNumTempos() == 1; }

double tempoAt (const te::Edit& edit, Ticks t)          { return tempoAt (temposOf (edit), t); }

double tempoAt (const std::vector<TempoChange>& tempos, Ticks t)
{
    const auto after = std::upper_bound (tempos.begin() + 1, tempos.end(), t, [] (Ticks at, auto& c) { return at < c.at; });
    const auto& now = *(after - 1);
    if (! now.glides || after == tempos.end()) return now.bpm;
    return now.bpm + (after->bpm - now.bpm) * (double) (t - now.at) / (double) (after->at - now.at);
}

void cutAt (std::vector<TempoChange>& tempos, Ticks at)
{
    const auto next = std::ranges::lower_bound (tempos, at, {}, &TempoChange::at);
    if (next == tempos.begin()) return;
    const auto before = *(next - 1);
    const bool isThere = next != tempos.end() && next->at == at;
    const double bpm = isThere ? next->bpm : tempoAt (tempos, at);
    std::vector<TempoChange> added;
    if (before.glides && before.at < at - 1) added.push_back ({ at - 1, bpm });
    if (! isThere) added.push_back ({ at, bpm, before.glides });
    tempos.insert (next, added.begin(), added.end());
}

Status checkCanSetTempos (const Project& project)
{
    if (project.edit().getTransport().isRecording()) return Error { "the tempo can't change during a recording; stop it first" };
    return Ok {};
}

Status setTempos (Project& project, std::vector<TempoChange> wanted)
{
    std::stable_sort (wanted.begin(), wanted.end(), [] (auto& a, auto& b) { return a.at < b.at; });
    if (wanted.empty()) wanted.push_back ({});
    wanted.front().at = 0;
    wanted.back().glides = false;
    if (wanted == temposOf (project.edit())) return Ok {};
    if (auto status = checkCanSetTempos (project); ! status) return status;

    std::vector<juce::ValueTree> nodes;
    for (auto& t : wanted)
        nodes.push_back (te::TempoSetting::create (te::BeatPosition::fromBeats (notation::toBeats (t.at)),
                                                   juce::jlimit (te::TempoSetting::minBPM, te::TempoSetting::maxBPM, t.bpm), t.glides ? straight : staysUntilNext));

    ContentOnBeats content (project);
    replaceNodes (project, te::IDs::TEMPO, nodes);
    content.restore();
    return Ok {};
}

notation::BarMap barsOf (const te::Edit& edit)
{
    std::vector<notation::BarMap::Change> changes;
    double lastBeat = 0;

    for (auto* sig : edit.tempoSequence.getTimeSigs())
    {
        const double beat = sig->startBeatNumber.get().inBeats();
        const int bars = changes.empty() ? 0 : (int) std::llround ((beat - lastBeat) / notation::toBeats (changes.back().meter.bar()));
        changes.push_back ({ changes.empty() ? 1 : changes.back().bar + bars, { sig->numerator.get(), sig->denominator.get() } });
        lastBeat = beat;
    }

    return notation::BarMap (std::move (changes));
}

void setMeters (Project& project, const notation::BarMap& bars)
{
    std::vector<juce::ValueTree> nodes;
    for (auto& c : bars.changes())
        nodes.push_back (te::createValueTree (te::IDs::TIMESIG, te::IDs::startBeat, notation::toBeats (c.start),
                                              te::IDs::numerator, c.meter.top, te::IDs::denominator, c.meter.bottom));

    replaceNodes (project, te::IDs::TIMESIG, nodes);
}

te::TimePosition toTime (const te::Edit& edit, Ticks t)
{
    return edit.tempoSequence.toTime (te::BeatPosition::fromBeats (notation::toBeats (t)));
}

Ticks toTicks (const te::Edit& edit, te::TimePosition t)
{
    return notation::fromBeats (edit.tempoSequence.toBeats (t).inBeats());
}

te::TimeRange toTimeRange (const te::Edit& edit, Ticks start, Ticks length)
{
    // A clip that starts with a new tempo has to be past the change, also after its time was
    // written to a file and read again. This is far less than a sample.
    const bool startsWithChange = start > 0 && std::ranges::any_of (edit.tempoSequence.getTempos(), [&] (auto* t) { return notation::fromBeats (t->startBeatNumber.get().inBeats()) == start; });
    return { toTime (edit, start) + te::TimeDuration::fromSeconds (startsWithChange ? 1.0e-8 : 0.0), toTime (edit, start + length) };
}

te::TimeDuration offsetTime (const te::Edit& edit, te::TimePosition clipStart, double beats)
{
    return clipStart - edit.tempoSequence.toTime (edit.tempoSequence.toBeats (clipStart) - te::BeatDuration::fromBeats (beats));
}
}
