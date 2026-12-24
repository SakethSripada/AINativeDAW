#include "SoundCheck.h"
#include "commands/PresetSound.h"
#include "dsp/analysis/PitchDetector.h"
#include "dsp/analysis/SoundProfile.h"
#include "dsp/core/Math.h"
#include "sampled/Engine.h"
#include <chrono>
#include <complex>

namespace daw::tools
{
namespace
{
using commands::PresetSound;
using commands::StereoAudio;

constexpr double rate = PresetSound::sampleRate;

struct Heard
{
    double level = -100, peak = -100, dc = -100, attack = 0;
    std::optional<double> cents;
    double click = 0;                                   // seconds, or 0
};

double levelOf (std::span<const float> left, std::span<const float> right)
{
    double sum = 0;
    for (std::size_t i = 0; i < left.size(); ++i) sum += (double) left[i] * left[i] + (double) right[i] * right[i];
    return 10 * std::log10 (sum / (2.0 * (double) std::max<std::size_t> (1, left.size())) + 1e-12);
}

/** A jump in the middle of a held note, far larger than anything around it. */
double findClick (std::span<const float> x, int key)
{
    constexpr std::size_t window = 2048;
    std::vector<float> bend (x.size());
    for (std::size_t i = 2; i < x.size(); ++i) bend[i] = std::abs (x[i] - 2 * x[i - 1] + x[i - 2]);

    for (std::size_t at = 0; at + window <= bend.size(); at += window / 2)
    {
        const auto begin = bend.begin() + (std::ptrdiff_t) at;
        const auto highest = std::max_element (begin, begin + window);
        double sum = 0;

        for (auto i = begin; i != begin + window; ++i)
            if (std::abs (i - highest) > 8) sum += (double) *i * *i;

        // Eighteen times the usual size doesn't happen in recordings of instruments or in noise.
        if (*highest <= 18 * std::sqrt (sum / window) || *highest <= 0.0005f) continue;

        // The edge of a low saw wave is as steep, but it comes back with every period.
        const auto place = highest - bend.begin(), reach = (std::ptrdiff_t) (2.2 * rate / dsp::pitchToHz (key));
        const auto isEdge = [&] (std::ptrdiff_t from, std::ptrdiff_t to)
        {
            for (auto i = std::max<std::ptrdiff_t> (0, from); i < std::min ((std::ptrdiff_t) bend.size(), to); ++i) if (bend[(std::size_t) i] > *highest * 0.5f) return true;
            return false;
        };
        if (! isEdge (place - reach, place - 8) && ! isEdge (place + 9, place + reach)) return (double) place / rate;
    }

    return 0;
}

/** How far the loudest of the lowest partials is from where it would be if the note were in tune, in cents. */
double strongestPartial (std::span<const float> x, int key)
{
    const double hz = 440 * std::exp2 ((key - 69) / 12.0);
    double loudest = 0, cents = 0;

    for (int partial = 1; partial <= 8 && hz * partial < 0.4 * rate; ++partial)
        for (int away = -50; away <= 50; away += 2)
        {
            const auto turn = std::polar (1.0, 2 * dsp::pi * hz * partial * std::exp2 (away / 1200.0) / rate);
            std::complex<double> phase = 1, sum = 0;
            for (std::size_t i = 0; i < x.size(); ++i, phase *= turn) sum += phase * (double) x[i] * std::sin (dsp::pi * (double) i / (double) x.size());
            if (std::abs (sum) > loudest) { loudest = std::abs (sum); cents = away; }
        }

    return cents;
}

Heard listen (const StereoAudio& a, int key, double held)
{
    Heard h;
    const auto start = (std::size_t) sampled::Engine::blockSize;
    const std::span left (a.left), right (a.right);
    const auto part = [&] (std::span<const float> s, double from, double length) { return s.subspan (start + (std::size_t) (from * rate), (std::size_t) (length * rate)); };

    float peak = 0;
    double sumLeft = 0, sumRight = 0;
    for (std::size_t i = 0; i < left.size(); ++i)
    {
        peak = std::max ({ peak, std::abs (left[i]), std::abs (right[i]) });
        sumLeft += left[i];
        sumRight += right[i];
    }

    h.peak = dsp::gainToDb (peak);
    h.dc = dsp::gainToDb ((float) (std::max (std::abs (sumLeft), std::abs (sumRight)) / (double) left.size()));
    for (double from = 0; from < 0.3; from += 0.1) h.level = std::max (h.level, levelOf (part (left, from, 0.3), part (right, from, 0.3)));

    // It has begun once it is within 20 dB of the loudest part of its beginning.
    float early = 0;
    for (float x : part (left, 0, 0.4)) early = std::max (early, std::abs (x));
    for (float x : part (right, 0, 0.4)) early = std::max (early, std::abs (x));
    for (std::size_t i = 0; i < (std::size_t) (0.4 * rate); ++i)
        if (std::max (std::abs (left[start + i]), std::abs (right[start + i])) > early * 0.1f) { h.attack = (double) i / rate; break; }

    std::vector<float> mono;
    const auto steady = part (left, 0.15, held - 0.2), other = part (right, 0.15, held - 0.2);
    for (std::size_t i = 0; i < steady.size(); ++i) mono.push_back (steady[i] + other[i]);
    if (const auto pitch = dsp::detectRootPitch (*dsp::SampleBuffer::create (mono, {}, rate)); pitch && pitch->clarity > 0.9f)
    {
        // Many sounds have a strong octave or fifth, which says nothing about their tuning.
        const double away = pitch->semitones - key;
        for (double interval : { 0.0, 12.0, -12.0, 19.02, 24.0, -24.0 })
            if (std::abs (away - interval) < 0.6) { h.cents = (away - interval) * 100; break; }
    }

    // The partials of a stiff string are sharp, and together they don't quite repeat. One of them alone tells the truth.
    if (h.cents && std::abs (*h.cents) > 8)
        if (const double other = strongestPartial (mono, key); std::abs (other) < std::abs (*h.cents)) h.cents = other;

    h.click = findClick (part (left, 0.1, held - 0.15), key);
    if (h.click == 0) h.click = findClick (part (right, 0.1, held - 0.15), key);
    return h;
}

std::string presetText (const sampled::Sound& sound)
{
    const auto known = std::string_view ("keys bass strings brass bell lead pad pluck drum fx texture vocal").find (sound.category) != std::string_view::npos;
    return "device = instrument\ncategory = " + (known ? sound.category : std::string ("keys")) + "\nsound = " + sound.id + "\nhumanise = 0%\n";
}
}

Result<commands::PresetSound> playerFor (const sampled::Sound& sound)
{
    const auto preset = presets::parse (sound.name, juce::String::fromUTF8 (presetText (sound).c_str()));
    return preset ? PresetSound::create (*preset) : Result<PresetSound> (preset.error());
}

CheckResult checkSound (const sampled::Sound& sound, int keyStep, std::span<const int> velocities)
{
    CheckResult result;
    const auto text = sampled::readSfz (sound.file, sound.folder);
    if (! text) { result.error = text.error().message; return result; }
    result.numRegions = text->numRegions;

    const auto preset = presets::parse (sound.name, juce::String::fromUTF8 (presetText (sound).c_str()));
    if (! preset) { result.error = preset.error().message; return result; }
    const auto began = std::chrono::steady_clock::now();
    auto player = playerFor (sound);
    if (! player) { result.error = player.error().message; return result; }
    result.loadSeconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - began).count();

    const bool isDrums = sound.category == "drums";
    const bool mayBeginSlowly = std::ranges::count (std::array { "strings", "brass", "winds", "pad", "lead", "vocal", "texture", "fx" }, sound.category) > 0;
    const auto phrase = isDrums ? commands::Phrase { { { 0, 0.4, 36, 0.8f }, { 0.5, 0.4, 38, 0.8f }, { 1, 0.4, 36, 0.8f }, { 1.25, 0.2, 42, 0.8f }, { 1.5, 0.4, 38, 0.8f } }, 3 } : commands::phraseFor (*preset);
    const auto audio = player->play (phrase);
    const auto profile = dsp::profileOf (audio.left, audio.right, rate);
    result.loudness = profile.loudness;
    result.peak = profile.truePeak;

    const double held = 1.3;
    const int low = isDrums ? text->lowestKey : std::max (21, text->lowestKey), high = isDrums ? text->highestKey : std::min (108, text->highestKey);
    std::map<int, double> before;                       // the level of the last key at each velocity

    for (int key = low; key <= high; key += keyStep)
    {
        double softer = -100;

        for (int velocity : velocities)
        {
            const auto fail = [&, v = velocity] (const char* kind, double amount) { result.problems.push_back ({ kind, key, v, amount }); };
            const auto h = listen (player->play ({ { { 0, held, (float) key, (float) velocity / 127.0f } }, held + 0.2 }), key, held);
            ++result.numNotes;
            result.loudest = std::max (result.loudest, h.peak);

            // Kits leave keys empty.
            if (h.peak < -70) { if (! isDrums) fail ("silent", h.peak); continue; }
            if (h.peak > 0)    fail ("clips", h.peak);
            if (h.dc > -50)    fail ("dc", h.dc);
            if (h.level < softer - 0.5) fail ("softer", h.level - softer);
            softer = h.level;
            if (isDrums) continue;

            if (h.click > 0)          fail ("click", h.click);
            if (h.attack > 0.03 && ! mayBeginSlowly) fail ("late", h.attack * 1000);
            if (h.cents && std::abs (*h.cents) > 8) fail ("pitch", *h.cents);
            if (h.cents && std::abs (*h.cents) > std::abs (result.worstPitch)) result.worstPitch = *h.cents;
            if (const auto last = before.find (velocity); last != before.end() && std::abs (h.level - last->second) > 3 * keyStep) fail ("jump", h.level - last->second);
            before[velocity] = h.level;
        }
    }

    return result;
}

CheckResult::Verdict CheckResult::verdict() const
{
    // What only happens at the ends of the keyboard, or to soft notes, is rough and not broken.
    const auto isFault = [] (const Problem& p)
    {
        if (p.key < 36 || p.key > 96 || p.velocity < 80) return false;
        return p.kind == "click" || p.kind == "clips" || p.kind == "silent" || (p.kind == "jump" && std::abs (p.amount) > 6);
    };
    if (! error.empty() || std::ranges::any_of (problems, isFault)) return Verdict::broken;
    return problems.empty() ? Verdict::fine : Verdict::rough;
}
}
