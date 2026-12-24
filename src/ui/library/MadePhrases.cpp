#include "MadePhrases.h"

namespace daw::ui
{
namespace
{
/** Everything that the audio depends on. A preset that was changed has another text. */
std::string keyOf (const MadePhrases::Wanted& w)
{
    const auto text = juce::String::fromUTF8 (w.preset.toString().c_str());
    return w.id + "\n" + w.fit.toText() + "\n" + std::to_string (text.hashCode64());
}

constexpr int bits = 16;
}

MadePhrases::MadePhrases (juce::File f) : folder (std::move (f)), worker ([this] { run(); }) {}

MadePhrases::~MadePhrases()
{
    {
        const std::scoped_lock hold (mutex);
        isClosing = true;
        ++round;
    }
    woken.notify_all();
    worker.join();
}

MadePhrases::Audio MadePhrases::find (const Wanted& wanted) const
{
    const auto key = keyOf (wanted);
    const std::scoped_lock hold (mutex);
    const auto found = std::ranges::find (kept, key, &std::pair<std::string, Audio>::first);
    if (found == kept.end()) return nullptr;
    kept.splice (kept.begin(), kept, found);
    return kept.front().second;
}

void MadePhrases::remember (const std::string& key, Audio audio)
{
    const std::scoped_lock hold (mutex);
    std::erase_if (kept, [&] (auto& k) { return k.first == key; });
    kept.emplace_front (key, std::move (audio));
    if (kept.size() > mostInMemory) kept.pop_back();
}

void MadePhrases::keep (const Wanted& wanted, commands::StereoAudio audio)
{
    const auto key = keyOf (wanted);
    auto shared = std::make_shared<const commands::StereoAudio> (std::move (audio));
    remember (key, shared);
    if (folder != juce::File()) write (fileFor (key), *shared);
}

MadePhrases::Audio MadePhrases::load (const Wanted& wanted)
{
    if (auto known = find (wanted)) return known;
    if (folder == juce::File()) return nullptr;
    const auto key = keyOf (wanted);
    auto known = read (fileFor (key));
    if (known != nullptr) remember (key, known);
    return known;
}

MadePhrases::Audio MadePhrases::make (const Wanted& wanted, const std::function<bool()>& shouldStop)
{
    if (auto known = load (wanted)) return known;
    commands::StereoAudio audio;
    const auto status = commands::auditionPreset (wanted.preset, [&] (auto left, auto right)
    {
        audio.left.insert (audio.left.end(), left.begin(), left.end());
        audio.right.insert (audio.right.end(), right.begin(), right.end());
        return ! shouldStop || ! shouldStop();
    }, wanted.fit);

    if (! status || audio.left.empty() || (shouldStop && shouldStop())) return nullptr;
    keep (wanted, std::move (audio));
    return find (wanted);
}

void MadePhrases::makeSoon (std::vector<Wanted> wanted)
{
    {
        const std::scoped_lock hold (mutex);
        queue.assign (std::make_move_iterator (wanted.begin()), std::make_move_iterator (wanted.end()));
        ++round;
    }
    woken.notify_one();
}

void MadePhrases::finish()
{
    for (;;)
    {
        {
            const std::scoped_lock hold (mutex);
            if (queue.empty() && ! isBusy) return;
        }
        std::this_thread::sleep_for (std::chrono::milliseconds (2));
    }
}

void MadePhrases::run()
{
    juce::Thread::setCurrentThreadName ("Sound examples");
    if (folder != juce::File()) tidyFolder();
    std::unique_lock hold (mutex);

    while (! isClosing)
    {
        if (queue.empty()) { isBusy = false; woken.wait (hold); continue; }
        const auto wanted = std::move (queue.front());
        queue.pop_front();
        const int now = round;
        isBusy = true;
        hold.unlock();

        // One that is under way is finished when others are wanted, unless there is nobody left to hear it.
        (void) make (wanted, [this, now] { const std::scoped_lock look (mutex); return isClosing || round > now + 3; });
        hold.lock();
    }
}

//==============================================================================
juce::File MadePhrases::fileFor (const std::string& key) const
{
    return folder.getChildFile (juce::String::toHexString (juce::String::fromUTF8 (key.c_str()).hashCode64()) + ".wav");
}

MadePhrases::Audio MadePhrases::read (const juce::File& file) const
{
    if (! file.existsAsFile()) return nullptr;
    juce::WavAudioFormat format;
    const std::unique_ptr<juce::AudioFormatReader> reader (format.createReaderFor (file.createInputStream().release(), true));
    if (reader == nullptr || reader->numChannels != 2 || reader->lengthInSamples <= 0) return nullptr;

    auto audio = std::make_shared<commands::StereoAudio>();
    const auto length = (std::size_t) reader->lengthInSamples;
    audio->left.resize (length);
    audio->right.resize (length);
    float* const channels[] { audio->left.data(), audio->right.data() };
    if (! reader->read (channels, 2, 0, (int) length)) return nullptr;
    file.setLastAccessTime (juce::Time::getCurrentTime());
    return audio;
}

void MadePhrases::write (const juce::File& file, const commands::StereoAudio& audio) const
{
    if (! folder.createDirectory()) return;
    const juce::TemporaryFile temporary (file);         // two programs may be at it
    {
        std::unique_ptr<juce::OutputStream> stream = temporary.getFile().createOutputStream();
        if (stream == nullptr) return;
        juce::WavAudioFormat format;
        const auto writer = format.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (commands::PresetSound::sampleRate).withNumChannels (2).withBitsPerSample (bits));
        if (writer == nullptr) return;
        const float* const channels[] { audio.left.data(), audio.right.data() };
        if (! writer->writeFromFloatArrays (channels, 2, (int) audio.left.size())) return;
    }
    temporary.overwriteTargetFileWithTemporary();
}

/** Those that nobody has heard for the longest go first. */
void MadePhrases::tidyFolder() const
{
    auto files = folder.findChildFiles (juce::File::findFiles, false, "*.wav");
    std::sort (files.begin(), files.end(), [] (auto& a, auto& b) { return a.getLastAccessTime() > b.getLastAccessTime(); });
    juce::int64 total = 0;
    for (auto& f : files) if ((total += f.getSize()) > mostOnDisk) f.deleteFile();
}
}
