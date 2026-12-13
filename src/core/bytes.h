// Byte formats: 24 bit mono WAV, CRC-32 and a stored (not compressed) zip. A literal port of proto/dsp.js:1053-1064
// and :1174-1202. Not for the audio thread: these functions allocate.
#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace tt
{

// A mono PCM 24 bit WAV: a 44 byte header, then round(x * 8388607) clamped to [-8388608, 8388607], little endian,
// JS rounding (dsp.js:1053-1064). x is a Float32Array in JS.
std::vector<uint8_t> wav24 (std::span<const float> x, uint32_t sr);

// CRC-32 (IEEE, as in zip), unsigned (dsp.js:1172-1179).
uint32_t crc32 (std::span<const uint8_t> data);

struct ZipFile
{
    std::string name;               // UTF-8, written as is (flag 0x0800)
    std::vector<uint8_t> data;
};

// The date written into every entry. The default is 2026-01-01 00:00:00 (dsp.js:1181 `new Date(2026, 0, 1)`).
struct ZipDate
{
    int year = 2026, month = 1, day = 1, hour = 0, minute = 0, second = 0;     // month 1..12
};

// A .zip with the files stored as they are (dsp.js:1180-1202): local headers and data, the central directory, the end record.
std::vector<uint8_t> zipStore (std::span<const ZipFile> files, const ZipDate& when = {});

} // namespace tt
