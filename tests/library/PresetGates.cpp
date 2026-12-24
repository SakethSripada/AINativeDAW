#include "PresetGates.h"
#include "dsp/core/Math.h"
#include "dsp/pitch/VoicePitchTracker.h"
#include "library/PresetWords.h"
#include <atomic>
#include <functional>
#include <map>
#include <set>
#include <thread>

namespace daw::test
{
namespace
{
using commands::Phrase;
using commands::PresetSound;
using commands::StereoAudio;
using dsp::SoundProfile;
using presets::Preset;

constexpr double rate = PresetSound::sampleRate, silentAfter = 14;

std::string number (double x, int decimals = 1)     { return juce::String (x, decimals).toStdString(); }

bool has (const std::vector<std::string>& words, std::string_view word)     { return std::find (words.begin(), words.end(), word) != words.end(); }

StereoAudio part (const StereoAudio& a, double from, double seconds)
{
    const auto start = std::min (a.left.size(), (std::size_t) (from * rate)), end = std::min (a.left.size(), start + (std::size_t) (seconds * rate));
    return { { a.left.begin() + (std::ptrdiff_t) start, a.left.begin() + (std::ptrdiff_t) end }, { a.right.begin() + (std::ptrdiff_t) start, a.right.begin() + (std::ptrdiff_t) end } };
}

std::vector<double> edgesOf (const Phrase& phrase)
{
    std::vector<double> times;
    for (auto& n : phrase.notes) times.push_back (n.start);
    return times;
}

SoundProfile profile (const StereoAudio& a, const std::vector<double>& onsets = {})     { return dsp::profileOf (a.left, a.right, rate, onsets); }
dsp::SoundSpectra spectra (const StereoAudio& a, float loudness)                        { return { a.left, a.right, rate, loudness }; }

/** Tuning a voice hardly changes its tone, so effects for voices are heard by their melody too. */
std::vector<float> melodyOf (const StereoAudio& a)
{
    dsp::VoicePitchTracker tracker;
    tracker.prepare (rate, { 65, 1200 });
    std::vector<float> pitches;
    for (std::size_t i = 0; i < a.left.size(); ++i)
        if (tracker.push (0.5f * (a.left[i] + a.right[i])))
            pitches.push_back (tracker.reading().isVoiced ? (float) (69.0 + 12.0 * std::log2 (rate / tracker.reading().period / 440.0)) : -1.0f);
    return pitches;
}

/** In dB, to add to the distance between two sounds: 15 cents count as much as 0.7 dB. One of them may be late. */
float melodyDistance (const std::vector<float>& a, const std::vector<float>& b)
{
    float least = 100;
    for (int late = -15; late <= 15; ++late)
    {
        double sum = 0, count = 0;
        for (int i = 15; i + 15 < (int) std::min (a.size(), b.size()); ++i)
            if (const float x = a[(std::size_t) i], y = b[(std::size_t) (i + late)]; x >= 0 && y >= 0)
            {
                sum += std::min (1.0, (double) ((x - y) * (x - y)));
                ++count;
            }
        if (count > 0) least = std::min (least, (float) std::sqrt (sum / count));
    }
    return least == 100 ? 0.0f : least * 0.7f / 0.15f;
}

/** What effects are tried on: a beat, a bass line, chords, something that sings, or all of them. */
const StereoAudio& testSound (const std::string& kind)
{
    static const auto make = [] (std::string_view text, const Phrase& phrase, float loudness)
    {
        const auto preset = presets::parse ("test", juce::String::fromUTF8 (text.data(), (int) text.size()));
        auto sound = PresetSound::create (*preset);
        auto audio = sound->play (phrase);
        const float gain = dsp::dbToGain (loudness - profile (audio).loudness);
        for (auto* side : { &audio.left, &audio.right }) for (auto& x : *side) x *= gain;
        return audio;
    };

    static const auto mixed = [] (StereoAudio a, const StereoAudio& b)
    {
        for (std::size_t i = 0; i < a.left.size(); ++i) { a.left[i] += b.left[i]; a.right[i] += b.right[i]; }
        return a;
    };

    static const std::map<std::string, StereoAudio> sounds = []
    {
        Phrase kick, snare, hat, bass, chords, voice;
        for (double beat : { 0.0, 1.25, 2.0, 3.5 })          kick.notes.push_back ({ beat, 0.1, 60, 0.9f });
        for (double beat : { 0.5, 1.5, 2.5 })                snare.notes.push_back ({ beat, 0.1, 60, 0.9f });
        for (int i = 0; i < 14; ++i)                         hat.notes.push_back ({ i * 0.25, 0.05, 60, i % 2 == 0 ? 0.8f : 0.5f });
        for (double at : { 0.0, 1.0, 1.5, 2.5 })             bass.notes.push_back ({ at, 0.45, at < 1.5 ? 29.0f : 32.0f });
        for (float p : { 53.0f, 56.0f, 60.0f, 63.0f })       chords.notes.push_back ({ 0, 1.7, p });
        for (float p : { 51.0f, 55.0f, 58.0f, 62.0f })       chords.notes.push_back ({ 2, 1.2, p });
        for (auto& n : std::initializer_list<commands::PlayedNote> { { 0, 0.4, 60 }, { 0.5, 0.4, 63, 0.5f }, { 1, 0.7, 65, 1.0f }, { 2, 0.3, 63, 0.4f }, { 2.4, 0.9, 60 } }) voice.notes.push_back (n);

        const auto beat = mixed (mixed (make ("device = drum\nmodel = Kick", kick, -23), make ("device = drum\nmodel = Snare", snare, -24)), make ("device = drum\nmodel = Closed hat", hat, -36));
        const auto low = make ("device = bass808\ndecay = 1200ms\ndrive = 9dB", bass, -18);
        const auto keys = make ("device = wavetable\nosc1.unison = 3\nosc1.detune = 8ct\nfilter1.on = On\nfilter1.type = Low pass 12\nfilter1.cutoff = 3000Hz\nenv1.attack = 0.01s\nenv1.sustain = -6dB\nenv1.release = 0.15s", chords, -18);
        // The same singer again, but not quite in tune.
        auto loose = voice;
        for (std::size_t i = 0; i < loose.notes.size(); ++i) loose.notes[i].pitch += std::array { 0.32f, -0.27f, 0.2f, -0.35f, 0.24f }[i];
        const auto sing = [&] (const Phrase& melody) { return make ("device = wavetable\nosc1.table = Vowels\nosc1.position = 20%\nnoise.type = Breath\nnoise.level = -34dB\nmode = Legato\nglideTime = 40ms\nenv1.attack = 0.02s\nenv1.release = 0.08s\nconnections = LFO 1 > pitch .288st\nlfo1.rate = 5.4Hz\nlfo1.delay = 0.25s", melody, -18); };
        const auto sung = sing (voice);
        return std::map<std::string, StereoAudio> { { "drum", beat }, { "bass", low }, { "keys", keys }, { "synth", keys }, { "vocal", sung }, { "singer", sing (loose) },
                                                    { "mix", mixed (mixed (mixed (beat, low), keys), sung) } };
    }();

    const auto found = sounds.find (kind);
    return found != sounds.end() ? found->second : sounds.at ("mix");
}

/** The kind of a mix chain says what it is for. Other effects say it in their tags. */
std::string testSoundFor (const Preset& p)
{
    if (presets::categoryOf (p) == "mix") return presets::kindOf (p);
    if (presets::categoryOf (p) == "voice") return "singer";
    for (const auto* kind : { "vocal", "drum", "bass", "keys", "mix" })
        if (juce::StringArray::fromTokens (juce::String (p.tags), false).contains (kind)) return kind;
    return presets::categoryOf (p) == "space" || presets::categoryOf (p) == "echo" ? "vocal" : "keys";
}

/** How many of the notes two lists have in common, as a share of the longer one. */
double sharedNotes (const std::vector<dsp::NoteEvent>& a, const std::vector<dsp::NoteEvent>& b)
{
    const auto list = [] (const std::vector<dsp::NoteEvent>& events)
    {
        std::vector<std::tuple<int, int, int>> notes;
        for (auto& e : events)
            if (e.type == dsp::NoteEvent::Type::on) notes.push_back ({ e.sampleOffset / 48, juce::roundToInt (e.pitch * 100), juce::roundToInt (e.velocity * 127) });
        std::sort (notes.begin(), notes.end());
        return notes;
    };

    const auto x = list (a), y = list (b);
    std::vector<std::tuple<int, int, int>> both;
    std::set_intersection (x.begin(), x.end(), y.begin(), y.end(), std::back_inserter (both));
    return x.empty() && y.empty() ? 1.0 : (double) both.size() / (double) std::max (x.size(), y.size());
}

struct Checker
{
    GateReport& report;
    PresetSound& sound;
    const Preset& preset = report.preset;
    const std::string category = presets::categoryOf (preset), kind = presets::kindOf (preset);

    void fail (const std::string& gate, const std::string& reason)      { report.failures.push_back ({ pathOf (preset), gate, reason }); }
    bool isOneOf (std::initializer_list<std::string_view> list) const   { return std::find (list.begin(), list.end(), category) != list.end(); }

    void common()
    {
        auto& p = report.profile;
        if (p.dc > std::max (-60.0f, report.dcBefore + 3)) fail ("dc", number (p.dc) + " dBFS of DC");
        if (p.monoLoss > 3) fail ("mono", "loses " + number (p.monoLoss) + " dB in mono");
    }

    /** Whether it is silent long after the last note. Only some rooms are meant to go on for longer. */
    void ends (const StereoAudio& audio, double lastSound)
    {
        if (kind == "ambient" || kind == "special") return;

        float left = 0;
        for (auto i = (std::size_t) (lastSound * rate); i < audio.left.size(); ++i) left = std::max ({ left, std::abs (audio.left[i]), std::abs (audio.right[i]) });
        if (left > dsp::dbToGain (-80)) fail ("end", "still at " + number (dsp::gainToDb (left)) + " dB after " + number (lastSound, 0) + " s");
    }

    void instrument (bool shouldKeepAudio)
    {
        const auto phrase = commands::phraseFor (preset);
        auto audio = sound.play (phrase);
        report.cost = sound.cost();
        auto& p = report.profile = profile (audio, edgesOf (phrase));
        common();
        level (p);
        wide (0.08f);
        if (category != "texture" && ! p.clicks.empty()) fail ("clicks", std::to_string (p.clicks.size()) + ", the first at " + number (p.clicks[0], 3) + " s");
        if (category == "bass" && p.lowCorrelation < 0.9f) fail ("mono", "the lows are out of phase: correlation " + number (p.lowCorrelation, 2));

        // A hit is over quickly, so only the first is compared.
        report.spectra = std::make_shared<dsp::SoundSpectra> (spectra (category == "drum" ? part (audio, 0, 0.4) : audio, p.loudness));

        const float root = phrase.notes.front().pitch;
        const double held = category == "drum" ? 0.3 : 1.0;
        single (root, held);
        velocity (root, held);
        if (! isOneOf ({ "drum", "fx", "film", "texture" }) && kind != "rumble") range (root, held);
        const auto play = [&] { return sound.play (phrase); };
        macros (play, p.loudness);
        macrosTogether (play, p.loudness);
        if (shouldKeepAudio) report.audio = std::move (audio);
    }

    /** Whoever asks for a wide sound means one that isn't the same on both sides. */
    void wide (float least)
    {
        if (has (preset.characters, "wide") && report.profile.side < least) fail ("wide", "only " + number (report.profile.side * 100) + " % of it differs between the sides");
    }

    void level (const SoundProfile& p)
    {
        if (category == "drum")
        {
            report.correction = -6 - p.truePeak;
            if (std::abs (report.correction) > 1) fail ("level", "peaks at " + number (p.truePeak) + " dB, not -6");
            return;
        }

        report.correction = std::min (-16 - p.loudness, -3 - p.truePeak);
        const bool isPeakLimited = p.truePeak > -3.5f;
        if (p.truePeak > -2.9f)                                                      fail ("level", "peaks at " + number (p.truePeak) + " dB, above -3");
        else if (std::abs (p.loudness + 16) > (isPeakLimited || category == "texture" ? 3.0f : 1.0f)) fail ("level", number (p.loudness) + " LUFS, not -16");
    }

    /** Copies that are detuned against each other beat, and where in the beat a short note falls
        differs from note to note. The middle of several is the pitch one hears. */
    std::optional<double> centsOff (float pitch)
    {
        constexpr int numNotes = 7;
        Phrase phrase { {}, numNotes * 1.2 };
        for (int i = 0; i < numNotes; ++i) phrase.notes.push_back ({ i * 1.2, 1.0, pitch });
        const auto audio = sound.play (phrase, false);
        std::vector<double> cents;

        for (int i = 0; i < numNotes; ++i)
            if (const auto note = part (audio, i * 1.2, 1.0); const auto found = dsp::detectRootPitch (*dsp::SampleBuffer::create (note.left, note.right, rate)))
            {
                // An oscillator an octave below on purpose isn't out of tune.
                const double off = (found->semitones - pitch) * 100;
                cents.push_back (off - 1200 * std::round (off / 1200));
            }

        std::sort (cents.begin(), cents.end());
        return cents.size() > numNotes / 2 ? std::optional (cents[cents.size() / 2]) : std::nullopt;
    }

    /** One held note, for its pitch, and two of them with silence between, for how much it differs from itself. */
    void single (float root, double held)
    {
        const auto p = profile (sound.play ({ { { 0, 1.5, root } }, 1.5 }, false));

        const bool isTuned = ! isOneOf ({ "drum", "fx", "film", "texture" }) && kind != "strum" && ! has (preset.characters, "detuned") && ! has (preset.characters, "metallic");
        if (isTuned)
        {
            auto off = centsOff (root);
            if (preset.device == "wavetable" && (! off || std::abs (*off) > 5))
            {
                // A filter that moves shifts the phase, which looks like being out of tune without
                // being it. The oscillators have to be right.
                for (auto* filter : { "filter1.on", "filter2.on" }) (void) sound.set ("wavetable", filter, "Off");
                off = centsOff (root);
                sound = std::move (*PresetSound::create (preset));
            }

            if (! off)                    fail ("tuning", "has no clear pitch");
            else if (std::abs (*off) > 5) fail ("tuning", number (*off) + " cents off");
        }

        if (category == "bass" && kind != "rumble")
        {
            const double octaves = (root - 29) / 12;
            if (p.strongestPartial < 35 * std::exp2 (octaves) || p.strongestPartial > 130 * std::exp2 (octaves)) fail ("sub", "is strongest at " + number (p.strongestPartial, 0) + " Hz");
        }

        const auto pair = sound.play ({ { { 0, held, root }, { 2.5, held, root } }, 4 }, false);
        const auto first = part (pair, 0, 1.4), second = part (pair, 2.5, 1.4);
        report.ownDistance = distance (spectra (first, profile (first).loudness), spectra (second, profile (second).loudness));

        const auto whole = sound.play ({ { { 0, 0.3, root } }, 0.05 + silentAfter });
        ends (whole, silentAfter);
        const auto again = sound.play ({ { { 0, 0.3, root } }, 0.4 });
        if (! std::equal (again.left.begin(), again.left.end(), whole.left.begin())) fail ("repeatable", "two renders differ");
    }

    float loudnessOf (float pitch, float velocity, double held)     { return profile (sound.play ({ { { 0, held, pitch, velocity } }, held + 0.2 })).loudness; }

    void velocity (float root, double held)
    {
        const float softer = loudnessOf (root, 110.0f / 127, held) - loudnessOf (root, 40.0f / 127, held);
        if (softer < 3 || softer > 15) fail ("velocity", "a soft note is " + number (softer) + " dB softer than a hard one");
    }

    void range (float root, double held)
    {
        float lowest = 100, highest = -100;
        const float from = category == "bass" ? -5 : -18;           // nobody plays a bass below 25 Hz
        for (float step = from; step <= from + 36; step += 12)
        {
            const float loudness = loudnessOf (root + step, 0.8f, held);
            lowest = std::min (lowest, loudness);
            highest = std::max (highest, loudness);
        }
        if (highest - lowest > 12) fail ("range", "loudness differs by " + number (highest - lowest) + " dB over three octaves");
    }

    /** Each has to be heard, and none may make the sound much louder or quieter. */
    void macros (const std::function<StereoAudio()>& play, float loudness)
    {
        for (auto& m : preset.macros)
        {
            std::vector<dsp::SoundSpectra> ends;
            std::vector<std::vector<float>> melodies;
            const auto move = [&] (auto valueOf)
            {
                for (auto& t : m.targets)
                    if (auto status = sound.set (t.device, t.setting, valueOf (t)); ! status) fail ("macros", status.error().message);
            };

            for (bool atTop : { false, true })
            {
                move ([&] (auto& t) { return atTop ? t.to : t.from; });
                const auto audio = play();
                const float here = profile (audio).loudness;
                if (std::abs (here - loudness) > 6) fail ("macros", m.name + " changes the loudness by " + number (here - loudness) + " dB");
                ends.push_back (spectra (audio, here));
                if (kind == "vocal") melodies.push_back (melodyOf (audio));
            }

            if (const float moved = distance (ends[0], ends[1]) + (melodies.empty() ? 0.0f : melodyDistance (melodies[0], melodies[1])); moved < 1.5f) fail ("macros", m.name + " changes only " + number (moved) + " dB");
            sound = std::move (*PresetSound::create (preset));
        }
    }

    /** People turn several at once. Every corner that the macros can reach together may be loud, but
        doesn't clip and doesn't jump out of the mix. */
    void macrosTogether (const std::function<StereoAudio()>& play, float loudness)
    {
        const auto numCorners = 1u << preset.macros.size();
        float highestPeak = -200, mostLouder = 0;
        std::string peakAt, louderAt;

        for (unsigned corner = 1; corner < numCorners; ++corner)
        {
            std::string turned;

            for (std::size_t i = 0; i < preset.macros.size(); ++i)
            {
                const bool isUp = (corner >> i & 1) != 0;
                for (auto& t : preset.macros[i].targets)
                    if (auto status = sound.set (t.device, t.setting, isUp ? t.to : t.from); ! status) fail ("macros", status.error().message);
                if (isUp) turned += (turned.empty() ? "" : " and ") + preset.macros[i].name;
            }

            const auto p = profile (play());
            if (p.truePeak > highestPeak)            { highestPeak = p.truePeak; peakAt = turned; }
            if (p.loudness - loudness > mostLouder)  { mostLouder = p.loudness - loudness; louderAt = turned; }
        }

        if (highestPeak > 0) fail ("together", peakAt + " peak at " + number (highestPeak) + " dB with the others down");
        if (mostLouder > 8)  fail ("together", louderAt + " make it " + number (mostLouder) + " dB louder with the others down");
        sound = std::move (*PresetSound::create (preset));
    }

    /** Note effects have no sound of their own, so what counts is the notes they make. */
    void noteEffects (bool shouldKeepAudio)
    {
        const auto phrase = commands::phraseFor (preset);
        auto audio = sound.play (phrase);
        report.cost = sound.cost();
        report.profile = profile (audio, edgesOf (phrase));
        report.notes = sound.notesOf (phrase);
        if (report.notes.empty())                               fail ("effect", "plays nothing");
        if (sharedNotes (report.notes, untouched (phrase)) > 0.9)  fail ("effect", "leaves the notes as they are");
        if (! isSame (report.notes, sound.notesOf (phrase)))    fail ("repeatable", "plays something else the second time");

        std::set<std::int32_t> sounding;
        std::vector<int> starts;
        std::size_t most = 0;
        for (auto& n : report.notes)
        {
            if (n.type == dsp::NoteEvent::Type::off) sounding.erase (n.noteId);
            if (n.type != dsp::NoteEvent::Type::on) continue;
            sounding.insert (n.noteId);
            most = std::max (most, sounding.size());
            starts.push_back (n.sampleOffset);
            if (starts.size() > 60 && n.sampleOffset - starts[starts.size() - 61] < rate) { fail ("busy", "starts more than 60 notes in a second"); break; }
        }
        if (most > 24) fail ("busy", "has " + std::to_string (most) + " notes sounding at once");

        const auto later = sound.notesOf ({ { { 0, 0.3, 60 } }, silentAfter });
        if (! later.empty() && std::ranges::any_of (later, [] (auto& n) { return n.type == dsp::NoteEvent::Type::on && n.sampleOffset > (silentAfter - 2) * rate; })) fail ("end", "never stops");
        if (shouldKeepAudio) report.audio = std::move (audio);
    }

    static std::vector<dsp::NoteEvent> untouched (const Phrase& phrase)
    {
        std::vector<dsp::NoteEvent> notes;
        for (auto& n : phrase.notes) notes.push_back ({ .sampleOffset = (int) (n.start * rate), .pitch = n.pitch, .velocity = n.velocity });
        return notes;
    }

    static bool isSame (const std::vector<dsp::NoteEvent>& a, const std::vector<dsp::NoteEvent>& b)     { return a.size() == b.size() && sharedNotes (a, b) > 0.999; }

    void effect (bool shouldKeepAudio)
    {
        auto input = testSound (testSoundFor (preset));
        const auto before = profile (input);
        report.centreBefore = before.centre;
        report.dcBefore = before.dc;
        auto audio = sound.process (input);
        report.cost = sound.cost();
        auto& p = report.profile = profile (audio);
        common();
        wide (std::min (0.08f, before.side + 0.015f));

        // Something that plays with time or makes things loud on purpose may change the level.
        const float change = p.loudness - before.loudness;
        const bool isLoud = kind == "loud" || kind == "master", mayDiffer = isOneOf ({ "motion", "tone" }) || kind == "special";
        report.correction = isLoud ? 0 : -change;
        if (isLoud ? change < 2 || change > 12 : std::abs (change) > (mayDiffer ? 4.0f : 1.5f)) fail ("level", "changes the loudness by " + number (change) + " dB");
        if (p.truePeak > (isLoud ? -0.9f : std::max (0.0f, before.truePeak + 3))) fail ("level", "peaks at " + number (p.truePeak) + " dB");

        report.spectra = std::make_shared<dsp::SoundSpectra> (spectra (audio, p.loudness));
        float moved = distance (*report.spectra, spectra (input, before.loudness));
        if (category == "voice")
        {
            report.melody = melodyOf (audio);
            moved += melodyDistance (report.melody, melodyOf (input));
        }
        if (moved < 0.7f) fail ("effect", "changes only " + number (moved) + " dB");

        // On a voice that is in tune, a macro that tunes has nothing to do.
        const auto play = [&, played = testSound (testSoundFor (preset) == "vocal" ? "singer" : testSoundFor (preset))] { return sound.process (played); };
        macros (play, p.loudness);
        macrosTogether (play, p.loudness);

        // Clicks are looked for under a steady sound, where there is nothing to confuse them with.
        if (category != "motion")
        {
            StereoAudio steady { std::vector<float> ((std::size_t) (3 * rate)), {} };
            for (std::size_t i = 0; i < steady.left.size(); ++i)
                steady.left[i] = 0.1f * (float) (std::sin (dsp::twoPi * 174.6 * (double) i / rate) + 0.5 * std::sin (dsp::twoPi * 523.2 * (double) i / rate)) * std::min (1.0f, (float) i / 4800.0f);
            steady.right = steady.left;
            if (const auto clicks = profile (sound.process (steady)).clicks; ! clicks.empty()) fail ("clicks", "at " + number (clicks[0], 3) + " s under a steady sound");
        }

        auto shortInput = part (input, 0, 0.5);
        for (auto* side : { &shortInput.left, &shortInput.right }) side->resize ((std::size_t) ((silentAfter + 0.05) * rate));
        ends (sound.process (shortInput), silentAfter);
        const auto again = sound.process (part (input, 0, 0.5));
        if (! std::equal (again.left.begin(), again.left.end(), audio.left.begin())) fail ("repeatable", "two renders differ");
        if (shouldKeepAudio) report.audio = std::move (audio);
    }
};
}

std::string pathOf (const Preset& p)        { return p.device + "/" + p.name; }

GateReport checkPreset (const Preset& preset, bool shouldKeepAudio)
{
    GateReport report;
    report.preset = preset;
    const auto fail = [&] (const std::string& reason) { report.failures.push_back ({ pathOf (preset), "text", reason }); };

    for (auto& problem : commands::problemsOf (preset)) fail (problem);
    auto sound = PresetSound::create (preset);
    if (! sound)
    {
        fail (sound.error().message);
        return report;
    }

    const auto* category = presets::findCategory (preset.category);
    if (category == nullptr || presets::kindOf (preset).empty()) fail ("needs a category and a kind");
    else if ((category->name == "notes") != sound->isForNotes()) fail (preset.category + (sound->isForNotes() ? " is not a category for note effects" : " is a category for note effects"));
    else if (category->isEffect == sound->isInstrument())        fail (preset.category + " is a category for " + (category->isEffect ? "effects" : "instruments"));
    if (preset.characters.empty())                               fail ("needs a character");
    if (sound->isInstrument() && preset.genres.empty())          fail ("needs a genre");

    Checker checker { report, *sound };
    if (sound->isForNotes())        checker.noteEffects (shouldKeepAudio);
    else if (sound->isInstrument()) checker.instrument (shouldKeepAudio);
    else                       checker.effect (shouldKeepAudio);
    return report;
}

void compareAll (std::vector<GateReport>& reports)
{
    // Hats and kicks have little to do with each other, other instruments of a category do.
    const auto groupOf = [] (const Preset& p) { return presets::categoryOf (p) == "drum" ? p.category : presets::categoryOf (p); };
    std::map<std::string, std::vector<float>> centres;
    for (auto& r : reports) centres[groupOf (r.preset)].push_back (r.profile.centre);
    for (auto& [group, list] : centres) std::sort (list.begin(), list.end());

    for (auto& r : reports)
    {
        for (auto& other : reports)
        {
            if (&other == &r) break;
            if (! r.notes.empty() && other.preset.category == r.preset.category && sharedNotes (r.notes, other.notes) > 0.9)
                r.failures.push_back ({ pathOf (r.preset), "distinct", "plays nearly the same as " + pathOf (other.preset) });
        }

        if (r.spectra == nullptr) continue;

        for (auto& other : reports)
        {
            if (&other == &r) break;                    // each pair once
            if (other.spectra == nullptr || other.preset.category != r.preset.category || testSoundFor (other.preset) != testSoundFor (r.preset)) continue;

            // An effect repeats exactly, and two settings of one leave most of the sound as it was.
            const auto* category = presets::findCategory (r.preset.category);
            const bool isEffect = category != nullptr && category->isEffect;
            const float needed = isEffect ? 0.7f : 3 + std::min (r.ownDistance, other.ownDistance);
            const float apart = distance (*r.spectra, *other.spectra) + (r.melody.empty() ? 0.0f : melodyDistance (r.melody, other.melody));
            if (apart < needed)
                r.failures.push_back ({ pathOf (r.preset), "distinct", "only " + number (apart) + " dB from " + pathOf (other.preset) + ", which needs " + number (needed) });
        }

        const auto& list = centres[groupOf (r.preset)];
        const float usual = r.centreBefore > 0 ? r.centreBefore : list[list.size() / 2];
        const auto check = [&] (const char* word, bool isWrong)
        {
            if (has (r.preset.characters, word) && isWrong)
                r.failures.push_back ({ pathOf (r.preset), "words", std::string ("is called ") + word + ", but its centre is " + number (r.profile.centre, 0) + " Hz where " + number (usual, 0) + (r.centreBefore > 0 ? " went in" : " is usual") });
        };
        check ("bright", r.profile.centre < usual * 0.99f);
        check ("dark", r.profile.centre > usual * 1.01f);
    }
}

std::vector<GateReport> checkAll (const std::vector<Preset>& list, int numThreads, bool shouldKeepAudio)
{
    std::vector<GateReport> reports (list.size());
    std::atomic<std::size_t> next { 0 };
    std::vector<std::thread> threads;

    for (int i = 0; i < numThreads; ++i)
        threads.emplace_back ([&]
        {
            for (std::size_t n; (n = next++) < list.size();) reports[n] = checkPreset (list[n], shouldKeepAudio);
        });

    for (auto& t : threads) t.join();
    compareAll (reports);
    return reports;
}
}
