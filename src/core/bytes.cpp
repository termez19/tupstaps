#include "core/bytes.h"

#include <array>
#include <cstddef>

#include "core/jsmath.h"

namespace tt
{

namespace
{
    void put16le (std::vector<uint8_t>& b, std::size_t o, uint32_t v)
    {
        b[o] = static_cast<uint8_t> (v & 255);
        b[o + 1] = static_cast<uint8_t> ((v >> 8) & 255);
    }

    void put32le (std::vector<uint8_t>& b, std::size_t o, uint32_t v)
    {
        put16le (b, o, v & 0xffff);
        put16le (b, o + 2, (v >> 16) & 0xffff);
    }

    void putStr (std::vector<uint8_t>& b, std::size_t o, const char* s)
    {
        for (std::size_t i = 0; s[i] != 0; ++i)
            b[o + i] = static_cast<uint8_t> (s[i]);
    }
} // namespace

// (dsp.js:1053-1064)
std::vector<uint8_t> wav24 (std::span<const float> x, uint32_t sr)
{
    const std::size_t n = x.size();
    std::vector<uint8_t> b (44 + n * 3, 0);

    putStr (b, 0, "RIFF");
    put32le (b, 4, static_cast<uint32_t> (36 + n * 3));
    putStr (b, 8, "WAVE");
    putStr (b, 12, "fmt ");
    put32le (b, 16, 16);
    put16le (b, 20, 1);
    put16le (b, 22, 1);
    put32le (b, 24, sr);
    put32le (b, 28, sr * 3);
    put16le (b, 32, 3);
    put16le (b, 34, 24);
    putStr (b, 36, "data");
    put32le (b, 40, static_cast<uint32_t> (n * 3));

    std::size_t o = 44;
    for (std::size_t i = 0; i < n; ++i, o += 3)
    {
        // Math.max(-8388608, Math.min(8388607, Math.round(x[i] * 8388607)))
        const double sv = jsMax (-8388608.0, jsMin (8388607.0, jsRound (static_cast<double> (x[i]) * 8388607.0)));
        const int32_t s = toI32 (sv);                                   // NaN gives 0, as in `NaN & 255`
        b[o] = static_cast<uint8_t> (s & 255);
        b[o + 1] = static_cast<uint8_t> ((s >> 8) & 255);
        b[o + 2] = static_cast<uint8_t> ((s >> 16) & 255);
    }
    return b;
}

// (dsp.js:1172-1179)
uint32_t crc32 (std::span<const uint8_t> data)
{
    static const std::array<uint32_t, 256> table = [] {
        std::array<uint32_t, 256> t {};
        for (uint32_t n = 0; n < 256; ++n)
        {
            uint32_t c = n;
            for (int k = 0; k < 8; ++k)
                c = (c & 1u) ? 0xedb88320u ^ (c >> 1) : c >> 1;
            t[n] = c;
        }
        return t;
    }();

    uint32_t c = 0xffffffffu;
    for (const uint8_t byte : data)
        c = table[(c ^ byte) & 255u] ^ (c >> 8);
    return c ^ 0xffffffffu;
}

// (dsp.js:1180-1202)
std::vector<uint8_t> zipStore (std::span<const ZipFile> files, const ZipDate& when)
{
    const uint32_t time = static_cast<uint32_t> ((when.hour << 11) | (when.minute << 5) | (when.second >> 1));
    const uint32_t date = static_cast<uint32_t> (((when.year - 1980) << 9) | (when.month << 5) | when.day);

    struct Entry
    {
        const ZipFile* f;
        uint32_t crc;
        uint32_t at;
    };
    std::vector<Entry> fs;
    fs.reserve (files.size());
    std::size_t size = 22;
    for (const ZipFile& f : files)
    {
        fs.push_back ({ &f, crc32 (f.data), 0 });
        size += 30 + 46 + 2 * f.name.size() + f.data.size();
    }

    std::vector<uint8_t> out (size, 0);
    std::size_t o = 0;

    // the shared part of the local and the central header
    auto head = [&] (const Entry& e, bool central)
    {
        const ZipFile& f = *e.f;
        put32le (out, o, central ? 0x02014b50u : 0x04034b50u);
        o += 4;
        if (central)
        {
            put16le (out, o, 20);
            o += 2;
        }
        put16le (out, o, 20);
        put16le (out, o + 2, 0x0800);
        put16le (out, o + 4, 0);
        put16le (out, o + 6, time);
        put16le (out, o + 8, date);
        put32le (out, o + 10, e.crc);
        put32le (out, o + 14, static_cast<uint32_t> (f.data.size()));
        put32le (out, o + 18, static_cast<uint32_t> (f.data.size()));
        put16le (out, o + 22, static_cast<uint32_t> (f.name.size()));
        put16le (out, o + 24, 0);
        o += 26;
        if (central)
        {
            put16le (out, o, 0);
            put16le (out, o + 2, 0);
            put16le (out, o + 4, 0);
            put32le (out, o + 6, 0);
            put32le (out, o + 10, e.at);
            o += 14;
        }
        for (std::size_t i = 0; i < f.name.size(); ++i)
            out[o + i] = static_cast<uint8_t> (f.name[i]);
        o += f.name.size();
    };

    for (Entry& e : fs)
    {
        e.at = static_cast<uint32_t> (o);
        head (e, false);
        for (std::size_t i = 0; i < e.f->data.size(); ++i)
            out[o + i] = e.f->data[i];
        o += e.f->data.size();
    }
    const std::size_t cd = o;
    for (const Entry& e : fs)
        head (e, true);

    put32le (out, o, 0x06054b50u);
    put16le (out, o + 4, 0);
    put16le (out, o + 6, 0);
    put16le (out, o + 8, static_cast<uint32_t> (fs.size()));
    put16le (out, o + 10, static_cast<uint32_t> (fs.size()));
    put32le (out, o + 12, static_cast<uint32_t> (o - cd));
    put32le (out, o + 16, static_cast<uint32_t> (cd));
    put16le (out, o + 20, 0);
    return out;
}

} // namespace tt
