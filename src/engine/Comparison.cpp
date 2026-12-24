#include "Comparison.h"

namespace daw
{
Result<std::unique_ptr<Comparison>> Comparison::create (Transport& original, const Project& originalProject, const Project& alternative)
{
    if (originalProject.edit().tempoSequence.getInternalSequence().hash() != alternative.edit().tempoSequence.getInternalSequence().hash())
        return Error { "it changes the tempo, so the two can't play side by side" };

    return std::unique_ptr<Comparison> (new Comparison (original, alternative));
}

Comparison::Comparison (Transport& o, const Project& alternative)
    : original (o), playback (alternative, o.sharedPlayback()), shared (*o.sharedPlayback())
{
    shared.isInStep = false;
    original.onAboutToPlay = [this] { start(); };
    restartMeasurement();
    update();
}

Comparison::~Comparison()
{
    original.onAboutToPlay = nullptr;
    playback.stop();
    shared.wantsAlternative = false;
    shared.isInStep = false;
    shared.originalGain = 1.0f;
}

void Comparison::update()
{
    if (playback.isPlaying() != original.isPlaying())
    {
        if (original.isPlaying()) start(); else playback.stop();
    }
    else if (original.isPlaying() && loop != original.playingLoop())
    {
        // The original's playhead may have gone to a loop that starts elsewhere.
        constexpr double tolerance = 0.05;
        follow();
        if (std::abs (playback.seconds() - original.seconds()) > tolerance) playback.setPosition (original.position());
    }

    const auto difference = matchesLoudness ? loudnessDifference().value_or (0.0f) : 0.0f;
    shared.originalGain = juce::Decibels::decibelsToGain (std::min (0.0f, difference));
    shared.alternativeGain = juce::Decibels::decibelsToGain (std::min (0.0f, -difference));
}

void Comparison::start()
{
    follow();
    playback.setPosition (original.position());
    playback.play();
}

void Comparison::follow()
{
    loop = original.playingLoop();
    playback.borrowLoop (loop);
}

void Comparison::listenToAlternative (bool shouldListen)    { shared.wantsAlternative = shouldListen; }

void Comparison::setMatchesLoudness (bool shouldMatch)
{
    matchesLoudness = shouldMatch;
    update();
}

std::optional<float> Comparison::loudnessDifference() const
{
    constexpr float quietest = -60.0f;
    const float before = shared.originalLoudness, after = shared.alternativeLoudness;
    if (before < quietest || after < quietest) return {};
    return after - before;
}

void Comparison::restartMeasurement()
{
    shared.originalLoudness = shared.alternativeLoudness = -100.0f;
    ++shared.measurement;
}
}
