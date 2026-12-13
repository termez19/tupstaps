#include "wav_read.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>

namespace ttcli
{
namespace
{

uint32_t u32 (const uint8_t* p) { return uint32_t (p[0]) | uint32_t (p[1]) << 8 | uint32_t (p[2]) << 16 | uint32_t (p[3]) << 24; }
uint16_t u16 (const uint8_t* p) { return uint16_t (p[0] | p[1] << 8); }

bool tagIs (const uint8_t* p, const char* t) { return std::memcmp (p, t, 4) == 0; }

} // namespace

// index.html:1541-1567 (parseWav)
bool parseWav (std::span<const uint8_t> bytes, WavData& out, std::string& error)
{
    const std::size_t size = bytes.size();
    const uint8_t* b = bytes.data();
    if (size < 12 || ! tagIs (b, "RIFF") || ! tagIs (b + 8, "WAVE"))
    {
        error = "not a WAV file";
        return false;
    }

    struct Fmt { uint32_t code = 0, ch = 0, sr = 0, bits = 0, sub = 0; };
    Fmt fmt;
    bool haveFmt = false, haveData = false;
    std::size_t dataAt = 0, dataLen = 0;

    std::size_t o = 12;
    while (o + 8 <= size)
    {
        const uint32_t len = u32 (b + o + 4);
        const std::size_t body = o + 8;
        if (tagIs (b + o, "fmt "))
        {
            if (len < 16 || body + 16 > size)
            {
                error = "the fmt part of the WAV is cut short";
                return false;
            }
            fmt.code = u16 (b + body);
            fmt.ch = u16 (b + body + 2);
            fmt.sr = u32 (b + body + 4);
            fmt.bits = u16 (b + body + 14);
            fmt.sub = (len >= 26 && body + 26 <= size) ? u16 (b + body + 24) : 0;
            haveFmt = true;
        }
        else if (tagIs (b + o, "data"))
        {
            dataAt = body;
            dataLen = std::min<std::size_t> (len, size - body);
            haveData = true;
        }
        o = body + std::size_t (len) + (len & 1u);
    }
    if (! haveFmt || ! haveData)
    {
        error = "the WAV has no fmt or data part";
        return false;
    }

    const uint32_t code = fmt.code == 0xFFFE ? fmt.sub : fmt.code;
    const bool pcm = code == 1 && (fmt.bits == 8 || fmt.bits == 16 || fmt.bits == 24 || fmt.bits == 32);
    const bool flt = code == 3 && (fmt.bits == 32 || fmt.bits == 64);
    if (! pcm && ! flt)
    {
        error = "WAV format " + std::to_string (code) + ", " + std::to_string (fmt.bits) + "-bit is not supported";
        return false;
    }
    if (fmt.ch == 0)
    {
        error = "the WAV has no channels";
        return false;
    }
    if (fmt.sr == 0)
    {
        error = "the WAV has no sample rate";
        return false;
    }

    const std::size_t bps = fmt.bits / 8;
    const std::size_t frames = dataLen / (bps * fmt.ch);
    out.channels.assign (fmt.ch, std::vector<float> (frames));
    out.sampleRate = double (fmt.sr);

    for (std::size_t i = 0; i < frames; ++i)
        for (std::size_t c = 0; c < fmt.ch; ++c)
        {
            const uint8_t* q = b + dataAt + (i * fmt.ch + c) * bps;
            double x;
            if (flt)
            {
                if (fmt.bits == 32)
                {
                    const uint32_t v = u32 (q);
                    float f;
                    std::memcpy (&f, &v, 4);
                    x = f;
                }
                else
                {
                    const uint64_t v = uint64_t (u32 (q)) | uint64_t (u32 (q + 4)) << 32;
                    double d;
                    std::memcpy (&d, &v, 8);
                    x = d;
                }
            }
            else if (fmt.bits == 8)
                x = (double (q[0]) - 128.0) / 128.0;
            else if (fmt.bits == 16)
                x = double (int16_t (u16 (q))) / 32768.0;
            else if (fmt.bits == 24)
            {
                int32_t n = int32_t (q[0] | q[1] << 8 | q[2] << 16);
                if (n & 0x800000) n -= 0x1000000;
                x = double (n) / 8388608.0;
            }
            else
                x = double (int32_t (u32 (q))) / 2147483648.0;
            out.channels[c][i] = static_cast<float> (x);   // Float32Array
        }
    return true;
}

bool readWavFile (const std::string& path, WavData& out, std::string& error)
{
    std::ifstream f (path, std::ios::binary);
    if (! f)
    {
        error = "could not open " + path;
        return false;
    }
    const std::vector<uint8_t> bytes ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>());
    return parseWav (bytes, out, error);
}

} // namespace ttcli
