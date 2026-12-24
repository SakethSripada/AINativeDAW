#pragma once

#include "base/Result.h"
#include <string>
#include <string_view>
#include <vector>

namespace daw
{
/** Where the beats are in an audio file that wasn't played to a click, or that doesn't start on one.

    Markers tie places in the file to beats, counted from 1 as musicians do. Between two markers the
    tempo is even; before the first and after the last it goes on as it was next to them. One marker
    alone says where a beat is, and the tempo has to be known. */
class FileBeats
{
public:
    struct Marker
    {
        double seconds = 0, beat = 1;
        bool operator== (const Marker&) const = default;
    };

    explicit FileBeats (double tempo = 120, std::vector<Marker> = {});

    /** Beats from the start of the file, where this is 0. */
    double beatsAt (double seconds) const;
    double secondsAt (double beats) const;

    /** The same for the beats that markers are counted in. */
    double numberAt (double seconds) const                  { return beatsAt (seconds) + numberAtStart; }
    double secondsOfNumber (double number) const            { return secondsAt (number - numberAtStart); }

    /** The tempo over all markers. */
    double tempo() const                                    { return averageTempo; }

    /** Stretches of even tempo. The first starts with the file. */
    struct Part { double seconds = 0, beats = 0, tempo = 120; };
    const std::vector<Part>& parts() const                  { return list; }

    const std::vector<Marker>& markers() const              { return markerList; }

    /** For the same file played backwards. */
    FileBeats reversed (double totalSeconds) const;

private:
    std::vector<Marker> markerList;
    std::vector<Part> list;
    double averageTempo = 120, numberAtStart = 1;
};

/** Reads "0.41s=1 21.05s=33": times in the file and the beats there. Refuses tempos that music doesn't have. */
Result<std::vector<FileBeats::Marker>> parseMarkers (std::string_view);

/** To a hundredth of a millisecond. */
std::string printMarkers (const std::vector<FileBeats::Marker>&);
}
