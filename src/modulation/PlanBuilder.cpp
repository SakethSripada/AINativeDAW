#include "PlanBuilder.h"
#include "model/Ids.h"
#include "model/Patterns.h"

namespace daw::modulation
{
namespace
{
/** Leaves only the first of notes that overlap or touch, lasting as long as all of them. */
std::vector<SongNote> joined (const std::vector<SongNote>& notes)
{
    constexpr double touching = 0.001;
    std::vector<SongNote> result;

    for (auto& note : notes)
        if (! result.empty() && note.start <= result.back().end + touching) result.back().end = std::max (result.back().end, note.end);
        else result.push_back (note);

    return result;
}

class Builder
{
public:
    explicit Builder (te::Edit& e) : edit (e), plan (std::make_unique<Plan> (e.tempoSequence.getInternalSequence())) {}

    /** Returns its place in the plan. */
    std::size_t add (Modulator& m)
    {
        if (const auto known = std::ranges::find (result.modulators, m.itemID); known != result.modulators.end())
            return (std::size_t) (known - result.modulators.begin());

        open.push_back (m.itemID);

        Plan::Source source;
        source.type = m.type();
        source.taps = m.hearing();
        for (auto* p : m.parameters()) source.settings.push_back (settingFor (*p));
        addData (m, source);

        if (m.type() == Type::follower) result.followers.push_back (m.itemID);
        open.pop_back();
        plan->sources.push_back (std::move (source));
        result.modulators.push_back (m.itemID);
        return plan->sources.size() - 1;
    }

    BuiltPlan finish()
    {
        result.plan = std::move (plan);
        return std::move (result);
    }

private:
    te::Edit& edit;
    std::unique_ptr<Plan> plan;
    BuiltPlan result;
    std::vector<te::EditItemID> open;

    Plan::Setting settingFor (devices::DeviceParameter& p)
    {
        Plan::Setting setting;
        setting.value = p.getCurrentExplicitValue();
        setting.range = p.valueRange;
        setting.level = setting.range.convertTo0to1 (setting.value);
        if (! p.info.automatable) return setting;           // though a project from elsewhere may try to move it

        auto& curve = p.getCurve();

        if (! curve.bypass.get())
            for (int i = 0; i < curve.getNumPoints(); ++i)
            {
                const auto point = curve.getPoint (i);
                setting.points.push_back ({ te::toTime (point.time, edit.tempoSequence).inSeconds(), setting.range.convertTo0to1 (setting.range.getRange().clipValue (point.value)), point.curve });
            }

        for (auto& assignment : p.getAssignments())
        {
            auto* source = dynamic_cast<Modulator*> (te::findModifierForID (edit, te::EditItemID::fromProperty (assignment->state, te::IDs::source)).get());

            // Commands refuse loops. A project from elsewhere could still have one.
            if (source != nullptr && std::ranges::count (open, source->itemID) == 0)
                setting.routes.push_back ({ add (*source), assignment->offset, assignment->value, assignment->curve });
        }

        return setting;
    }

    void addData (Modulator& m, Plan::Source& source)
    {
        if (m.usesNotes())
        {
            result.dependsOnNotes = true;
            auto* track = te::findTrackForID (edit, m.sourceTrack());
            auto notes = track != nullptr ? songNotes (*track) : std::vector<SongNote>();
            if (m.type() == Type::envelope && m.parameters()[EnvelopeParameter::retrigger]->getCurrentExplicitValue() < 0.5f) notes = joined (notes);
            if (m.type() == Type::envelope) notes = heldTogether (std::move (notes));
            source.notes = std::make_shared<const std::vector<SongNote>> (std::move (notes));
        }

        if (auto curve = parseCycle (m.state[ids::modulatorCurve].toString().toStdString())) source.curve = std::move (*curve);
        if (auto steps = parseSteps (m.state[ids::modulatorValues].toString().toStdString())) source.steps = std::move (*steps);
    }
};
}

BuiltPlan buildPlan (Modulator& m)
{
    Builder builder (m.edit);
    builder.add (m);
    return builder.finish();
}

std::vector<SongNote> songNotes (te::Track& track)
{
    std::vector<SongNote> notes;
    const auto seconds = [&] (notation::Ticks at) { return track.edit.tempoSequence.toTime (te::BeatPosition::fromBeats (notation::toBeats (at))).inSeconds(); };

    for (auto* channel : Project::channelsOf (track))
        for (auto& note : patterns::notesOn (*channel))
            notes.push_back ({ seconds (note.start), seconds (note.end), (float) note.pitch, (float) note.velocity });

    std::ranges::sort (notes, {}, [] (auto& n) { return std::tuple (n.start, n.pitch); });
    return notes;
}
}
