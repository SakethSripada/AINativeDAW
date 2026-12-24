#include "SliceEdits.h"
#include <algorithm>
#include <charconv>
#include <cmath>

namespace daw::dsp
{
namespace
{
/** A decimal number, all of the text. Written without from_chars for floats, which some standard libraries still lack. */
std::optional<double> readNumber (std::string_view text)
{
    const bool isNegative = text.starts_with ('-');
    if (isNegative || text.starts_with ('+')) text.remove_prefix (1);

    const auto point = text.find ('.');
    const auto whole = text.substr (0, point), fraction = point == std::string_view::npos ? std::string_view {} : text.substr (point + 1);
    const auto isDigits = [] (std::string_view s) { return std::all_of (s.begin(), s.end(), [] (char c) { return c >= '0' && c <= '9'; }); };
    if (whole.empty() || whole.size() > 9 || fraction.size() > 12 || ! isDigits (whole) || ! isDigits (fraction)) return {};

    long long units = 0, parts = 0;
    std::from_chars (whole.data(), whole.data() + whole.size(), units);
    std::from_chars (fraction.data(), fraction.data() + fraction.size(), parts);
    const double value = (double) units + (double) parts / std::pow (10.0, (double) fraction.size());
    return isNegative ? -value : value;
}

/** In steps of a millionth, a small part of a sample if these are seconds, without the zeros at the end. */
std::string print (double value, double step = 1.0e-6)
{
    const long long millionths = std::llround (std::abs (value) / step) * std::llround (step * 1.0e6);
    auto fraction = std::to_string (millionths % 1000000);
    fraction.insert (0, 6 - fraction.size(), '0');
    while (! fraction.empty() && fraction.back() == '0') fraction.pop_back();
    return (value < 0 && millionths > 0 ? "-" : "") + std::to_string (millionths / 1000000) + (fraction.empty() ? "" : "." + fraction);
}

std::string readTweak (std::string_view text, SliceEdits::Tweak& tweak)
{
    while (! text.empty())
    {
        const auto part = text.substr (0, text.find (','));
        text.remove_prefix (std::min (text.size(), part.size() + 1));
        const auto equals = part.find ('=');
        const auto name = part.substr (0, equals);

        if (part == "reverse") { tweak.reverse = true; continue; }

        const auto value = equals == std::string_view::npos ? std::nullopt : readNumber (part.substr (equals + 1));
        const auto within = [&] (double least, double most) { return value && *value >= least && *value <= most; };

        if (name == "pitch" && within (-24, 24))        tweak.semitones = (float) *value;
        else if (name == "gain" && within (-60, 12))    tweak.decibels = (float) *value;
        else if (name == "pan" && within (-100, 100))   tweak.pan = (float) *value * 0.01f;
        else return "'" + std::string (part) + "' is wrong; a slice can have pitch=-24..24, gain=-60..12, pan=-100..100 and reverse";
    }

    return {};
}
}

void SliceEdits::add (double seconds)
{
    const auto isSame = [=] (double s) { return std::abs (s - seconds) <= sameSeconds; };
    std::erase_if (removed, isSame);
    if (std::none_of (added.begin(), added.end(), isSame)) added.push_back (seconds);
}

void SliceEdits::remove (double seconds)
{
    const auto isSame = [=] (double s) { return std::abs (s - seconds) <= sameSeconds; };
    std::erase_if (added, isSame);
    if (std::none_of (removed.begin(), removed.end(), isSame)) removed.push_back (seconds);
}

SliceEdits::Tweak SliceEdits::tweakIn (double start, double end) const
{
    // Like the device, the last one counts.
    for (auto t = tweaks.rbegin(); t != tweaks.rend(); ++t) if (t->seconds >= start && t->seconds < end) return *t;
    return { start };
}

void SliceEdits::setTweak (double start, double end, Tweak tweak)
{
    std::erase_if (tweaks, [&] (auto& t) { return t.seconds >= start && t.seconds < end; });
    if (! tweak.isPlain()) tweaks.push_back (tweak);
}

std::shared_ptr<const SliceEdits> SliceEdits::parse (std::string_view text, std::string& error)
{
    auto edits = std::make_shared<SliceEdits>();

    while (! text.empty())
    {
        if (text.front() == ' ') { text.remove_prefix (1); continue; }
        const auto item = text.substr (0, text.find (' '));
        text.remove_prefix (item.size());

        const auto colon = item.find (':');
        const auto place = readNumber (item.substr (0, colon));
        const bool isCut = item.front() == '+' || item.front() == '-';

        if (! place || isCut != (colon == std::string_view::npos))
        {
            error = "'" + std::string (item) + "' is wrong; write +0.5 to cut at 0.5 seconds, -0.5 to take that cut out, or 0.5:pitch=2,gain=-6,reverse to change the slice there";
            return nullptr;
        }

        if (isCut) (item.front() == '+' ? edits->added : edits->removed).push_back (std::abs (*place));
        else if (error = readTweak (item.substr (colon + 1), edits->tweaks.emplace_back (Tweak { *place })); ! error.empty()) return nullptr;
    }

    if (std::max ({ edits->added.size(), edits->removed.size(), edits->tweaks.size() }) > mostOfEach)
    {
        error = "there can be " + std::to_string (mostOfEach) + " cuts at most, one for each key";
        return nullptr;
    }

    return edits;
}

std::string SliceEdits::toString() const
{
    std::string text;
    const auto add = [&] (const std::string& item) { text += (text.empty() ? "" : " ") + item; };
    for (double cut : added)   add ("+" + print (cut));
    for (double cut : removed) add ("-" + print (cut));

    for (auto& t : tweaks)
    {
        std::string changes;
        const auto change = [&] (const std::string& c) { changes += (changes.empty() ? "" : ",") + c; };
        if (t.semitones != 0) change ("pitch=" + print (t.semitones, 0.001));
        if (t.decibels != 0)  change ("gain=" + print (t.decibels, 0.001));
        if (t.pan != 0)       change ("pan=" + print (t.pan * 100.0, 0.001));
        if (t.reverse)        change ("reverse");
        if (! changes.empty()) add (print (t.seconds) + ":" + changes);
    }

    return text;
}
}
