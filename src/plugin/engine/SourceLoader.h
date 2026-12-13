// Reads an audio file from disk as it is: the channels as floats and the sample rate of the file. No mono mix, no
// resampling (that is core/source_prep). Only the first 95 seconds are read: the core takes 90 s. For the message
// thread or a worker thread (it reads the disk and allocates), never for the audio thread. Reads untrusted files:
// a missing file, a file that is not audio, no channels, no samples or a rate of 0 is an error with a text, not a crash.
#pragma once

#include <vector>

#include <juce_core/juce_core.h>

namespace tt::plugin
{

inline constexpr double kMaxSourceSeconds = 95.0;   // more than the 90 s of the core, so that it can cut itself
inline constexpr int kMaxSourceChannels = 16;

struct DecodedAudio
{
    bool ok = false;
    juce::String error;                         // when !ok: a text for the user
    std::vector<std::vector<float>> channels;   // when ok: every channel has the same length (at least 1 sample)
    double sampleRate = 0.0;                    // when ok: the rate of the file, > 0
    bool truncated = false;                     // when ok: the file was longer than 95 s and was cut
};

// WAV, AIFF, FLAC, MP3 (and CoreAudio formats on macOS), by what is inside the file, not by the extension.
DecodedAudio decodeAudioFile (const juce::File& file);

} // namespace tt::plugin
