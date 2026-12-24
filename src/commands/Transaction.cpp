#include "Transaction.h"
#include "base/Text.h"
#include "devices/DevicePlugin.h"

namespace daw::commands
{
namespace
{
class ParameterChange final : public juce::UndoableAction
{
public:
    ParameterChange (te::AutomatableParameter& p, float oldValue, float newValue)
        : edit (p.getEdit()), owner (p.getOwnerID()), parameter (p.paramID), before (oldValue), after (newValue) {}

    bool perform() override             { return apply (after); }
    bool undo() override                { return apply (before); }
    int getSizeInUnits() override       { return 1; }

private:
    te::Edit& edit;
    te::EditItemID owner;               // looked up each time: undoing a delete makes a new plugin object
    juce::String parameter;
    float before, after;

    bool apply (float value)
    {
        const auto plugin = edit.getMasterVolumePlugin()->itemID == owner ? te::Plugin::Ptr (edit.getMasterVolumePlugin())
                                                                         : edit.getPluginCache().getPluginFor (owner);
        const auto modulator = plugin == nullptr ? te::findModifierForID (edit, owner) : te::Modifier::Ptr();
        const auto target = plugin != nullptr ? plugin->getAutomatableParameterByID (parameter)
                          : modulator != nullptr ? modulator->getAutomatableParameterByID (parameter) : nullptr;

        if (target == nullptr)
            return false;

        target->setParameter (value, juce::sendNotificationSync);
        if (auto* own = dynamic_cast<devices::DeviceParameter*> (target.get())) own->saveOnlyIfDifferent();
        return true;
    }
};
}

Change Change::reversed() const
{
    auto c = *this;
    std::swap (c.before, c.after);
    if (type == Type::added)   { c.type = Type::removed; std::swap (c.before, c.after); }
    if (type == Type::removed) { c.type = Type::added;   std::swap (c.before, c.after); }
    return c;
}

std::string Change::toString() const
{
    const auto name = object.toString();
    if (type == Type::added)    return "+ " + name + " " + quoteText (after);
    if (type == Type::removed)  return "- " + name + " " + quoteText (after);
    if (before.empty() && after.empty()) return name + "." + property;
    return name + "." + property + " " + quoteUnlessWord (before) + " > " + quoteUnlessWord (after);
}

void Transaction::added (Ref ref)       { changeList.push_back ({ Change::Type::added, ref, {}, {}, project.nameOf (ref), part }); }

void Transaction::removed (Ref ref)
{
    // Undoing the removal makes new plugins from the project, so it must hold their latest settings.
    if (ref.kind == Kind::device)
        if (auto* device = project.device (ref.number)) device->flushPluginStateToValueTree();

    if (ref.kind == Kind::track)
        if (auto* track = project.track (ref.number))
            for (auto* plugin : te::getAllPlugins (project.edit(), false))
                if (auto* owner = plugin->getOwnerTrack(); owner != nullptr && (owner == track || owner->isAChildOf (*track)))
                    plugin->flushPluginStateToValueTree();

    changeList.push_back ({ Change::Type::removed, ref, {}, {}, project.nameOf (ref), part });
}

void Transaction::changed (Ref ref, std::string property, std::string before, std::string after)
{
    changeList.push_back ({ Change::Type::changed, ref, std::move (property), std::move (before), std::move (after), part });
}

void Transaction::notice (std::string text)     { noticeList.push_back (std::move (text)); }

void Transaction::madeFile (juce::File file)                     { files.push_back (std::move (file)); }
void Transaction::deleteFiles() const                           { for (auto& file : files) file.deleteFile(); }
void Transaction::whenDone (std::function<Status()> work)       { lastWork.push_back (std::move (work)); }

Status Transaction::finish() const
{
    if (project.isCopyForChecking()) return Ok {};
    for (auto& work : lastWork) if (auto status = work(); ! status) return status;
    return Ok {};
}

void setParameter (Transaction& t, te::AutomatableParameter& parameter, float value)
{
    value = parameter.snapToState (parameter.getValueRange().clipValue (value));

    if (value != parameter.getCurrentExplicitValue())
        t.project.undo().perform (new ParameterChange (parameter, parameter.getCurrentExplicitValue(), value));
}

void recordParameter (Transaction& t, te::AutomatableParameter& parameter, float before)
{
    t.project.undo().perform (new ParameterChange (parameter, before, parameter.getCurrentExplicitValue()));
}
}
