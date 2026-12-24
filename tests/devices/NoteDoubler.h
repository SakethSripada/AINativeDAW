#pragma once

#include "dsp/devices/CommonParameters.h"
#include "dsp/Processor.h"
#include <array>

namespace daw::test
{
/** A note effect for tests: plays each note as it is and again some semitones higher, and that second
    one over and over while the key is down. */
class NoteDoubler final : public dsp::Processor
{
public:
    static constexpr std::string_view typeId = "notedoubler";

    std::string_view id() const override                    { return typeId; }
    std::string_view name() const override                  { return "Note Doubler"; }
    bool changesNotes() const override                      { return true; }

    std::span<const dsp::ParameterInfo> parameters() const override
    {
        static constexpr dsp::ParameterInfo table[] {
            { .id = "interval", .name = "Interval", .min = -24, .max = 24, .defaultValue = 12, .unit = dsp::Unit::semitones, .description = "How far away the second note is." },
            { .id = "every", .name = "Every", .min = 0, .max = 4000, .unit = dsp::Unit::milliseconds, .description = "How often the second note starts again; 0 for once." },
            dsp::common::bypass };
        return table;
    }

    void prepare (const dsp::Setup& setup) override         { rate = setup.sampleRate; }
    void reset() override                                   { count = 0; }
    void setParameter (std::size_t i, float v) override     { if (i == 0) interval = v; if (i == 1) every = v; }
    void process (dsp::Block&) override                     {}

    void processNotes (dsp::Block& block, dsp::NoteOutput& output) override
    {
        const int step = every > 0 ? std::max (1, (int) (every * 0.001 * rate)) : 0;
        auto event = block.events.begin();

        for (int i = 0; i < std::max (1, block.numSamples); ++i)
        {
            for (; event != block.events.end() && event->sampleOffset <= i; ++event) handle (*event, output);

            for (auto& n : std::span (notes).first (count))
                if (++n.age == step) { end (n, i, output); start (n, i, output); }
        }
    }

private:
    struct Note { dsp::NoteEvent on; std::int32_t second = 0; int age = 0; };

    std::array<Note, 32> notes;
    std::size_t count = 0;
    std::int32_t nextId = -1;
    double rate = 48000;
    float interval = 12, every = 0;

    void start (Note& n, int sample, dsp::NoteOutput& output)
    {
        auto second = n.on;
        second.sampleOffset = sample;
        second.pitch += interval;
        second.noteId = n.second = nextId--;
        n.age = 0;
        if (! output.add (second)) n.second = 0;
    }

    static void end (Note& n, int sample, dsp::NoteOutput& output)
    {
        if (n.second != 0) output.add ({ dsp::NoteEvent::Type::off, sample, n.second });
        n.second = 0;
    }

    void handle (const dsp::NoteEvent& e, dsp::NoteOutput& output)
    {
        using Type = dsp::NoteEvent::Type;
        const auto known = std::span (notes).first (count);
        const auto note = std::find_if (known.begin(), known.end(), [&] (auto& n) { return n.on.noteId == e.noteId; });

        if (e.type == Type::allOff)
        {
            for (auto& n : known) end (n, e.sampleOffset, output);
            count = 0;
        }

        output.add (e);

        if (e.type == Type::on && count < notes.size())
        {
            notes[count] = { e };
            start (notes[count++], e.sampleOffset, output);
        }
        else if (note != known.end() && e.type == Type::off)
        {
            end (*note, e.sampleOffset, output);
            *note = notes[--count];
        }
        else if (note != known.end() && e.noteId != 0)
        {
            auto second = e;
            second.noteId = note->second;
            if (e.type == Type::slide) second.pitch += interval;
            output.add (second);
        }
    }
};
}
