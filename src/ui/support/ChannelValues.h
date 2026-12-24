#pragma once

#include "ui/support/Workspace.h"

namespace daw::ui
{
/** The fader and pan of a channel as they are heard: where they were set, or where automation has them now. */
struct ChannelValues
{
    double volume = 0.0, pan = 0.0;                     // decibels, and -100 to 100
    bool hasLevelCurve = false, hasPanCurve = false;

    static ChannelValues now (const Workspace&, int channel);
    bool operator== (const ChannelValues&) const = default;
};
}
