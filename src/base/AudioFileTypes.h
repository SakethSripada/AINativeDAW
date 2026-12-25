#pragma once

#include <juce_core/juce_core.h>

/** The audio files that this application opens. Whoever asks for a file, or is given one, goes by this list. */
namespace daw::audiofiles
{
/** With semicolons between them, as juce::File::hasFileExtension takes them. macOS itself reads what is in M4A and CAF files,
    which includes Apple's loops. */
#if JUCE_MAC
inline constexpr const char* extensions = "wav;bwf;aif;aiff;flac;ogg;mp3;m4a;aac;caf;aifc";
inline constexpr const char* patterns = "*.wav;*.bwf;*.aif;*.aiff;*.flac;*.ogg;*.mp3;*.m4a;*.aac;*.caf;*.aifc";
inline constexpr const char* names = "WAV, AIFF, FLAC, MP3, OGG, M4A and CAF";
#else
inline constexpr const char* extensions = "wav;bwf;aif;aiff;flac;ogg;mp3";
inline constexpr const char* patterns = "*.wav;*.bwf;*.aif;*.aiff;*.flac;*.ogg;*.mp3";
inline constexpr const char* names = "WAV, AIFF, FLAC, MP3 and OGG";
#endif

inline bool canOpen (const juce::File& file)        { return file.hasFileExtension (extensions); }

/** Sound that is in a form which isn't read here, so that people can be told. */
inline bool isOtherAudio (const juce::File& file)
{
    return ! canOpen (file) && file.hasFileExtension ("wave;m4a;aac;caf;aifc;alac;wma;opus;oga;ape;wv;rx2;rex;rcy;acid;w64;rf64;au;snd;amr;mp2;mp4;mov;m4v");
}
}
