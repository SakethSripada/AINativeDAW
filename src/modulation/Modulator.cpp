#include "Modulator.h"
#include "model/Ids.h"
#include "modulation/PlanBuilder.h"

namespace daw::modulation
{
namespace
{
const juce::Identifier valuesId { "DAW_VALUES" };

struct Assignment final : te::AutomatableParameter::ModifierAssignment
{
    Assignment (const juce::ValueTree& v, const Modulator& m) : ModifierAssignment (m.edit, v), modulator (m.itemID) {}

    bool isForModifierSource (const te::AutomatableParameter::ModifierSource& source) const override
    {
        const auto* other = dynamic_cast<const Modulator*> (&source);
        return other != nullptr && other->itemID == modulator;
    }

    const te::EditItemID modulator;
};

const TypeInfo& infoOf (const juce::ValueTree& state)
{
    // An unknown type comes from a newer version. As a macro it does nothing until it is moved.
    const auto* found = findType (state[ids::modulatorType].toString().toStdString());
    return found != nullptr ? *found : infoFor (Type::macro);
}

juce::String toString (std::string_view text)       { return { text.data(), text.size() }; }
}

juce::ValueTree Modulator::createState (Type type)
{
    return { te::IDs::DAW_MODULATOR, { { ids::modulatorType, toString (infoFor (type).id) } } };
}

Modulator::Modulator (te::Edit& e, const juce::ValueTree& v)
    : Modifier (e, v), info (infoOf (v)), watcher (ProjectWatcher::of (e))
{
    const auto values = state.getOrCreateChildWithName (valuesId, nullptr);

    for (auto& p : info.parameters)
    {
        const te::AutomatableParameter::Ptr parameter (new devices::DeviceParameter (*this, p, values));
        addAutomatableParameter (parameter);
        parameterList.push_back (static_cast<devices::DeviceParameter*> (parameter.get()));
    }

    watcher->add (*this);
}

Modulator::~Modulator()
{
    watcher->remove (*this);
    notifyListenersOfDeletion();
    deleteAutomatableParameters();
}

void Modulator::initialise()        { update(); }

juce::String Modulator::getName() const
{
    const auto name = state[ids::name].toString();
    return name.isNotEmpty() ? name : toString (info.name);
}

te::Track* Modulator::track() const     { return te::getTrackContainingModifier (edit, const_cast<Modulator*> (this)); }

te::EditItemID Modulator::sourceTrack() const
{
    if (const auto chosen = te::EditItemID::fromProperty (state, te::IDs::source); chosen.isValid()) return chosen;
    const auto* own = track();
    return own != nullptr ? own->itemID : te::EditItemID();
}

bool Modulator::usesNotes() const
{
    const auto startsAtNotes = [this] (int index) { return parameterList[(std::size_t) index]->getCurrentExplicitValue() > 0.5f; };
    return type() == Type::envelope || type() == Type::notes || (type() == Type::lfo && startsAtNotes (LfoParameter::start))
            || (type() == Type::steps && startsAtNotes (StepsParameter::start));
}

//==============================================================================
bool Modulator::noteChange (const Change& change)
{
    if (change.isTempo || (change.hasNotes && dependsOnNotes) || change.modulator == itemID || std::ranges::count (usedModulators, change.modulator) > 0)
        isPlanOld = true;

    return isPlanOld;
}

void Modulator::update()
{
    if (! std::exchange (isPlanOld, false)) return;
    auto built = buildPlan (*this);
    usedModulators = std::move (built.modulators);
    usedFollowers = std::move (built.followers);
    dependsOnNotes = built.dependsOnNotes;
    plan.publish (std::move (built.plan));
}

std::vector<Modulator::Ptr> Modulator::followers() const
{
    std::vector<Ptr> result;

    for (auto id : usedFollowers)
        if (auto* follower = dynamic_cast<Modulator*> (te::findModifierForID (edit, id).get())) result.emplace_back (follower);

    return result;
}

std::shared_ptr<FollowerTap> Modulator::tapFor (te::Plugin& device)
{
    for (auto& [id, tap] : tapList)
        if (id == device.itemID) return tap;

    std::erase_if (tapList, [this] (auto& entry) { return edit.getPluginCache().getPluginFor (entry.first) == nullptr && edit.getMasterVolumePlugin()->itemID != entry.first; });
    tapList.emplace_back (device.itemID, std::make_shared<FollowerTap>());
    taps->list.publish (std::make_unique<FollowerTaps::List> (tapList));
    return tapList.back().second;
}

//==============================================================================
namespace
{
/** Keeps modulators going while the song stands still. */
double secondsSinceStart()
{
    static const double start = juce::Time::getMillisecondCounterHiRes();
    return (juce::Time::getMillisecondCounterHiRes() - start) * 0.001 + 0.001;
}
}

std::optional<float> Modulator::getValueAtEditTime (te::TimePosition time, const te::AutomatableParameter& target)
{
    const Published<Plan>::Reader reader (plan);
    if (reader.get() == nullptr) return 0.0f;

    const auto* plugin = target.getPlugin();
    const bool isMoving = plugin == nullptr || plugin->isSongMoving.load (std::memory_order_relaxed);
    return reader.get()->valueAt ({ time.inSeconds(), isMoving ? 0.0 : secondsSinceStart(), target.getOwnerID() });
}

float Modulator::getCurrentValue()
{
    const Published<Plan>::Reader reader (plan);
    if (reader.get() == nullptr) return 0.0f;

    auto& transport = edit.getTransport();
    return reader.get()->valueAt ({ transport.getPosition().inSeconds(), transport.isPlaying() ? 0.0 : secondsSinceStart(),
                                    tapList.empty() ? te::EditItemID() : tapList.front().first });
}

FollowerSettings Modulator::followerSettingsAt (te::TimePosition time, te::EditItemID device) const
{
    const Published<Plan>::Reader reader (plan);
    return reader.get() != nullptr ? reader.get()->followerSettingsAt ({ time.inSeconds(), 0, device }) : FollowerSettings();
}

te::AutomatableParameter::ModifierAssignment* Modulator::createAssignment (const juce::ValueTree& v)   { return new Assignment (v, *this); }

//==============================================================================
std::vector<Modulator::Ptr> modulatorsIn (const te::Edit& edit)
{
    std::vector<Modulator::Ptr> result;

    for (auto* track : te::getAllTracks (edit))
        if (auto* list = track->getModifierList())
            for (auto* m : list->getModifiers())
                if (auto* modulator = dynamic_cast<Modulator*> (m)) result.emplace_back (modulator);

    return result;
}

std::vector<Modulator::Ptr> modulatorsOf (const te::AutomatableParameter& parameter)
{
    std::vector<Modulator::Ptr> result;

    if (parameter.hasActiveModifierAssignments())
        for (auto* source : parameter.getModifiers())
            if (auto* modulator = dynamic_cast<Modulator*> (source)) result.emplace_back (modulator);

    return result;
}

std::vector<Modulator::Ptr> followersOf (te::Plugin& plugin)
{
    std::vector<Modulator::Ptr> result;

    for (auto* parameter : plugin.getAutomatableParameters())
        for (auto& modulator : modulatorsOf (*parameter))
        {
            modulator->update();
            for (const auto& follower : modulator->followers())
                if (std::ranges::count (result, follower) == 0) result.push_back (follower);
        }

    return result;
}

bool isFollowed (const te::Track& track)
{
    return std::ranges::any_of (modulatorsIn (track.edit), [&] (auto& m) { return m->type() == Type::follower && m->sourceTrack() == track.itemID; });
}

te::EditItemID homeOf (te::Plugin& plugin)
{
    const auto* track = plugin.getOwnerTrack();
    return track != nullptr ? track->itemID : plugin.edit.getMasterTrack()->itemID;
}
}
