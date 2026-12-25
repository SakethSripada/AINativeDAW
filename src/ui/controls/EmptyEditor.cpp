#include "EmptyEditor.h"
#include "commands/TrackSound.h"
#include "ui/support/WindowServices.h"

namespace daw::ui
{
void showEmpty (EmptyState& empty, Workspace& w, const TrackItem& track)
{
    using Kind = commands::TrackKind;
    const auto* t = w.session.project().track (track.number);

    switch (t != nullptr ? commands::kindOf (w.session.project(), *t) : Kind::empty)
    {
        case Kind::group:       return empty.show ("Group");
        case Kind::returns:     return empty.show ("Return track");
        case Kind::audio:       return empty.show ("No clip");
        case Kind::drums:
        case Kind::melodic:
        case Kind::empty:       break;
    }

    empty.show ("No sound", "Choose a sound", [&empty, number = track.number]
    {
        servicesOf (empty).pick ({ .what = PickerRequest::What::changeSound, .track = number, .from = empty.getScreenBounds() });
    });
}
}
