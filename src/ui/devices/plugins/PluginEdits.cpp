#include "PluginEdits.h"
#include "commands/PluginCommands.h"
#include "commands/Properties.h"

namespace daw::ui
{
PluginEdits::PluginEdits (commands::Session& s, te::ExternalPlugin& p) : session (s), plugin (p), instance (p.getAudioPluginInstance())
{
    if (instance == nullptr) return;
    remember();
    isSteady = settings.getSize() > 0 && commands::settingsOf (plugin) == settings;

    // Many plugins set their parameters again when their window opens.
    ignoreForAWhile();
    instance->addListener (this);
    session.addListener (this);
    startTimerHz (10);
}

PluginEdits::~PluginEdits()
{
    if (instance == nullptr) return;
    stopTimer();
    session.removeListener (this);
    if (plugin.getAudioPluginInstance() != instance) return;        // it was loaded anew
    instance->removeListener (this);
}

void PluginEdits::remember()
{
    values.clear();
    for (auto* p : plugin.getAutomatableParameters()) values.push_back (p->getCurrentExplicitValue());
    settings = commands::settingsOf (plugin);
}

void PluginEdits::ignoreForAWhile()             { ignoredUntil = juce::Time::getMillisecondCounter() + settlingTime; }

std::vector<int> PluginEdits::movedParameters() const
{
    std::vector<int> moved;
    const auto parameters = plugin.getAutomatableParameters();
    for (int i = 0; i < std::min ((int) values.size(), parameters.size()); ++i)
        if (std::abs (parameters[i]->getCurrentExplicitValue() - values[(std::size_t) i]) > 1.0e-5f) moved.push_back (i);
    return moved;
}

//==============================================================================
void PluginEdits::audioProcessorParameterChanged (juce::AudioProcessor*, int, float)
{
    hasMoved = true;
    lastNews = juce::Time::getMillisecondCounter();
}

void PluginEdits::audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails& details)
{
    if (details.latencyChanged && ! details.programChanged && ! details.nonParameterStateChanged) return;
    hasOtherNews = true;
    lastNews = juce::Time::getMillisecondCounter();
}

void PluginEdits::audioProcessorParameterChangeGestureBegin (juce::AudioProcessor*, int)
{
    ++gestures;
    ignoredUntil = 0;                           // this is a person
    lastNews = juce::Time::getMillisecondCounter();
}

void PluginEdits::audioProcessorParameterChangeGestureEnd (juce::AudioProcessor*, int)
{
    if (gestures > 0) --gestures;
    hasMoved = true;
    lastNews = juce::Time::getMillisecondCounter();
}

/** Undo, or one of our own controls, changed what the plugin has. */
void PluginEdits::projectChanged (const commands::Step& step)
{
    const Ref device { Kind::device, Project::numberOf (plugin.state) };
    if (std::none_of (step.changes.begin(), step.changes.end(), [&] (auto& c) { return c.object == device; })) return;
    if (plugin.getAudioPluginInstance() != instance) return;
    remember();
    if (step.isReversal) ignoreForAWhile();
}

void PluginEdits::timerCallback()
{
    if (! hasMoved && ! hasOtherNews) return;
    if (gestures > 0 || juce::Time::getMillisecondCounter() - lastNews < restTime) return;
    finish();
}

void PluginEdits::finish()
{
    if (instance == nullptr || plugin.getAudioPluginInstance() != instance || plugin.getOwnerList() == nullptr) return;
    const bool isTold = hasOtherNews.exchange (false);
    hasMoved = false;

    if (ignoredUntil != 0 && juce::Time::getMillisecondCounter() < ignoredUntil) return remember();

    const Ref device { Kind::device, Project::numberOf (plugin.state) };
    const auto moved = movedParameters();
    auto now = commands::settingsOf (plugin);

    // Some plugins say that something changed when only a knob moved.
    const bool isMore = moved.size() > mostKnobs || (moved.empty() && isTold);
    if (moved.empty() && ! (isMore && isSteady && now != settings)) { settings = std::move (now); return; }

    const auto done = session.apply (isMore ? "Change " + plugin.getName().toStdString() : plugin.getName().toStdString() + ": " + plugin.getAutomatableParameters()[moved.front()]->getParameterName().toStdString(),
                                     "user", [&] (commands::Transaction& t) -> Status
    {
        if (isMore)
        {
            commands::recordPluginSettings (t, device, settings, now);
            t.changed (device, "settings");
            return Ok {};
        }

        for (int i : moved)
        {
            auto& parameter = *plugin.getAutomatableParameters()[i];
            const auto property = commands::propertyBehind (t.project, device, parameter);
            commands::recordParameter (t, parameter, values[(std::size_t) i]);
            const auto textAt = [&] (float position) { return property && property->automation ? property->automation->print (parameter, position) : std::string(); };
            t.changed (device, parameter.getParameterName().toStdString(), textAt (values[(std::size_t) i]), textAt (parameter.getCurrentExplicitValue()));
        }

        return Ok {};
    });

    // Something else is in the middle of a change, so this waits.
    if (! done) { hasMoved = true; hasOtherNews = isTold; }
}
}
