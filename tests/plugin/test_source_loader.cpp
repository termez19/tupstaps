// decodeAudioFile: wav files written by the test itself into the system temp folder (no audio in git).
#include <cmath>

#include <catch2/catch_test_macros.hpp>
#include <juce_audio_formats/juce_audio_formats.h>

#include "plugin/engine/SourceLoader.h"
#include "tests/plugin/PluginTestSupport.h"

using tt::plugin::decodeAudioFile;
using tt::test::plugin_support::PluginTestFixture;

namespace
{

// A temp folder that is deleted with the object.
struct TempDir
{
    TempDir()
        : dir (juce::File::getSpecialLocation (juce::File::tempDirectory)
                   .getNonexistentChildFile ("zz_tupstaps_source_loader", "", false))
    {
        dir.createDirectory();
    }
    ~TempDir() { dir.deleteRecursively(); }
    juce::File dir;
};

float signal (int ch, int i)
{
    return 0.6f * std::sin (0.01f * static_cast<float> (i) * static_cast<float> (ch + 1)) + 0.1f * static_cast<float> (ch);
}

bool writeWav (const juce::File& f, double sr, int channels, int bits, int frames)
{
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> stream = f.createOutputStream();
    if (stream == nullptr)
        return false;
    auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions {}
                                                   .withSampleRate (sr)
                                                   .withNumChannels (channels)
                                                   .withBitsPerSample (bits));
    if (writer == nullptr)
        return false;
    juce::AudioBuffer<float> buf (channels, frames);
    for (int c = 0; c < channels; ++c)
        for (int i = 0; i < frames; ++i)
            buf.setSample (c, i, signal (c, i));
    return writer->writeFromAudioSampleBuffer (buf, 0, frames);   // the writer closes the file when it is destroyed
}

} // namespace

TEST_CASE_METHOD (PluginTestFixture, "source loader: wav 16 and 24 bit, mono and stereo, 44100 and 48000", "[plugin][source]")
{
    TempDir tmp;
    for (int bits : { 16, 24 })
        for (int channels : { 1, 2 })
            for (double sr : { 44100.0, 48000.0 })
            {
                const int frames = 5000;
                const auto f = tmp.dir.getChildFile ("t.wav");
                f.deleteFile();
                REQUIRE (writeWav (f, sr, channels, bits, frames));

                const auto r = decodeAudioFile (f);
                INFO ("bits " << bits << " channels " << channels << " sr " << sr);
                REQUIRE (r.ok);
                CHECK (r.error.isEmpty());
                CHECK_FALSE (r.truncated);
                CHECK (r.sampleRate == sr);
                REQUIRE (static_cast<int> (r.channels.size()) == channels);
                const double step = 1.0 / (bits == 16 ? 32768.0 : 8388608.0);
                for (int c = 0; c < channels; ++c)
                {
                    REQUIRE (static_cast<int> (r.channels[static_cast<size_t> (c)].size()) == frames);
                    double worst = 0.0;
                    for (int i = 0; i < frames; ++i)
                        worst = std::max (worst, std::abs (static_cast<double> (r.channels[static_cast<size_t> (c)][static_cast<size_t> (i)])
                                                           - static_cast<double> (signal (c, i))));
                    CHECK (worst <= step);
                }
            }
}

TEST_CASE_METHOD (PluginTestFixture, "source loader: a file longer than 95 s is cut", "[plugin][source]")
{
    TempDir tmp;
    const double sr = 8000.0;   // a low rate keeps the file small
    const int frames = static_cast<int> (100.0 * sr);
    const auto f = tmp.dir.getChildFile ("long.wav");
    REQUIRE (writeWav (f, sr, 1, 16, frames));
    const auto r = decodeAudioFile (f);
    REQUIRE (r.ok);
    CHECK (r.truncated);
    REQUIRE (r.channels.size() == 1);
    CHECK (r.channels[0].size() == static_cast<size_t> (95.0 * sr));
    CHECK (std::abs (r.channels[0][1234] - signal (0, 1234)) <= 1.0f / 32768.0f);
}

TEST_CASE_METHOD (PluginTestFixture, "source loader: a file of exactly 95 s is not marked as cut", "[plugin][source]")
{
    TempDir tmp;
    const double sr = 8000.0;
    const auto f = tmp.dir.getChildFile ("edge.wav");
    REQUIRE (writeWav (f, sr, 1, 16, static_cast<int> (95.0 * sr)));
    const auto r = decodeAudioFile (f);
    REQUIRE (r.ok);
    CHECK_FALSE (r.truncated);
    CHECK (r.channels[0].size() == static_cast<size_t> (95.0 * sr));
}

TEST_CASE_METHOD (PluginTestFixture, "source loader: bad files give an error text", "[plugin][source]")
{
    TempDir tmp;

    SECTION ("a path that does not exist")
    {
        const auto r = decodeAudioFile (tmp.dir.getChildFile ("nope.wav"));
        CHECK_FALSE (r.ok);
        CHECK (r.error.isNotEmpty());
        CHECK (r.channels.empty());
    }
    SECTION ("a folder")
    {
        const auto r = decodeAudioFile (tmp.dir);
        CHECK_FALSE (r.ok);
        CHECK (r.error.isNotEmpty());
    }
    SECTION ("a text file, also with a wav name")
    {
        for (const char* name : { "a.txt", "fake.wav" })
        {
            const auto f = tmp.dir.getChildFile (name);
            REQUIRE (f.replaceWithText ("this is not audio, just some words"));
            const auto r = decodeAudioFile (f);
            CHECK_FALSE (r.ok);
            CHECK (r.error.isNotEmpty());
        }
    }
    SECTION ("an empty file")
    {
        const auto f = tmp.dir.getChildFile ("empty.wav");
        REQUIRE (f.replaceWithData ("", 0));
        CHECK_FALSE (decodeAudioFile (f).ok);
    }
    SECTION ("a wav with no samples")
    {
        const auto f = tmp.dir.getChildFile ("zero.wav");
        REQUIRE (writeWav (f, 48000.0, 1, 16, 0));
        const auto r = decodeAudioFile (f);
        CHECK_FALSE (r.ok);
        CHECK (r.error.isNotEmpty());
    }
    SECTION ("a wav cut in the middle of its header")
    {
        const auto good = tmp.dir.getChildFile ("good.wav");
        REQUIRE (writeWav (good, 48000.0, 1, 16, 100));
        juce::MemoryBlock data;
        REQUIRE (good.loadFileAsData (data));
        for (size_t len : { size_t (4), size_t (12), size_t (20), size_t (30) })
        {
            const auto f = tmp.dir.getChildFile ("cut.wav");
            REQUIRE (f.replaceWithData (data.getData(), len));
            const auto r = decodeAudioFile (f);
            INFO ("len " << len);
            CHECK_FALSE (r.ok);   // an error, never a crash
        }
    }
}
