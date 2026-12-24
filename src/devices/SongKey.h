#pragma once

#include "dsp/Processor.h"
#include <atomic>
#include <tracktion_engine/tracktion_engine.h>

namespace daw::devices
{
/** The song's key, kept where the audio thread can read it. */
class SongKey final : private juce::ValueTree::Listener
{
public:
    explicit SongKey (tracktion::engine::Edit&);
    ~SongKey() override                                 { state.removeListener (this); }

    /** Any thread. */
    void writeTo (dsp::Transport&) const;

private:
    juce::ValueTree state;
    std::atomic<std::uint32_t> packed { 0 };            // both halves have to change at once

    void read();
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
};

/** The same for somewhere else than the audio thread. */
void setKey (dsp::Transport&, const tracktion::engine::Edit&);
}
