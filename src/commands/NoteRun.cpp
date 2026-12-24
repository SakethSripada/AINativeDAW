#include "NoteRun.h"
#include <algorithm>

namespace daw::commands
{
using dsp::NoteEvent;

std::unique_ptr<dsp::Processor> copyForNotes (const devices::DevicePlugin& device, const dsp::Setup& setup, bool withAutomation)
{
    auto copy = device.type()->create();

    for (std::size_t i = 0; i < copy->parameters().size(); ++i)
    {
        const auto& p = *device.parameters()[i];
        copy->setParameter (i, withAutomation ? p.getCurrentBaseValue() : p.getCurrentExplicitValue());
    }

    for (std::size_t i = 0; i < copy->data().size(); ++i)
    {
        auto data = copy->prepareData (i, device.dataText (i)).data;
        copy->setData (i, data != nullptr ? std::move (data) : copy->prepareData (i, {}).data);
    }

    copy->prepare (setup);
    return copy;
}

std::vector<NoteEvent> runNoteEffects (std::span<dsp::Processor* const> effects, std::span<const NoteEvent> events,
                                       const dsp::Setup& setup, dsp::Transport transport, int numSamples)
{
    std::vector<NoteEvent> notes (events.begin(), events.end()), output, room (1024), here;
    const double beatsPerSample = transport.beatsPerMinute / (60 * setup.sampleRate), startBeat = transport.beatPosition;

    for (auto* effect : effects)
    {
        output.clear();
        auto next = notes.cbegin();

        for (int start = 0; start < numSamples; start += setup.maxBlockSize)
        {
            dsp::Block block;
            block.numSamples = std::min (setup.maxBlockSize, numSamples - start);
            const bool isLast = start + block.numSamples >= numSamples;
            here.clear();

            for (; next != notes.cend() && next->sampleOffset < start + block.numSamples; ++next)
            {
                here.push_back (*next);
                here.back().sampleOffset -= start;
            }

            if (isLast)
            {
                NoteEvent end;
                end.type = NoteEvent::Type::allOff;
                end.sampleOffset = block.numSamples - 1;
                here.push_back (end);
            }

            block.events = here;
            block.transport = transport;
            block.transport.beatPosition = startBeat + start * beatsPerSample;
            dsp::NoteOutput written (room);
            effect->processNotes (block, written);

            for (auto e : written.written())
            {
                e.sampleOffset += start;
                output.push_back (e);
            }
        }

        // The next one takes ids above 0 as notes that come in, and its own are below.
        for (auto& e : output)
            if (e.noteId != 0) e.noteId = e.noteId < 0 ? -2 * e.noteId + 1 : 2 * e.noteId;

        notes.swap (output);
    }

    return notes;
}
}
