#pragma once

#include "commands/Registry.h"

namespace daw::commands
{
struct DevicePrintNotes
{
    static constexpr std::string_view id = "device.printNotes";
    static constexpr std::string_view doc = "Write what a note effect plays into the patterns of its track, and switch it off. It and the note effects before it are used as they are set now.";
    static constexpr std::string_view example = "k = track.add('Keys'); d = device.add(k, 'arp'); clip.add(k, at=1, notes='[C4 E4 G4]@1:4'); device.printNotes(d)";

    struct Args { DeviceRef device; };
    using Out = Ok;

    static constexpr auto args = std::tuple { arg ("device", &Args::device, "Note effect, such as an arpeggiator") };

    static Result<Out> run (Transaction&, const Args&);
};

void addPrintNotesCommand (Registry&);
}
