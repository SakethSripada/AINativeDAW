#include "SoundFont.h"
#include "SoundFontModulation.h"
#include "sampled/SfzText.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <map>
#include <optional>
#include <set>

namespace daw::sampled
{
namespace
{
constexpr std::size_t largestFile = (std::size_t) 1 << 30, mostRegions = 200000;

/** Settings of a zone by their number in the format. */
enum Generator
{
    startOffset, endOffset, loopStartOffset, loopEndOffset, startCoarse, modLfoToPitch, vibLfoToPitch, modEnvToPitch, filterFrequency, filterQ,
    modLfoToFilter, modEnvToFilter, endCoarse, modLfoToVolume, pan = 17, modLfoDelay = 21, modLfoFrequency, vibLfoDelay, vibLfoFrequency,
    modDelay, modAttack, modHold, modDecay, modSustain, modRelease, volDelay = 33, volAttack, volHold, volDecay, volSustain, volRelease, keyToHold, keyToDecay,
    instrument = 41, keyRange = 43, velocityRange, loopStartCoarse, fixedKey, fixedVelocity, attenuation, loopEndCoarse = 50, coarseTune, fineTune, sampleId,
    sampleModes, scaleTuning = 56, exclusiveClass, rootKey, numGenerators = 61
};

/** Reads little-endian numbers, and zeros past the end. */
struct Bytes
{
    std::string_view data;

    unsigned at (std::size_t place, int size) const
    {
        unsigned value = 0;
        for (int i = 0; i < size; ++i)
            if (place + (std::size_t) i < data.size()) value |= (unsigned) (unsigned char) data[place + (std::size_t) i] << (8 * i);
        return value;
    }

    std::string text (std::size_t place, std::size_t size) const
    {
        const auto part = place < data.size() ? data.substr (place, size) : std::string_view();
        return std::string (part.substr (0, part.find ('\0')));
    }
};

/** What a zone sets. A preset's settings are added to those of the instruments it plays. */
struct Zone
{
    std::array<std::optional<int>, numGenerators> values;
    FontModulators modulators;

    int get (Generator g, int otherwise) const          { return values[g].value_or (otherwise); }
    int low (Generator g) const                         { return values[g] ? *values[g] & 0xff : 0; }
    int high (Generator g) const                        { return values[g] ? std::min (127, (*values[g] >> 8) & 0xff) : 127; }
};

double secondsOf (int timecents)                        { return timecents <= -12000 ? 0.0 : std::min (100.0, std::exp2 (timecents / 1200.0)); }

std::string number (double value)
{
    char text[40];
    std::snprintf (text, sizeof (text), "%.4f", value);
    std::string result (text);
    std::replace (result.begin(), result.end(), ',', '.');
    while (result.ends_with ('0')) result.pop_back();
    if (result.ends_with ('.')) result.pop_back();
    return result;
}

class Font
{
public:
    Status open (std::string_view file);
    Status convert (PackWriter&);
    int count() const                                   { return numSounds; }

private:
    struct Sample
    {
        std::string file;                               // empty until it is used
        std::size_t start = 0, end = 0, loopStart = 0, loopEnd = 0;
        int rate = 0, key = 60, correction = 0;
        bool isCompressed = false;
    };

    std::map<std::string, Bytes, std::less<>> chunks;
    std::vector<Sample> samples;
    std::size_t numRegions = 0;
    int numSounds = 0;

    void readChunks (std::string_view, int depth);
    std::vector<Zone> zones (bool isPreset, std::size_t first, std::size_t end) const;
    static double quietness (const Zone& instrument, const Zone& preset, int key, int velocity);
    static std::string levelByVelocity (const Zone& instrument, const Zone& preset);
    std::string regions (const Zone& instrument, const Zone& preset, const Sample&) const;
    std::string region (const Zone& instrument, const Zone& preset, const Sample&, int lowVelocity, int highVelocity) const;
    Status use (PackWriter&, std::size_t sample);
    Result<std::string> preset (PackWriter&, std::size_t first, std::size_t end);
};

void Font::readChunks (std::string_view data, int depth)
{
    for (std::size_t at = 0; at + 8 <= data.size();)
    {
        const std::string name (data.substr (at, 4));
        const auto size = (std::size_t) Bytes { data }.at (at + 4, 4);
        const auto content = data.substr (at + 8, size);

        if (name == "LIST" && depth < 2 && content.size() > 4) readChunks (content.substr (4), depth + 1);
        else chunks.try_emplace (name, Bytes { content });
        at += 8 + content.size() + (content.size() & 1);
    }
}

Status Font::open (std::string_view file)
{
    if (file.substr (0, 4) != "RIFF" || file.size() < 12 || file.substr (8, 4) != "sfbk") return Error { "it isn't a SoundFont" };
    readChunks (file.substr (12), 0);
    for (auto name : { "smpl", "phdr", "pbag", "pgen", "inst", "ibag", "igen", "shdr" })
        if (! chunks.contains (name)) return Error { "a part of it is missing" };

    const auto headers = chunks["shdr"];
    const auto available = chunks["smpl"].data.size();

    for (std::size_t at = 0; at + 46 <= headers.data.size(); at += 46)
    {
        Sample s;
        s.start = headers.at (at + 20, 4);
        s.end = headers.at (at + 24, 4);
        s.loopStart = headers.at (at + 28, 4);
        s.loopEnd = headers.at (at + 32, 4);
        s.rate = (int) headers.at (at + 36, 4);
        s.key = (int) headers.at (at + 40, 1);
        s.correction = (std::int8_t) headers.at (at + 41, 1);
        const auto type = headers.at (at + 44, 2);
        s.isCompressed = (type & 0x10) != 0;

        // Compressed samples are measured in bytes, and their loops from their own start.
        const auto frames = s.isCompressed ? available : available / 2;
        const bool isWrong = (type & 0x8000) != 0 || s.start >= s.end || s.end > frames || s.rate < 400 || s.rate > 400000;
        if (isWrong) s.end = s.start;
        else if (! s.isCompressed)
        {
            s.loopStart = std::clamp (s.loopStart, s.start, s.end) - s.start;
            s.loopEnd = std::clamp (s.loopEnd, s.start, s.end) - s.start;
        }

        samples.push_back (s);
    }

    return Ok {};
}

/** The zones of one preset or instrument. The first may hold for all of them, which is told by what it leaves out. */
std::vector<Zone> Font::zones (bool isPreset, std::size_t first, std::size_t end) const
{
    const auto& bag = chunks.find (isPreset ? "pbag" : "ibag")->second;
    const auto& list = chunks.find (isPreset ? "pgen" : "igen")->second;
    const auto found = chunks.find (isPreset ? "pmod" : "imod");
    const auto modulators = found != chunks.end() ? found->second : Bytes {};
    const auto target = isPreset ? instrument : sampleId;
    end = std::min (end, bag.data.size() / 4);
    std::vector<Zone> result;
    Zone common;
    if (! isPreset) common.modulators = { { 0x502, attenuation, 960, 0 } };

    for (auto i = first; i < end; ++i)
    {
        Zone zone = common;
        zone.values[target].reset();
        const auto last = std::min<std::size_t> (bag.at (i * 4 + 4, 2), list.data.size() / 4);

        for (std::size_t g = bag.at (i * 4, 2); g < last; ++g)
        {
            const auto type = list.at (g * 4, 2), amount = list.at (g * 4 + 2, 2);
            if (type >= numGenerators) continue;
            const bool isUnsigned = type == keyRange || type == velocityRange || type == (unsigned) instrument || type == sampleId || type == sampleModes;
            zone.values[type] = isUnsigned ? (int) amount : (int) (std::int16_t) amount;
        }

        const auto lastModulator = std::min<std::size_t> (bag.at (i * 4 + 6, 2), modulators.data.size() / 10);
        for (std::size_t m = bag.at (i * 4 + 2, 2); m < lastModulator; ++m)
        {
            const auto field = [&] (std::size_t place) { return (int) modulators.at (m * 10 + place, 2); };
            replaceOrAdd (zone.modulators, { field (0), field (2), (int) (std::int16_t) field (4), field (6) });
        }

        if (zone.values[target]) result.push_back (zone);
        else if (i == first) common = zone;
    }

    return result;
}

/** In dB, without the velocity. Players of the format have always taken 0.4 dB for each decibel written in
    a zone, and sounds are made for that. Half of a resonance's height is taken away as well. */
double Font::quietness (const Zone& zone, const Zone& over, int key, int velocity)
{
    double byModulators = 0;
    for (auto* list : { &zone.modulators, &over.modulators })
        for (auto& m : *list)
            if (m.target == attenuation && ! m.isLevelByVelocity()) byModulators += m.at (key, velocity);

    return 0.04 * (zone.get (attenuation, 0) + over.get (attenuation, 0)) + 0.1 * byModulators + 0.05 * std::clamp (zone.get (filterQ, 0) + over.get (filterQ, 0), 0, 960);
}

/** How much quieter soft notes are, as a curve that the player follows. */
std::string Font::levelByVelocity (const Zone& zone, const Zone& over)
{
    double amount = 0;
    for (auto* list : { &zone.modulators, &over.modulators })
        for (auto& m : *list) amount += m.isLevelByVelocity() ? m.amount : 0;

    // Nothing gets louder than the recording: what a zone adds is only there for softer notes.
    const double louder = std::max (0.0, -quietness (zone, over, 60, 100));
    std::string text = "<group>";
    for (int velocity : { 1, 8, 16, 24, 32, 40, 48, 56, 64, 72, 80, 88, 96, 104, 112, 120, 127 })
        text += " amp_velcurve_" + std::to_string (velocity) + "=" + number (std::min (1.0, std::pow (velocity / 127.0, std::clamp (amount, 0.0, 2000.0) / 480) * std::pow (10.0, louder / 20)));
    return text + "\n";
}

std::string Font::regions (const Zone& zone, const Zone& over, const Sample& sample) const
{
    const auto any = [&] (auto is) { return std::any_of (zone.modulators.begin(), zone.modulators.end(), is) || std::any_of (over.modulators.begin(), over.modulators.end(), is); };
    if (any ([] (auto& m) { return m.needsBreath(); })) return {};

    // The player follows the velocity along lines, so a curve is made of several.
    const int low = std::max (zone.low (velocityRange), over.low (velocityRange)), high = std::min (zone.high (velocityRange), over.high (velocityRange));
    const int step = any ([] (auto& m) { return m.isBentByVelocity(); }) ? 8 : 128;
    std::string text;
    for (int velocity = low; velocity <= high; velocity += step) text += region (zone, over, sample, velocity, std::min (high, velocity + step - 1));
    return text;
}

std::string Font::region (const Zone& zone, const Zone& over, const Sample& sample, int lowVelocity, int highVelocity) const
{
    const int lowKey = std::max (zone.low (keyRange), over.low (keyRange)), highKey = std::min (zone.high (keyRange), over.high (keyRange));
    if (lowKey > highKey) return {};

    // What depends on the note is taken for the middle of the zone, except where the player can follow it.
    const int middleKey = (lowKey + highKey) / 2, middleVelocity = (lowVelocity + highVelocity) / 2;
    const auto modulation = [&] (Generator g, int key, int velocity)
    {
        double value = 0;
        for (auto* list : { &zone.modulators, &over.modulators })
            for (auto& m : *list)
                if (m.target == g && ! m.isLevelByVelocity()) value += m.at (key, velocity);
        return value;
    };
    const auto sumAt = [&] (Generator g, int otherwise, int key, int velocity)
    {
        return (int) std::lround (std::clamp (zone.get (g, otherwise) + over.get (g, 0) + modulation (g, key, velocity), -100000.0, 100000.0));
    };
    const auto sum = [&] (Generator g, int otherwise) { return sumAt (g, otherwise, middleKey, middleVelocity); };
    std::string text = "<region> sample=" + sample.file + "\nlokey=" + std::to_string (lowKey) + " hikey=" + std::to_string (highKey);
    const auto set = [&] (const char* name, double value) { text += std::string (" ") + name + "=" + number (value); };
    const auto setIf = [&] (bool isNeeded, const char* name, double value) { if (isNeeded) set (name, value); };

    setIf (lowVelocity > 0, "lovel", lowVelocity);
    setIf (highVelocity < 127, "hivel", highVelocity);

    const int root = zone.get (rootKey, -1), scale = std::clamp (sum (scaleTuning, 100), 0, 1200);
    set ("pitch_keycenter", root >= 0 && root < 128 ? root : sample.key < 128 ? sample.key : 60);
    setIf (scale != 100, "pitch_keytrack", scale);
    const int cents = sum (coarseTune, 0) * 100 + sum (fineTune, 0) + sample.correction;
    setIf (cents != 0, "tune", std::clamp (cents, -9600, 9600));

    const double quieter = quietness (zone, over, middleKey, middleVelocity);
    setIf (quieter > 0.01, "volume", -std::min (quieter, 144.0));
    const int side = std::clamp (sum (pan, 0), -500, 500);
    setIf (side != 0, "pan", side / 5.0);

    /** A straight line between what holds for the softest and the loudest note of the zone, but no
        steeper than the player can follow. */
    struct Line { double atZero, change; };
    const auto alongVelocity = [&] (const auto& valueAt)
    {
        const double soft = valueAt (lowVelocity), loud = valueAt (highVelocity);
        const double change = highVelocity > lowVelocity ? std::clamp (127 * (loud - soft) / (highVelocity - lowVelocity), -9600.0, 9600.0) : 0.0;
        return Line { (soft + loud) / 2 - change * (lowVelocity + highVelocity) / 254, change };
    };

    const auto offsetOf = [&] (Generator fine, Generator coarse) { return sum (fine, 0) + 32768 * zone.get (coarse, 0); };
    const auto length = (std::int64_t) (sample.end - sample.start);
    if (! sample.isCompressed)
    {
        setIf (offsetOf (startOffset, startCoarse) > 0, "offset", (double) std::clamp<std::int64_t> (offsetOf (startOffset, startCoarse), 0, length - 1));
        setIf (offsetOf (endOffset, endCoarse) < 0, "end", (double) std::clamp<std::int64_t> (length + offsetOf (endOffset, endCoarse), 1, length) - 1);
    }

    const int mode = zone.get (sampleModes, 0) & 3;
    const auto loopStart = std::max<std::int64_t> (0, (std::int64_t) sample.loopStart + offsetOf (loopStartOffset, loopStartCoarse));
    const auto loopEnd = (std::int64_t) sample.loopEnd + offsetOf (loopEndOffset, loopEndCoarse);
    const bool loops = (mode == 1 || mode == 3) && loopEnd > loopStart && (sample.isCompressed || loopEnd <= length);
    text += loops ? mode == 3 ? " loop_mode=loop_sustain" : " loop_mode=loop_continuous" : " loop_mode=no_loop";
    if (loops) { set ("loop_start", (double) loopStart); set ("loop_end", (double) loopEnd - 1); }

    // Some envelopes are shorter for higher keys. The middle of the zone stands for all of it.
    const double middle = (lowKey + highKey) / 2.0;
    const auto forKey = [&] (Generator g) { return std::exp2 ((60 - middle) * sum (g, 0) / 1200.0); };
    const auto attackAt = [&] (int velocity) { return std::max (0.001, secondsOf (sumAt (volAttack, -12000, middleKey, velocity))); };
    const auto attack = alongVelocity (attackAt);
    set ("ampeg_attack", std::max (0.001, attack.atZero));
    setIf (std::abs (attack.change) > 0.001, "ampeg_vel2attack", attack.change);
    setIf (sum (volDelay, -12000) > -12000, "ampeg_delay", secondsOf (sum (volDelay, -12000)));
    setIf (sum (volHold, -12000) > -12000, "ampeg_hold", secondsOf (sum (volHold, -12000)) * forKey (keyToHold));
    const double sustain = std::clamp (sum (volSustain, 0), 0, 1440) / 10.0;

    if (sustain > 0)
    {
        set ("ampeg_decay", std::min (100.0, secondsOf (sum (volDecay, -12000)) * forKey (keyToDecay)));
        set ("ampeg_sustain", sustain >= 100 ? 0 : 100 * std::pow (10.0, -sustain / 20));
    }

    set ("ampeg_release", std::max (0.01, secondsOf (sum (volRelease, -12000))));

    const auto hz = [] (int absoluteCents) { return std::clamp (8.176 * std::exp2 (absoluteCents / 1200.0), 0.01, 20000.0); };
    const auto cutoffAt = [&] (int key, int velocity) { return std::clamp (sumAt (filterFrequency, 13500, key, velocity), 1500, 13500); };
    const auto cutoff = alongVelocity ([&] (int velocity) { return cutoffAt (middleKey, velocity); });
    const auto opens = alongVelocity ([&] (int velocity) { return std::clamp (sumAt (modEnvToFilter, 0, middleKey, velocity), -12000, 12000); });
    const double byKey = highKey > lowKey ? (double) (cutoffAt (highKey, middleVelocity) - cutoffAt (lowKey, middleVelocity)) / (highKey - lowKey) : 0.0;
    const int sweeps = std::clamp (sum (modLfoToFilter, 0), -12000, 12000);

    if (cutoff.atZero < 13500 || cutoff.change != 0 || opens.atZero != 0 || opens.change != 0 || sweeps != 0)
    {
        text += " fil_type=lpf_2p";
        set ("cutoff", hz ((int) cutoff.atZero));
        setIf (cutoff.change != 0, "fil_veltrack", std::clamp (cutoff.change, -9600.0, 9600.0));
        setIf (byKey != 0, "fil_keytrack", std::clamp (byKey, 0.0, 1200.0));
        setIf (byKey != 0, "fil_keycenter", middleKey);
        // Without resonance the format means a filter that is 3 dB down at the cutoff, and SFZ one that isn't.
        set ("resonance", std::clamp (sum (filterQ, 0) / 10.0, 0.0, 40.0) - 3.01);
    }

    const auto envelope = [&] (const char* name, int depth, int byVelocity)
    {
        if (depth == 0 && byVelocity == 0) return;
        const std::string prefix = std::string (" ") + name + "_";
        text += prefix + "depth=" + std::to_string (std::clamp (depth, -12000, 12000)) + (byVelocity != 0 ? prefix + "vel2depth=" + std::to_string (std::clamp (byVelocity, -12000, 12000)) : "") + prefix + "attack=" + number (secondsOf (sum (modAttack, -12000))) + prefix + "hold=" + number (secondsOf (sum (modHold, -12000)))
                  + prefix + "decay=" + number (secondsOf (sum (modDecay, -12000))) + prefix + "sustain=" + number (100 - std::clamp (sum (modSustain, 0), 0, 1000) / 10.0)
                  + prefix + "release=" + number (secondsOf (sum (modRelease, -12000)));
    };
    envelope ("fileg", (int) opens.atZero, (int) opens.change);
    envelope ("pitcheg", std::clamp (sum (modEnvToPitch, 0), -12000, 12000), 0);

    const auto lfo = [&] (const char* name, double depth, Generator delay, Generator frequency)
    {
        if (depth == 0) return;
        const std::string prefix = std::string (" ") + name + "_";
        text += prefix + "depth=" + number (depth) + prefix + "freq=" + number (std::min (20.0, hz (sum (frequency, 0)))) + prefix + "delay=" + number (secondsOf (sum (delay, -12000)));
    };
    const int vibrato = sum (vibLfoToPitch, 0);
    if (vibrato != 0) lfo ("pitchlfo", std::clamp (vibrato, -1200, 1200), vibLfoDelay, vibLfoFrequency);
    else              lfo ("pitchlfo", std::clamp (sum (modLfoToPitch, 0), -1200, 1200), modLfoDelay, modLfoFrequency);
    lfo ("fillfo", sweeps, modLfoDelay, modLfoFrequency);
    lfo ("amplfo", std::clamp (sum (modLfoToVolume, 0) / 10.0, -10.0, 10.0), modLfoDelay, modLfoFrequency);

    if (const int choke = zone.get (exclusiveClass, 0); choke != 0) text += " group=" + std::to_string (choke) + " off_by=" + std::to_string (choke);
    return text + "\n";
}

/** Writes the sample when the first preset needs it. */
Status Font::use (PackWriter& pack, std::size_t index)
{
    auto& s = samples[index];
    if (! s.file.empty()) return Ok {};
    const auto audio = chunks["smpl"].data;
    s.file = "samples/" + std::to_string (index) + (s.isCompressed ? ".ogg" : ".wav");
    if (s.isCompressed) return pack.write (s.file, audio.substr (s.start, s.end - s.start));

    const auto frames = audio.substr (s.start * 2, (s.end - s.start) * 2);
    const auto le = [] (std::size_t value, int bytes) { std::string text; for (int i = 0; i < bytes; ++i) text += (char) (value >> (8 * i)); return text; };
    std::string file = "RIFF" + le (frames.size() + 36, 4) + "WAVEfmt " + le (16, 4) + le (1, 2) + le (1, 2) + le ((std::size_t) s.rate, 4) + le ((std::size_t) s.rate * 2, 4)
                         + le (2, 2) + le (16, 2) + "data" + le (frames.size(), 4);
    file += frames;
    return pack.write (s.file, file);
}

Result<std::string> Font::preset (PackWriter& pack, std::size_t first, std::size_t end)
{
    const auto& instruments = chunks["inst"];
    std::string text, curve;

    for (auto& over : zones (true, first, end))
    {
        const auto place = (std::size_t) *over.values[instrument] * 22;
        if (place + 44 > instruments.data.size()) continue;             // the last entry only ends the list

        for (auto& zone : zones (false, instruments.at (place + 20, 2), instruments.at (place + 42, 2)))
        {
            const auto index = (std::size_t) *zone.values[sampleId];
            if (index >= samples.size() || samples[index].start >= samples[index].end) continue;
            if (++numRegions > mostRegions) return Error { "it is too large" };
            if (auto status = use (pack, index); ! status) return status.error();

            const auto added = regions (zone, over, samples[index]);
            if (added.empty()) continue;
            if (const auto next = levelByVelocity (zone, over); next != curve) text += curve = next;
            text += added;
        }
    }

    return text.empty() ? text : "<global>\n" + text;
}

/** What to look for a sound under, from the list that most of these files follow. */
std::string_view categoryOf (int bank, int program)
{
    if (bank == 128) return "drums";
    constexpr std::string_view families[] { "keys", "bell", "organ", "guitar", "bass", "strings", "strings", "brass", "winds", "winds", "lead", "pad", "fx", "world", "percussion", "fx" };
    return families[std::clamp (program / 8, 0, 15)];
}

Status Font::convert (PackWriter& pack)
{
    const auto& headers = chunks["phdr"];
    struct Entry { int bank, program; std::string name; std::size_t first, end; };
    std::vector<Entry> entries;

    for (std::size_t at = 0; at + 76 <= headers.data.size(); at += 38)
        entries.push_back ({ (int) headers.at (at + 22, 2), (int) headers.at (at + 20, 2), headers.text (at, 20), headers.at (at + 24, 2), headers.at (at + 62, 2) });

    std::stable_sort (entries.begin(), entries.end(), [] (auto& a, auto& b) { return std::pair (a.bank, a.program) < std::pair (b.bank, b.program); });
    std::set<std::string> names;

    for (auto& e : entries)
    {
        const auto text = preset (pack, e.first, e.end);
        if (! text) return text.error();
        if (text->empty()) continue;

        auto name = fileNameFor (e.name);
        for (int copy = 2; ! names.insert (name).second; ++copy) name = fileNameFor (e.name) + " " + std::to_string (copy);
        if (auto status = pack.write (name + ".sfz", *text); ! status) return status;
        pack.add (Sound { {}, name, std::string (categoryOf (e.bank, e.program)), {}, {}, {} }, name + ".sfz");
        ++numSounds;
    }

    if (numSounds == 0) return Error { "there is no sound in it" };

    const auto about = [&] (const char* name) { const auto found = chunks.find (name); return found != chunks.end() ? found->second.text (0, 4000) : std::string(); };
    if (auto status = pack.write ("ABOUT.txt", about ("INAM") + "\n" + about ("IENG") + "\n" + about ("ICOP") + "\n\n" + about ("ICMT") + "\n"); ! status) return status;
    return Ok {};
}
}

Result<int> addSoundFont (PackWriter& pack, const std::filesystem::path& file)
{
    const auto content = readWholeFile (file, largestFile);
    if (! content) return content.error();
    Font font;
    if (auto status = font.open (*content); ! status) return status.error();
    if (auto status = font.convert (pack); ! status) return status.error();
    return font.count();
}
}
