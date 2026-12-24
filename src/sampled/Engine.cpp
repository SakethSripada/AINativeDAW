#include "Engine.h"
#include <algorithm>
#include <cmath>
#include <sfizz.hpp>

namespace daw::sampled
{
Engine::Engine (std::shared_ptr<const SfzSound> s) : source (std::move (s)), player (std::make_unique<sfz::Sfizz>())
{
    player->setSamplesPerBlock (blockSize);
}

Engine::~Engine() = default;

Result<std::unique_ptr<Engine>> Engine::load (std::shared_ptr<const SfzSound> sound)
{
    std::unique_ptr<Engine> engine (new Engine (std::move (sound)));

    try
    {
        if (! engine->player->loadSfzString (utf8 (engine->source->file), engine->source->text) || engine->player->getNumRegions() == 0)
            return Error { "none of its samples can be read" };
    }
    catch (const std::exception&)
    {
        return Error { "it can't be read" };
    }

    return engine;
}

int Engine::numSamples() const                          { return (int) player->getNumPreloadedSamples(); }
int Engine::numVoices() const                           { return player->getNumActiveVoices(); }

void Engine::prepare (double sampleRate, bool isOffline, int voices)
{
    player->setSampleRate ((float) sampleRate);
    if (player->getNumVoices() != voices) player->setNumVoices (voices);
    if (isOffline) player->enableFreeWheeling();
    else           player->disableFreeWheeling();
    restart (0);
}

void Engine::restart (float cents)
{
    player->restart();
    player->setHostShape ({});
    lastCents = cents;
    numCalls = 0;
}

/** Random numbers belong to the thread, so each call that may draw some starts from a number of its own. */
void Engine::seed()                                     { sfz::Sfizz::seedRandom (++numCalls * 2654435761u); }

static sfz::NoteDetail detailOf (const Engine::Note& n)
{
    sfz::NoteDetail detail;
    detail.id = n.id;
    detail.cents = n.cents;
    detail.pan = n.pan;
    detail.gain = n.gain;
    detail.skipSeconds = n.skipSeconds;
    return detail;
}

void Engine::start (const Note& note, int time)
{
    seed();
    player->setNextNote (detailOf (note));
    player->hdNoteOn (time, note.key, note.velocity);
}

void Engine::end (const Note& note, int time)
{
    seed();
    player->setNextNote (detailOf (note));
    player->hdNoteOff (time, note.key, 0);
}

void Engine::slide (int id, float cents, float seconds, int time)   { player->glideNote (time, id, cents, seconds); }
void Engine::cut (int id, int time)                                 { player->cutNote (time, id); }

void Engine::setController (int number, float value, int time)
{
    seed();
    player->setNextNote ({});
    player->hdcc (time, number, value);
}

void Engine::setPressure (float value, int time)        { player->channelAftertouch (time, (int) std::lround (value * 127)); }
void Engine::setKeyPressure (int key, float value, int time) { player->polyAftertouch (time, key, (int) std::lround (value * 127)); }

void Engine::setShape (const Shape& s)
{
    sfz::HostShape shape;
    shape.attackSeconds = s.attackSeconds;
    shape.releaseScale = s.releaseScale;
    shape.vibratoCents = s.vibratoCents;
    shape.vibratoHertz = s.vibratoHertz;
    shape.fromCents = lastCents;
    shape.toCents = lastCents = s.cents;
    player->setHostShape (shape);
}

bool Engine::render (float* left, float* right)
{
    // Not even 64 notes at full scale are louder.
    constexpr float loudest = 64;

    seed();
    float* outputs[] { left, right };
    player->renderBlock (outputs, blockSize);

    const auto isSound = [] (float x) { return std::abs (x) <= loudest; };                   // false for what isn't a number
    if (std::all_of (left, left + blockSize, isSound) && std::all_of (right, right + blockSize, isSound)) return true;

    for (auto* side : outputs) std::fill_n (side, blockSize, 0.0f);
    restart (lastCents);
    return false;
}
}
