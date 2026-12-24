#pragma once

#include "devices/DevicePlugin.h"
#include "modulation/Plan.h"
#include "modulation/ProjectWatcher.h"

namespace daw::modulation
{
/** Moves other settings: an LFO, an envelope, a macro and so on. Which one is a property of its
    state, so there is one engine type for all of them.

    It is worked out from the position in the song rather than from what came before, by a Plan
    that holds a copy of all that matters. */
class Modulator final : public te::Modifier
{
public:
    using Ptr = juce::ReferenceCountedObjectPtr<Modulator>;

    /** The state of a new one. */
    static juce::ValueTree createState (Type);

    Modulator (te::Edit&, const juce::ValueTree&);
    ~Modulator() override;

    Type type() const                                                   { return info.type; }
    const TypeInfo& typeInfo() const                                    { return info; }
    const std::vector<devices::DeviceParameter*>& parameters() const    { return parameterList; }

    /** The track it sits on, or the master. */
    te::Track* track() const;

    /** The track whose sound or notes it follows. */
    te::EditItemID sourceTrack() const;
    bool usesNotes() const;

    //==============================================================================
    /** Something in the project that might matter. */
    struct Change
    {
        bool isTempo = false, hasNotes = false;
        te::EditItemID modulator;               // invalid if none changed
    };

    /** True if the change matters. The next update() then makes a new plan. */
    bool noteChange (const Change&);

    /** Before a graph is built, and when a change is over. */
    void update();

    /** The followers it needs to hear, itself included. */
    std::vector<Ptr> followers() const;

    /** What it hears for one device. The same one for as long as the device exists. */
    std::shared_ptr<FollowerTap> tapFor (te::Plugin&);

    std::shared_ptr<const FollowerTaps> hearing() const                 { return taps; }

    /** Any thread. */
    FollowerSettings followerSettingsAt (te::TimePosition, te::EditItemID device) const;

    //==============================================================================
    /** The plan is made when it is first needed. Those that move this one may not be loaded yet. */
    void initialise() override                                          {}
    juce::String getName() const override;
    juce::String getSelectableDescription() override                    { return getName(); }
    std::optional<float> getValueAtEditTime (te::TimePosition, const te::AutomatableParameter&) override;
    float getCurrentValue() override;
    te::AutomatableParameter::ModifierAssignment* createAssignment (const juce::ValueTree&) override;

private:
    const TypeInfo& info;
    std::vector<devices::DeviceParameter*> parameterList;
    const std::shared_ptr<ProjectWatcher> watcher;

    Published<Plan> plan;
    bool isPlanOld = true;
    std::vector<te::EditItemID> usedModulators, usedFollowers;
    bool dependsOnNotes = false;

    const std::shared_ptr<FollowerTaps> taps = std::make_shared<FollowerTaps>();
    FollowerTaps::List tapList;
};

/** All modulators in the project. */
std::vector<Modulator::Ptr> modulatorsIn (const te::Edit&);

/** Those that move a parameter directly. */
std::vector<Modulator::Ptr> modulatorsOf (const te::AutomatableParameter&);

/** Those that have to be heard in front of a device, because they move it. */
std::vector<Modulator::Ptr> followersOf (te::Plugin&);

/** True if a follower listens to the track. */
bool isFollowed (const te::Track&);

/** The track or master whose chain the device is in. */
te::EditItemID homeOf (te::Plugin&);
}
