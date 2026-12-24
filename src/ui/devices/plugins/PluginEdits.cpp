#include "PluginEdits.h"
#include "commands/PluginCommands.h"
#include "commands/Properties.h"
#include "plugins/PluginParameters.h"

namespace daw::ui
{
namespace
{
constexpr int usualLooks = 10, looksWhileWriting = 60;          // in a second

Ref refOf (const te::ExternalPlugin& p)         { return { Kind::device, Project::numberOf (p.state) }; }
float levelOf (const te::AutomatableParameter& p, float value)  { return p.valueRange.convertTo0to1 (value); }
}

PluginEdits::PluginEdits (Workspace& w, te::ExternalPlugin& p) : workspace (w), session (w.session), plugin (p), instance (p.getAudioPluginInstance())
{
    if (instance == nullptr) return;
    remember();
    isSteady = settings.getSize() > 0 && plugin.getSettings() == settings;

    // Many plugins set their parameters again when their window opens.
    ignoreForAWhile();
    instance->addListener (this);
    session.addListener (this);
    startTimerHz (usualLooks);
}

PluginEdits::~PluginEdits()
{
    if (instance == nullptr) return;
    letGo();
    stopTimer();
    session.removeListener (this);
    if (plugin.getAudioPluginInstance() != instance) return;        // it was loaded anew
    instance->removeListener (this);
}

void PluginEdits::remember()
{
    values.clear();
    for (auto* p : plugin.getAutomatableParameters()) values[p->paramID] = p->getCurrentExplicitValue();
    settings = plugin.getSettings();
}

void PluginEdits::ignoreForAWhile()             { ignoredUntil = juce::Time::getMillisecondCounter() + settlingTime; }

/** A plugin can get other parameters while its window is open. Nobody has moved those yet. */
std::vector<te::AutomatableParameter*> PluginEdits::movedParameters() const
{
    std::vector<te::AutomatableParameter*> moved;
    for (auto* p : plugin.getAutomatableParameters())
        if (const auto before = values.find (p->paramID); before != values.end() && std::abs (p->getCurrentExplicitValue() - before->second) > 1.0e-5f) moved.push_back (p);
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

void PluginEdits::audioProcessorParameterChangeGestureBegin (juce::AudioProcessor*, int index)
{
    ++gestures;
    ignoredUntil = 0;                           // this is a person
    lastNews = juce::Time::getMillisecondCounter();
    if (! juce::MessageManager::existsAndIsCurrentThread() || ! canWrite()) return;

    const auto* taken = instance->getParameters()[index];
    for (auto* p : plugin.getAutomatableParameters())
        if (plugins::parameterInPlugin (plugin, *p) == taken && taken != nullptr) hold (*p);
    write();
}

void PluginEdits::audioProcessorParameterChangeGestureEnd (juce::AudioProcessor*, int)
{
    if (gestures > 0) --gestures;
    hasMoved = hasLetGo = true;
    lastNews = juce::Time::getMillisecondCounter();
}

/** Undo, or one of our own controls, changed what the plugin has. */
void PluginEdits::projectChanged (const commands::Step& step)
{
    const Ref device = refOf (plugin);
    if (std::none_of (step.changes.begin(), step.changes.end(), [&] (auto& c) { return c.object == device; })) return;
    if (plugin.getAudioPluginInstance() != instance) return;

    // While a knob is being turned here, somebody else can change another one.
    if (gestures > 0 || hasMoved)
    {
        for (auto* p : movedParameters())
            if (std::any_of (step.changes.begin(), step.changes.end(), [&] (auto& c) { return c.object == device && juce::String (juce::CharPointer_UTF8 (c.property.c_str())).equalsIgnoreCase (p->getParameterName()); }))
                values[p->paramID] = p->getCurrentExplicitValue();
        return;
    }

    remember();
    if (step.isReversal) ignoreForAWhile();
}

//==============================================================================
void PluginEdits::hold (te::AutomatableParameter& p)
{
    if (std::find (held.begin(), held.end(), &p) != held.end()) return;
    const auto property = commands::propertyBehind (session.project(), refOf (plugin), p);
    const auto before = values.find (p.paramID);
    if (! property || ! property->automation || before == values.end()) return;

    if (! writer) { writer.emplace (session.project(), AutomationWriter::Playhead::of (workspace.transport)); startTimerHz (looksWhileWriting); }
    writer->cameFrom ({ refOf (plugin), property->name }, levelOf (p, before->second));

    // The hand takes it where the curve has brought it.
    if (p.isAutomationActive() && p.getCurve().getNumPoints() > 0) p.setParameter (p.getCurrentBaseValue(), juce::dontSendNotification);
    hasLetGo = false;
    p.startRecordingStatus();
    held.push_back (&p);
}

void PluginEdits::write()
{
    std::vector<commands::Session::PropertyValue> now;
    for (auto& p : held)
        if (const auto property = commands::propertyBehind (session.project(), refOf (plugin), *p))
            now.push_back ({ refOf (plugin), property->name, "@" + juce::String (levelOf (*p, p->getCurrentExplicitValue()), 6).toStdString() });

    if (writer) writer->write (now);
}

void PluginEdits::letGo()
{
    for (auto& p : held) p->resetRecordingStatus();
    held.clear();
    writer.reset();
    hasLetGo = false;
    startTimerHz (usualLooks);
}

/** The curves, and the values too, so that undo brings back both. */
Status PluginEdits::drawWritten()
{
    writer->finish();
    const auto done = session.apply (plugin.getName().toStdString() + ": " + held.front()->getParameterName().toStdString() + " automation", "user", [&] (commands::Transaction& t) -> Status
    {
        for (auto& p : held) commands::recordParameter (t, *p, values[p->paramID]);
        return writer->draw (t, true);
    });

    if (! done) return done.error();
    for (auto& p : held) values[p->paramID] = p->getCurrentExplicitValue();
    return Ok {};
}

void PluginEdits::timerCallback()
{
    // Not every plugin says when a hand takes a knob, so moving one is enough.
    if (canWrite() && hasMoved && juce::Time::getMillisecondCounter() >= ignoredUntil)
        if (const auto moved = movedParameters(); moved.size() <= mostKnobs) for (auto* p : moved) hold (*p);

    if (writer)
    {
        if (canWrite()) write();
        if (! canWrite() || (gestures == 0 && (hasLetGo || juce::Time::getMillisecondCounter() - lastNews >= restTime))) finish();
        return;
    }

    if (! hasMoved && ! hasOtherNews) return;
    if (gestures > 0 || juce::Time::getMillisecondCounter() - lastNews < restTime) return;
    finish();
}

void PluginEdits::finish()
{
    if (instance == nullptr || plugin.getAudioPluginInstance() != instance || plugin.getOwnerList() == nullptr) return;

    if (writer)
    {
        if (const auto done = drawWritten(); ! done) return;            // somebody is in the middle of a change, so this waits
        letGo();
        if (movedParameters().empty()) { hasMoved = hasOtherNews = false; return remember(); }
    }

    const bool isTold = hasOtherNews.exchange (false);
    hasMoved = false;

    if (ignoredUntil != 0 && juce::Time::getMillisecondCounter() < ignoredUntil) return remember();

    const Ref device = refOf (plugin);
    const auto moved = movedParameters();
    auto now = plugin.getSettings();

    // Some plugins say that something changed when only a knob moved.
    const bool isMore = moved.size() > mostKnobs || (moved.empty() && isTold);
    if (moved.empty() && ! (isMore && isSteady && now != settings)) { settings = std::move (now); return; }

    const auto done = session.apply (isMore ? "Change " + plugin.getName().toStdString() : plugin.getName().toStdString() + ": " + moved.front()->getParameterName().toStdString(),
                                     "user", [&] (commands::Transaction& t) -> Status
    {
        if (isMore)
        {
            commands::recordPluginSettings (t, device, settings, now);
            t.changed (device, "settings");
            return Ok {};
        }

        for (auto* p : moved)
        {
            auto& parameter = *p;
            const float before = values[p->paramID];
            const auto property = commands::propertyBehind (t.project, device, parameter);
            commands::recordParameter (t, parameter, before);
            const auto textAt = [&] (float position) { return property && property->automation ? property->automation->print (parameter, position) : std::string(); };
            t.changed (device, parameter.getParameterName().toStdString(), textAt (before), textAt (parameter.getCurrentExplicitValue()));
        }

        return Ok {};
    });

    if (! moved.empty() && ! isMore)
        if (const auto property = commands::propertyBehind (session.project(), device, *moved.back())) workspace.touch ({ { device, property->name, {} } });

    // Something else is in the middle of a change, so this waits.
    if (! done) { hasMoved = true; hasOtherNews = isTold; }
}
}
