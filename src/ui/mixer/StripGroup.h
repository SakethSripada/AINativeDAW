#pragma once

#include "ui/mixer/MixerChoices.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace daw::ui
{
class MixerStrip;

/** What strips do together: moving the faders and sends of a selection, swiping over buttons, and
    dragging devices from one to another. */
class StripGroup
{
public:
    virtual ~StripGroup() = default;

    virtual const StripRows& rows() const = 0;
    virtual const MixerChoices& choices() const = 0;
    virtual int firstSend() const = 0;                          // the first row of sends that is in view, in all strips
    virtual void scrollSends (int by) = 0;
    virtual int sendOnFaders() const = 0;                       // the track whose sends the faders set, or 0
    virtual void setSendOnFaders (int receiver) = 0;

    virtual std::vector<int> shownTracks() const = 0;           // from left to right, without those in folded groups
    virtual void beginPress() = 0;                              // a drag that Escape has ended begins again only with the next one
    virtual void beginChange (const juce::String& label) = 0;
    virtual void setLevel (int channel, double db) = 0;         // the other selected strips move as far
    virtual void setPan (int channel, double) = 0;
    virtual void setStereoWidth (int channel, double) = 0;
    virtual void setSend (int from, int to, double db) = 0;     // makes one if there is none, also on the other selected strips
    virtual void endChange (bool shouldKeep) = 0;
    virtual void toggle (MixerStrip&, bool isSolo) = 0;         // every strip that a swipe passes

    /** What a menu of this strip is for: all that are selected, if it is one of them. */
    virtual std::vector<int> tracksWith (int channel) const = 0;

    virtual bool isFolded (int group) const = 0;
    virtual void setFolded (int group, bool) = 0;

    virtual void dragSlot (int device, juce::Point<int> screenPosition) = 0;
    virtual void dropSlot (juce::ModifierKeys) = 0;
    virtual MixerStrip* stripAt (juce::Point<int> screenPosition) = 0;
};
}
