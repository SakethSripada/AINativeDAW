#pragma once

#include "model/Project.h"

/** Knobs and faders of a MIDI controller that move something in the song. Links of a project are saved with it
    and can be undone. Links that go for all projects name a kind of thing, which is then looked for on the track
    being worked on. Message thread only. */
namespace daw::controls
{
/** A knob as it reports itself. */
struct Knob
{
    int number = 0;                                     // of the controller, 0 to 127
    int channel = 0;                                    // 1 to 16, or 0 for any

    bool hears (int cc, int onChannel) const            { return cc == number && (channel == 0 || channel == onChannel); }
    bool operator== (const Knob&) const = default;
};

struct Link
{
    Knob knob;
    Ref target;                                         // in this project
    std::string property;

    bool operator== (const Link&) const = default;
};

std::vector<Link> linksOf (const Project&);

/** A thing has one knob, and a knob can move several things. */
void connect (Project&, const Link&);
void disconnect (Project&, Ref target, const std::string& property);

//==============================================================================
/** For all projects: "vol", "pan", "master.vol", "macro 1", or a setting of the first device of a type, "filter.cutoff". */
struct GeneralLink
{
    Knob knob;
    std::string what;

    bool operator== (const GeneralLink&) const = default;
};

juce::File generalLinksFile (te::Engine&);
std::vector<GeneralLink> generalLinks (te::Engine&);
Status setGeneralLinks (te::Engine&, const std::vector<GeneralLink>&);

/** "cc74", or "cc74 channel 2". */
std::string describe (const Knob&);
}
