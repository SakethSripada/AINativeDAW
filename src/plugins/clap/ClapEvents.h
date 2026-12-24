#pragma once

#include <clap/clap.h>
#include <vector>

namespace daw::plugins::clap
{
/** Events for one call of a plugin. Filling it doesn't allocate once it has its size. */
class EventList
{
public:
    union Event
    {
        clap_event_header header;
        clap_event_note note;
        clap_event_note_expression expression;
        clap_event_param_value param;
        clap_event_midi midi;
        clap_event_midi_sysex sysex;
    };

    EventList()                                     { calls = { this, size, get }; }

    void allocate (std::size_t most)                { events.reserve (most); }
    void clear()                                    { events.clear(); }
    std::size_t space() const                       { return events.capacity() - events.size(); }
    bool isEmpty() const                            { return events.empty(); }
    const clap_input_events* list() const           { return &calls; }

    /** Adds an event of this type, or nothing when it is full. */
    template <class Type>
    void add (Type event, std::uint16_t type, std::uint32_t time)
    {
        if (space() == 0) return;
        event.header = { sizeof (Type), time, CLAP_CORE_EVENT_SPACE_ID, type, 0 };
        Event stored {};
        reinterpret_cast<Type&> (stored) = event;
        events.push_back (stored);
    }

private:
    std::vector<Event> events;
    clap_input_events calls {};

    static std::uint32_t CLAP_ABI size (const clap_input_events* l)                                 { return (std::uint32_t) static_cast<EventList*> (l->ctx)->events.size(); }
    static const clap_event_header* CLAP_ABI get (const clap_input_events* l, std::uint32_t i)      { return &static_cast<EventList*> (l->ctx)->events[i].header; }

    EventList (const EventList&) = delete;
    EventList& operator= (const EventList&) = delete;
};
}
