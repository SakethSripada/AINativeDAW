#include "AgentExports.h"
#include "ai/AllowedFolders.h"

namespace daw::mcp
{
namespace
{
template <class Value>
Status choose (Value& value, const std::string& text, const char* name, std::initializer_list<std::pair<const char*, Value>> options)
{
    if (text.empty()) return Ok {};
    std::string names;

    for (auto& [option, meaning] : options)
    {
        if (text == option) { value = meaning; return Ok {}; }
        names += (names.empty() ? "" : ", ") + std::string (option);
    }

    return Error { std::string (name) + " must be one of " + names };
}

std::string nameOf (const juce::File& file)     { return file.getFullPathName().toStdString(); }
}

Result<std::string> AgentExports::start (const Project& project, const Request& request)
{
    if (folders.empty()) return Error { "the user hasn't let agents export files; they can in Settings, under Agents" };

    ExportOptions options;
    options.file = folders.front().getChildFile (juce::String (juce::CharPointer_UTF8 (request.file.c_str())));
    if (! ai::isInAny (folders, options.file)) return Error { nameOf (options.file) + " isn't in a folder that agents may export to; " + nameOf (folders.front()) + " is one" };
    if (options.file.exists()) return Error { nameOf (options.file) + " exists already; agents can't replace files" };

    if (request.bits) options.bitDepth = *request.bits;
    if (request.kbps) options.bitRate = *request.kbps;
    if (request.rate) options.sampleRate = *request.rate;

    if (request.range)
    {
        const auto at = [&] (int bar) { return project.toTicks ({ bar }); };
        options.range = std::pair (at (request.range->first), at (request.range->end));
    }

    using Files = ExportOptions::Files;
    using Ending = ExportOptions::Ending;
    using Level = ExportOptions::Level;
    if (auto s = choose (options.files, request.files, "files", { { "mix", Files::mix }, { "tracks", Files::tracks }, { "both", Files::both } }); ! s) return s.error();
    if (auto s = choose (options.ending, request.ending, "ending", { { "ring", Ending::ring }, { "cut", Ending::cut }, { "loop", Ending::wrap } }); ! s) return s.error();

    // A loudness is written as a number.
    if (const auto wanted = juce::String (request.level).trim(); wanted.startsWithChar ('-') && wanted.containsAnyOf ("0123456789"))
    {
        options.level = Level::loudness;
        options.loudness = wanted.getFloatValue();
        if (options.loudness < -40 || options.loudness > -5) return Error { "a loudness goes from -40 to -5 LUFS" };
    }
    else if (auto s = choose (options.level, request.level, "level", { { "mixed", Level::asMixed }, { "full", Level::fullPeak }, { "streaming", Level::loudness }, { "headroom", Level::headroom } }); ! s)
    {
        return Error { s.error().message + ", or a loudness in LUFS such as '-14'" };
    }

    if (auto status = exporter.start (project, options); ! status) return status.error();
    return "exporting " + nameOf (options.file) + "; exporting() says when it is done";
}

std::string AgentExports::status() const
{
    if (const auto progress = exporter.progress()) return std::to_string (juce::roundToInt (*progress * 100)) + "% done";
    if (! exporter.latest()) return "nothing is being exported";
    if (! *exporter.latest()) return "the last export failed: " + exporter.latest()->error().message;

    std::string text = "finished, " + juce::String (exporter.seconds(), 1).toStdString() + " s long";
    if (const auto loudness = exporter.loudness()) text += ", " + juce::String (*loudness, 1).toStdString() + " LUFS";
    if (exporter.missingLoudness() >= 0.1f)
        text += ", " + juce::String (exporter.missingLoudness(), 1).toStdString() + " dB short of the target, since louder would take true peaks above -1 dB; a limiter on the master gets closer";
    if (exporter.lacksLoudness()) text += "; there was no loudness to go by, which takes a mix that is long and loud enough, so files were only kept below a true peak of -1 dB";
    for (auto& file : **exporter.latest())
    {
        text += "\n" + nameOf (file);
        for (auto& c : exporter.clipped())
            if (c.file == file) text += " clips: " + juce::String (c.over, 1).toStdString() + " dB over in " + std::to_string (c.places) + (c.places == 1 ? " place" : " places");
    }
    if (! exporter.clipped().empty()) text += "\nexport again with level='headroom' to turn all files down by one amount, to true peaks below -1 dB, or a WAV file with bits=32, which holds everything";
    return text;
}
}
