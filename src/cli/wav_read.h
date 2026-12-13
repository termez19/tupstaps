// WAV reader of the command line: a port of the fallback parser of the prototype (proto/index.html:1541-1567).
// PCM 8, 16, 24, 32 bit, float 32 and 64 bit, WAVE_FORMAT_EXTENSIBLE, any number of channels. No JUCE.
#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace ttcli
{

struct WavData
{
    std::vector<std::vector<float>> channels;   // one vector per channel, all the same length
    double sampleRate = 0;
};

// Returns false and sets `error` (a plain sentence) when the bytes are not a WAV that can be read. Never throws on
// bad input, never reads past the end.
bool parseWav (std::span<const uint8_t> bytes, WavData& out, std::string& error);

// The same for a file on disk; an unreadable file is an error too.
bool readWavFile (const std::string& path, WavData& out, std::string& error);

} // namespace ttcli
