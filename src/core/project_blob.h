// The project as bytes: the session JSON and the source (mono, 24 bit) in one blob, and back. Pure C++, no JUCE.
// Both directions are for the message thread (they allocate). unpackProject reads untrusted input: every length is
// checked against the rest of the data before it is used, nothing reads past the end, nothing throws on bad input.
//
// Layout (all integers little endian):
//   0   4  magic "TTP1"
//   4   4  version (1)
//   8   4  jsonLen
//   12  4  nameLen
//   16  8  sample rate of the source (IEEE 754 double)
//   24  4  sampleCount
//   28  jsonLen bytes   JSON (UTF-8)
//       nameLen bytes   name (UTF-8)
//       3 * sampleCount bytes   PCM 24 bit signed, little endian (sample * 8388608 as an integer)
// The blob ends right after the PCM: a longer blob is an error.
#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace tt
{

inline constexpr uint32_t kProjectBlobVersion = 1;
inline constexpr size_t kProjectBlobMaxBytes = 32u * 1024u * 1024u;   // the whole blob
inline constexpr size_t kProjectMaxJsonBytes = 4u * 1024u * 1024u;
inline constexpr size_t kProjectMaxSamples = 90u * 48000u;            // 90 s at 48000 Hz (4 320 000)

// Puts every sample on the 24 bit grid 2^23: x = clamp (jsRound (x * 8388608), -8388607, 8388607) / 8388608.
// Such numbers are stored in a float exactly, so applying it again changes nothing. NaN becomes 0.
void quantize24 (std::span<float> x);

struct ProjectData
{
    std::string json;           // the session JSON, as is
    std::string name;           // the name of the source file or of the project
    std::vector<float> source;  // mono; written as 24 bit, so it should be on the grid of quantize24
    double sr = 48000.0;
};

// Empty vector when the data does not fit the limits (json, source length, blob size) or sr is not a finite number > 0.
// A sample is rounded to the 24 bit grid and clamped to [-8388608, 8388607]; NaN is written as 0.
std::vector<uint8_t> packProject (const ProjectData& project);

struct UnpackResult
{
    bool ok = false;
    std::string error;      // when !ok: what is wrong (the text can go to the user)
    ProjectData project;    // when ok
};

UnpackResult unpackProject (std::span<const uint8_t> blob);

} // namespace tt
