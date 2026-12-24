#include "WindowServices.h"

namespace daw::ui
{
WindowServices& servicesOf (juce::Component& c)
{
    static WindowServices none;
    for (auto* at = &c; at != nullptr; at = at->getParentComponent())
        if (auto* services = dynamic_cast<WindowServices*> (at)) return *services;
    return none;
}
}
