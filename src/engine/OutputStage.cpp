#include "OutputStage.h"
#include "dsp/dynamics/LoudnessMeter.h"
#include "engine/OutputLoudness.h"
#include <tracktion_graph/tracktion_graph.h>

namespace daw
{
namespace
{
constexpr auto relaxed = std::memory_order_relaxed;

class StageNode final : public te::graph::Node
{
public:
    StageNode (std::unique_ptr<Node> source, te::graph::PlayHead& p, OutputStage::Role r, std::shared_ptr<SharedPlayback> s, std::shared_ptr<OutputLoudness> l, double sampleRate)
        : input (std::move (source)), playHead (p), role (r), shared (std::move (s)), loudness (std::move (l)), fadeStep ((float) (1.0 / (fadeSeconds * sampleRate)))
    {
        meter.prepare (sampleRate);
        gain = targetGain();
        shared->measurement.fetch_add (1, relaxed);
    }

    te::graph::NodeProperties getNodeProperties() override
    {
        auto properties = input->getNodeProperties();
        if (properties.nodeID != 0) te::hash_combine (properties.nodeID, (std::size_t) 5120873361);
        return properties;
    }

    std::vector<Node*> getDirectInputNodes() override   { return { input.get() }; }
    bool isReadyToProcess() override                    { return input->hasProcessed(); }

    void process (ProcessContext& pc) override
    {
        const auto source = input->getProcessedOutput();
        const auto channels = std::min (source.audio.getNumChannels(), pc.buffers.audio.getNumChannels());
        const auto frames = pc.buffers.audio.getNumFrames();
        pc.buffers.midi.copyFrom (source.midi);

        if (isOriginal()) publish (pc.referenceSampleRange.getStart()); else follow (pc.referenceSampleRange);
        if (channels > 0 && shared->isInStep.load (relaxed)) measure (source.audio.getIterator (0).sample, source.audio.getIterator (std::min (channels - 1, 1u)).sample, (int) frames);

        const float target = targetGain();

        for (choc::buffer::FrameCount i = 0; i < frames; ++i)
        {
            gain += juce::jlimit (-fadeStep, fadeStep, target - gain);
            for (choc::buffer::ChannelCount c = 0; c < channels; ++c) pc.buffers.audio.getSample (c, i) = source.audio.getSample (c, i) * gain;
        }

        // Only one of the two is heard, and they play one after the other.
        const auto& out = pc.buffers.audio;
        if (channels > 0 && target > 0.0f) loudness->process (out.getIterator (0).sample, out.getIterator (std::min (channels - 1, 1u)).sample, (int) frames);
    }

private:
    static constexpr double fadeSeconds = 0.01;

    std::unique_ptr<Node> input;
    te::graph::PlayHead& playHead;
    const OutputStage::Role role;
    std::shared_ptr<SharedPlayback> shared;
    std::shared_ptr<OutputLoudness> loudness;
    dsp::LoudnessMeter meter;
    const float fadeStep;
    float gain = 1.0f;
    int measurement = 0;

    bool isOriginal() const         { return role == OutputStage::Role::original; }

    /** The original is heard unless the alternative is wanted and can take over. */
    float targetGain() const
    {
        const bool isAlternativeHeard = shared->wantsAlternative.load (relaxed) && shared->isInStep.load (relaxed);
        if (isAlternativeHeard == isOriginal()) return 0.0f;
        return (isOriginal() ? shared->originalGain : shared->alternativeGain).load (relaxed);
    }

    void publish (std::int64_t reference)
    {
        const auto loop = playHead.isLooping() ? playHead.getLoopRange() : juce::Range<std::int64_t>();
        shared->position.store (playHead.referenceSamplePositionToTimelinePosition (reference), relaxed);
        shared->reference.store (reference, relaxed);
        shared->loopStart.store (loop.getStart(), relaxed);
        shared->loopEnd.store (loop.getEnd(), relaxed);
        shared->isPlaying.store (playHead.isPlaying(), relaxed);
    }

    void follow (juce::Range<std::int64_t> block)
    {
        const auto elapsed = block.getStart() - shared->reference.load (relaxed);
        const bool isCurrent = std::abs (elapsed) <= 4 * std::max<std::int64_t> (block.getLength(), 1024);

        // An original that has gone away or stopped has nothing to follow.
        if (! shared->isPlaying.load (relaxed) || ! playHead.isPlaying() || ! isCurrent) return shared->isInStep.store (false, relaxed);

        const juce::Range<std::int64_t> loop { shared->loopStart.load (relaxed), shared->loopEnd.load (relaxed) };
        auto wanted = shared->position.load (relaxed) + elapsed;
        if (! loop.isEmpty()) wanted = te::graph::PlayHead::linearPositionToLoopPosition (wanted, loop);

        auto distance = std::abs (playHead.referenceSamplePositionToTimelinePosition (block.getStart()) - wanted);
        if (! loop.isEmpty()) distance = std::min (distance, std::abs (loop.getLength() - distance));

        // The two clocks are rounded separately, so they may differ by one sample.
        const bool isAligned = distance <= 1;
        shared->isInStep.store (isAligned, relaxed);
        if (! isAligned) playHead.setPosition (wanted - (block.getStart() - playHead.getReferenceSampleRange().getStart()));
    }

    void measure (const float* left, const float* right, int frames)
    {
        // Loudness only compares if both are measured over the same music.
        if (const int wanted = shared->measurement.load (relaxed); std::exchange (measurement, wanted) != wanted) meter.reset();
        if (meter.process (left, right, frames)) (isOriginal() ? shared->originalLoudness : shared->alternativeLoudness).store (meter.integrated(), relaxed);
    }
};
}

OutputStage::OutputStage (te::Edit& e, Role r, std::shared_ptr<SharedPlayback> s) : edit (e), role (r), shared (std::move (s))
{
    edit.getTransport().addListener (this);
    install();
}

OutputStage::~OutputStage()
{
    edit.getTransport().removeListener (this);
    if (auto* context = edit.getCurrentPlaybackContext()) context->setInsertOptionalLastStageNodeForDeviceCallback ({});
}

void OutputStage::install()
{
    auto* context = edit.getCurrentPlaybackContext();
    if (context == nullptr) return;

    context->setInsertOptionalLastStageNodeForDeviceCallback ([playing = shared, as = role, loudness = OutputLoudness::of (edit.engine), context, &devices = edit.engine.getDeviceManager()] (te::OutputDevice& device, const te::CreateNodeParams&, std::unique_ptr<te::graph::Node> node)
        -> std::unique_ptr<te::graph::Node>
    {
        // Only one device can say where playback is, and other outputs are for cues and MIDI.
        if (node == nullptr || devices.getDefaultWaveOutDeviceID() != device.getDeviceID()) return node;
        return std::make_unique<StageNode> (std::move (node), *context->getNodePlayHead(), as, playing, loudness, devices.getSampleRate());
    });

    // Tracktion tells about a new context after building its first graph.
    edit.restartPlayback();
}
}
