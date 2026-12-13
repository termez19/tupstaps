#include "core/project_blob.h"

#include <cmath>
#include <cstring>

#include "core/jsmath.h"

namespace tt
{
namespace
{

constexpr size_t kHeaderBytes = 28;
constexpr char kMagic[4] = { 'T', 'T', 'P', '1' };
constexpr double kScale = 8388608.0;   // 2^23

void putU32 (std::vector<uint8_t>& out, uint32_t v)
{
    for (int i = 0; i < 4; ++i)
        out.push_back (static_cast<uint8_t> ((v >> (8 * i)) & 0xFFu));
}

uint32_t getU32 (const uint8_t* p) noexcept
{
    return static_cast<uint32_t> (p[0]) | (static_cast<uint32_t> (p[1]) << 8) | (static_cast<uint32_t> (p[2]) << 16)
           | (static_cast<uint32_t> (p[3]) << 24);
}

uint64_t getU64 (const uint8_t* p) noexcept
{
    return static_cast<uint64_t> (getU32 (p)) | (static_cast<uint64_t> (getU32 (p + 4)) << 32);
}

// round (x * 2^23) as a JS Math.round, clamped to [lo, hi]; NaN gives 0.
int32_t toGrid (float x, int32_t lo, int32_t hi) noexcept
{
    if (x != x)
        return 0;
    const double r = jsRound (static_cast<double> (x) * kScale);
    if (r <= static_cast<double> (lo))
        return lo;
    if (r >= static_cast<double> (hi))
        return hi;
    return static_cast<int32_t> (r);
}

UnpackResult fail (const char* text)
{
    UnpackResult r;
    r.error = text;
    return r;
}

} // namespace

void quantize24 (std::span<float> x)
{
    for (float& v : x)
        v = static_cast<float> (static_cast<double> (toGrid (v, -8388607, 8388607)) / kScale);
}

std::vector<uint8_t> packProject (const ProjectData& project)
{
    if (project.json.size() > kProjectMaxJsonBytes || project.source.size() > kProjectMaxSamples
        || ! std::isfinite (project.sr) || ! (project.sr > 0.0))
        return {};
    const size_t total = kHeaderBytes + project.json.size() + project.name.size() + 3 * project.source.size();
    if (total > kProjectBlobMaxBytes)
        return {};

    std::vector<uint8_t> out;
    out.reserve (total);
    out.insert (out.end(), kMagic, kMagic + 4);
    putU32 (out, kProjectBlobVersion);
    putU32 (out, static_cast<uint32_t> (project.json.size()));
    putU32 (out, static_cast<uint32_t> (project.name.size()));
    uint64_t srBits = 0;
    std::memcpy (&srBits, &project.sr, sizeof srBits);
    putU32 (out, static_cast<uint32_t> (srBits & 0xFFFFFFFFu));
    putU32 (out, static_cast<uint32_t> (srBits >> 32));
    putU32 (out, static_cast<uint32_t> (project.source.size()));
    out.insert (out.end(), project.json.begin(), project.json.end());
    out.insert (out.end(), project.name.begin(), project.name.end());
    for (const float s : project.source)
    {
        const uint32_t v = static_cast<uint32_t> (toGrid (s, -8388608, 8388607));   // two's complement, low 24 bits
        out.push_back (static_cast<uint8_t> (v & 0xFFu));
        out.push_back (static_cast<uint8_t> ((v >> 8) & 0xFFu));
        out.push_back (static_cast<uint8_t> ((v >> 16) & 0xFFu));
    }
    return out;
}

UnpackResult unpackProject (std::span<const uint8_t> blob)
{
    if (blob.size() > kProjectBlobMaxBytes)
        return fail ("project is too big (more than 32 MB)");
    if (blob.size() < kHeaderBytes)
        return fail ("project data is damaged: too short");
    const uint8_t* p = blob.data();
    if (std::memcmp (p, kMagic, 4) != 0)
        return fail ("this is not a TupsTaps project");
    const uint32_t version = getU32 (p + 4);
    if (version > kProjectBlobVersion)
        return fail ("project was made by a newer version of TupsTaps");
    if (version == 0)
        return fail ("project data is damaged: bad version");

    const uint32_t jsonLen = getU32 (p + 8);
    const uint32_t nameLen = getU32 (p + 12);
    const uint64_t srBits = getU64 (p + 16);
    const uint32_t count = getU32 (p + 24);
    double sr = 0.0;
    std::memcpy (&sr, &srBits, sizeof sr);

    if (jsonLen > kProjectMaxJsonBytes)
        return fail ("project data is damaged: JSON is too long");
    if (count > kProjectMaxSamples)
        return fail ("project data is damaged: source is too long");
    if (! std::isfinite (sr) || ! (sr > 0.0))
        return fail ("project data is damaged: bad sample rate");

    // Every length is checked against the rest before it is used; uint64 so that nothing wraps.
    const uint64_t rest = blob.size() - kHeaderBytes;
    const uint64_t need = static_cast<uint64_t> (jsonLen) + nameLen + 3ull * count;
    if (need > rest)
        return fail ("project data is damaged: cut short");
    if (need < rest)
        return fail ("project data is damaged: extra bytes at the end");

    UnpackResult r;
    const uint8_t* q = p + kHeaderBytes;
    r.project.json.assign (reinterpret_cast<const char*> (q), jsonLen);
    q += jsonLen;
    r.project.name.assign (reinterpret_cast<const char*> (q), nameLen);
    q += nameLen;
    r.project.sr = sr;
    r.project.source.resize (count);
    for (uint32_t i = 0; i < count; ++i, q += 3)
    {
        uint32_t v = static_cast<uint32_t> (q[0]) | (static_cast<uint32_t> (q[1]) << 8) | (static_cast<uint32_t> (q[2]) << 16);
        if (v & 0x800000u)
            v |= 0xFF000000u;
        r.project.source[i] = static_cast<float> (static_cast<double> (static_cast<int32_t> (v)) / kScale);
    }
    r.ok = true;
    return r;
}

} // namespace tt
