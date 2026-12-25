#include "Mp3Format.h"
#include <lame.h>

namespace daw
{
namespace
{
class Mp3Writer final : public juce::AudioFormatWriter
{
public:
    using Encoder = std::unique_ptr<lame_global_flags, decltype (&lame_close)>;

    Mp3Writer (juce::OutputStream* stream, Encoder e, double rate) : AudioFormatWriter (stream, "MP3", rate, 2, 32), encoder (std::move (e)), start (stream->getPosition())
    {
        usesFloatingPointData = true;
    }

    ~Mp3Writer() override
    {
        encoded.resize (7200);              // what LAME asks for
        keep (lame_encode_flush (encoder.get(), encoded.data(), (int) encoded.size()));

        // The first frame is silent and says how long the sound is, so that players leave out the padding around it.
        encoded.resize (lame_get_lametag_frame (encoder.get(), nullptr, 0));
        const auto end = output->getPosition();
        if (encoded.empty() || ! output->setPosition (start)) return;
        keep ((int) lame_get_lametag_frame (encoder.get(), encoded.data(), encoded.size()));
        output->setPosition (end);
    }

    bool write (const int** samples, int count) override
    {
        encoded.resize ((std::size_t) (count + count / 4 + 7200));
        const auto channel = [&] (int c) { return reinterpret_cast<const float*> (samples[c]); };
        return keep (lame_encode_buffer_ieee_float (encoder.get(), channel (0), channel (1), count, encoded.data(), (int) encoded.size()));
    }

private:
    Encoder encoder;
    juce::int64 start;
    std::vector<unsigned char> encoded;

    bool keep (int size)            { return size >= 0 && output->write (encoded.data(), (std::size_t) size); }
};
}

juce::StringArray Mp3Format::getQualityOptions()
{
    juce::StringArray names;
    for (int rate : bitRates) names.add (juce::String (rate) + " kbps");
    return names;
}

std::unique_ptr<juce::AudioFormatWriter> Mp3Format::createWriterFor (std::unique_ptr<juce::OutputStream>& stream, const juce::AudioFormatWriterOptions& options)
{
    const auto rate = juce::roundToInt (options.getSampleRate());
    const int quality = options.getQualityOptionIndex();
    if (stream == nullptr || options.getNumChannels() != 2 || ! getPossibleSampleRates().contains (rate) || ! juce::isPositiveAndBelow (quality, (int) bitRates.size())) return nullptr;

    Mp3Writer::Encoder encoder { lame_init(), &lame_close };
    if (encoder == nullptr) return nullptr;
    lame_set_num_channels (encoder.get(), 2);
    lame_set_in_samplerate (encoder.get(), rate);
    lame_set_out_samplerate (encoder.get(), rate);          // or it lowers the rate for small files
    lame_set_brate (encoder.get(), bitRates[(std::size_t) quality]);
    lame_set_quality (encoder.get(), 2);                    // of the search, from 0 to 9; higher is faster
    lame_set_write_id3tag_automatic (encoder.get(), 0);
    if (lame_init_params (encoder.get()) < 0) return nullptr;
    return std::make_unique<Mp3Writer> (stream.release(), std::move (encoder), options.getSampleRate());
}
}
