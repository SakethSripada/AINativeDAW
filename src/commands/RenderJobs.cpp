#include "RenderJobs.h"
#include "engine/ProjectFile.h"
#include "model/Ids.h"

namespace daw::commands
{
namespace
{
/** Everything about a track that is heard before its fader, or also the fader. What a view shows of it doesn't count,
    nor do the tracks in a group, which are looked at themselves. */
juce::String soundOf (const juce::ValueTree& track, bool withFader)
{
    juce::StringArray devices, others;

    for (auto child : track)
        if (! te::TrackList::isTrack (child) && (withFader || child[te::IDs::type].toString() != te::VolumeAndPanPlugin::xmlTypeName))
            (child.hasType (te::IDs::PLUGIN) ? devices : others).add (child.toXmlString (juce::XmlElement::TextFormat().singleLine().withoutHeader()));

    others.sort (false);                                    // the engine puts clips in order when it finds the time
    return devices.joinIntoString ("\n") + others.joinIntoString ("\n");
}

void findTracks (const juce::ValueTree& tree, const std::function<void (const juce::ValueTree&)>& found)
{
    for (auto child : tree)
        if (te::TrackList::isTrack (child)) { found (child); findTracks (child, found); }
}
}

RenderJobs::RenderJobs (Session& s) : Thread ("Rendering"), session (s) {}

RenderJobs::~RenderJobs()
{
    // The render sometimes waits for the message thread. Being told to exit ends that wait.
    cancel();
    stopThread (-1);
    if (job != nullptr) for (auto& order : job->renders->orders) order.sound.file.deleteFile();
}

/** What each order depends on, in the project as it is now. */
std::vector<std::string> RenderJobs::states() const
{
    [[maybe_unused]] const auto first = projectfile::capture (session.project());        // the engine writes notes of its own into it the first time
    const auto state = projectfile::capture (session.project()).state;
    std::vector<std::string> result;

    for (auto& order : job->renders->orders)
    {
        juce::MemoryOutputStream text;
        text << state.getChildWithName (te::IDs::TEMPOSEQUENCE).toXmlString (juce::XmlElement::TextFormat().singleLine().withoutHeader());
        findTracks (state, [&] (auto& track) { if (std::ranges::find (order.tracks, Project::numberOf (track)) != order.tracks.end()) text << soundOf (track, std::ranges::find (order.neutral, Project::numberOf (track)) == order.neutral.end()); });
        result.push_back (text.toString().toStdString());
    }

    return result;
}

bool RenderJobs::isNeededFor (const std::string& script)
{
    const auto names = { "clip.bounce", "track.render", "audio.split", ".frozen" };
    return std::ranges::any_of (names, [&] (auto* name) { return script.find (name) != std::string::npos; });
}

Status RenderJobs::start (const std::string& script, const Session::ScriptOptions& options, Done done)
{
    if (isBusy()) return Error { "'" + label() + "' is still being rendered; wait for it or cancel it" };

    auto next = std::make_unique<Job> (Job { script, options, std::move (done), std::make_shared<Renders>(), {}, Ok {} });
    auto trying = options;
    trying.mode = Session::Mode::check;
    trying.renders = next->renders.get();
    if (const auto tried = session.run (script, trying); ! tried) return tried.error();

    if (next->renders->orders.empty())
    {
        const auto outcome = session.run (script, options);
        if (! outcome) return outcome.error();
        next->done (outcome);
        return Ok {};
    }

    job = std::move (next);
    job->before = states();
    isCanceled = isOver = false;
    ordersDone = 0;
    orderProgress = 0;
    startThread();
    startTimer (50);
    return Ok {};
}

float RenderJobs::progress() const
{
    return job != nullptr ? juce::jlimit (0.0f, 1.0f, ((float) ordersDone + orderProgress) / (float) job->renders->orders.size()) : 0.0f;
}

std::string RenderJobs::status() const
{
    return isBusy() ? "rendering '" + label() + "', " + std::to_string (juce::roundToInt (progress() * 100.0f)) + "% done" : last;
}

void RenderJobs::run()
{
    for (auto& order : job->renders->orders)
    {
        job->outcome = order.work (isCanceled, orderProgress, order.sound);
        if (! job->outcome || isCanceled) break;
        orderProgress = 0;
        ++ordersDone;
    }

    isOver = true;
}

/** Someone who drags something is let finish first. */
void RenderJobs::timerCallback()
{
    if (! isOver || session.isInGesture()) return;
    stopTimer();
    stopThread (-1);
    finish();
}

void RenderJobs::finish()
{
    auto outcome = [&]() -> Result<Session::Outcome>
    {
        if (isCanceled) return Error { "'" + label() + "' was canceled" };
        if (! job->outcome) return job->outcome.error();
        if (states() != job->before) return Error { "the tracks have changed while '" + label() + "' was rendered, so nothing was done; do it again" };
        auto options = job->options;
        options.renders = job->renders.get();
        job->renders->handOut();
        return session.run (job->script, options);
    }();

    if (! outcome) for (auto& order : job->renders->orders) order.sound.file.deleteFile();
    last = outcome ? "finished: " + outcome->toString() : "failed: " + outcome.error().message;

    // Whoever is told may start another.
    const auto over = std::move (job);
    if (onOver) onOver (over->options.label, outcome);
    over->done (outcome);
}
}
