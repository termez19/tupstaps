#include "plugin/engine/SourceLoader.h"

#include <algorithm>
#include <cmath>
#include <memory>

#include <juce_audio_formats/juce_audio_formats.h>

namespace tt::plugin
{
namespace
{

constexpr double kMaxSampleRate = 768000.0;
constexpr juce::int64 kMaxTotalSamples = 96ll * 1000 * 1000;   // frames * channels: about 384 MB of floats at most
constexpr int kChunk = 1 << 16;

DecodedAudio fail (const juce::String& text)
{
    DecodedAudio r;
    r.error = text;
    return r;
}

} // namespace

DecodedAudio decodeAudioFile (const juce::File& file)
{
    if (! file.existsAsFile())
        return fail ("The file does not exist: " + file.getFileName());

    juce::AudioFormatManager manager;
    manager.registerBasicFormats();   // WAV, AIFF, FLAC, Ogg, CoreAudio on macOS (MP3 among them)
    std::unique_ptr<juce::AudioFormatReader> reader (manager.createReaderFor (file));
    if (reader == nullptr)
        return fail ("This file is not an audio file that can be read: " + file.getFileName());

    const double sr = reader->sampleRate;
    const int numChannels = static_cast<int> (reader->numChannels);
    if (! std::isfinite (sr) || sr <= 0.0)
        return fail ("The audio file has no sample rate");
    if (sr > kMaxSampleRate)
        return fail ("The sample rate of the audio file is too high");
    if (numChannels <= 0)
        return fail ("The audio file has no channels");
    if (numChannels > kMaxSourceChannels)
        return fail ("The audio file has too many channels");
    if (reader->lengthInSamples <= 0)
        return fail ("The audio file has no samples");

    const auto limit = static_cast<juce::int64> (std::ceil (kMaxSourceSeconds * sr));
    const juce::int64 frames = std::min (reader->lengthInSamples, limit);
    if (frames * numChannels > kMaxTotalSamples)
        return fail ("The audio file is too big to read");

    DecodedAudio r;
    r.sampleRate = sr;
    r.truncated = reader->lengthInSamples > frames;
    r.channels.assign (static_cast<size_t> (numChannels), std::vector<float>());
    for (auto& c : r.channels)
        c.resize (static_cast<size_t> (frames));

    std::vector<float*> dest (static_cast<size_t> (numChannels));
    for (juce::int64 pos = 0; pos < frames; pos += kChunk)
    {
        const int n = static_cast<int> (std::min<juce::int64> (kChunk, frames - pos));
        for (size_t c = 0; c < dest.size(); ++c)
            dest[c] = r.channels[c].data() + pos;
        if (! reader->read (dest.data(), numChannels, pos, n))
            return fail ("The audio file could not be read to the end");
    }

    // A decoder can give NaN or inf on a damaged file: the core gets finite numbers only.
    for (auto& c : r.channels)
        for (float& v : c)
            if (! std::isfinite (v))
                v = 0.0f;

    r.ok = true;
    return r;
}

} // namespace tt::plugin
