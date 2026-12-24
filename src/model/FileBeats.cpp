#include "FileBeats.h"
#include <juce_core/juce_core.h>
#include <algorithm>

namespace daw
{
namespace
{
std::string printShort (double value, int decimals)
{
    auto text = juce::String (value, decimals);
    if (text.containsChar ('.')) text = text.trimCharactersAtEnd ("0").trimCharactersAtEnd (".");
    return text.toStdString();
}

std::optional<double> readNumber (std::string_view text)
{
    const juce::String number (text.data(), text.size());
    if (number.isEmpty() || ! number.containsOnly ("-.0123456789") || ! number.containsAnyOf ("0123456789")) return {};
    return number.getDoubleValue();
}
}

FileBeats::FileBeats (double tempo, std::vector<Marker> given) : markerList (std::move (given)), averageTempo (tempo)
{
    if (markerList.empty())
    {
        list.push_back ({ 0, 0, tempo });
        return;
    }

    const auto& first = markerList.front();
    const auto tempoAfter = [&] (std::size_t i) { return 60.0 * (markerList[i + 1].beat - markerList[i].beat) / (markerList[i + 1].seconds - markerList[i].seconds); };
    if (markerList.size() > 1) averageTempo = 60.0 * (markerList.back().beat - first.beat) / (markerList.back().seconds - first.seconds);

    // The first tempo reaches back to the start of the file.
    const double firstTempo = markerList.size() > 1 ? tempoAfter (0) : tempo;
    numberAtStart = first.beat - first.seconds * firstTempo / 60.0;
    list.push_back ({ 0, 0, firstTempo });

    for (std::size_t i = 1; i + 1 < markerList.size(); ++i)
        list.push_back ({ markerList[i].seconds, markerList[i].beat - numberAtStart, tempoAfter (i) });
}

double FileBeats::beatsAt (double seconds) const
{
    const auto after = std::upper_bound (list.begin() + 1, list.end(), seconds, [] (double t, auto& p) { return t < p.seconds; });
    const auto& p = *(after - 1);
    return p.beats + (seconds - p.seconds) * p.tempo / 60.0;
}

double FileBeats::secondsAt (double beats) const
{
    const auto after = std::upper_bound (list.begin() + 1, list.end(), beats, [] (double b, auto& p) { return b < p.beats; });
    const auto& p = *(after - 1);
    return p.seconds + (beats - p.beats) * 60.0 / p.tempo;
}

FileBeats FileBeats::reversed (double total) const
{
    std::vector<Marker> turned;
    for (auto m = markerList.rbegin(); m != markerList.rend(); ++m) turned.push_back ({ total - m->seconds, 1 + markerList.back().beat - m->beat });
    return FileBeats { averageTempo, std::move (turned) };
}

Result<std::vector<FileBeats::Marker>> parseMarkers (std::string_view text)
{
    std::vector<FileBeats::Marker> markers;

    while (! text.empty())
    {
        const auto word = text.substr (0, text.find (' '));
        text.remove_prefix (std::min (text.size(), word.size() + 1));
        if (word.empty()) continue;

        const auto equals = word.find ('=');
        auto time = word.substr (0, equals);
        if (time.ends_with ('s')) time.remove_suffix (1);
        const auto seconds = readNumber (time);
        const auto beat = equals == std::string_view::npos ? std::nullopt : readNumber (word.substr (equals + 1));
        if (! seconds || ! beat || *seconds < 0) return Error { "'" + std::string (word) + "' is not a marker; write a time in the file and its beat, as in 0.41s=1 21.05s=33" };
        markers.push_back ({ *seconds, *beat });
    }

    std::sort (markers.begin(), markers.end(), [] (auto& a, auto& b) { return a.seconds < b.seconds; });

    for (std::size_t i = 1; i < markers.size(); ++i)
    {
        const double tempo = 60.0 * (markers[i].beat - markers[i - 1].beat) / std::max (1.0e-9, markers[i].seconds - markers[i - 1].seconds);
        if (! (tempo >= 10 && tempo <= 1000)) return Error { "between " + printMarkers ({ markers[i - 1], markers[i] }) + " the tempo would be " + printShort (tempo, 1) + "bpm; both numbers have to rise, at 10..1000bpm" };
    }

    return markers;
}

std::string printMarkers (const std::vector<FileBeats::Marker>& markers)
{
    std::string text;
    for (auto& m : markers) text += (text.empty() ? "" : " ") + printShort (m.seconds, 5) + "s=" + printShort (m.beat, 4);
    return text;
}
}
