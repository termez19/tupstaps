#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>

#include <catch2/catch_test_macros.hpp>

#include "core/project_blob.h"
#include "core/rng.h"

namespace
{

std::vector<float> makeSource (size_t n, uint32_t seed)
{
    tt::Rng rng (seed);
    std::vector<float> x (n);
    for (float& v : x)
        v = static_cast<float> (rng() * 2.4 - 1.2);   // some samples are out of range on purpose
    if (n >= 4)
    {
        x[0] = 1.0f;
        x[1] = -1.0f;
        x[2] = 0.0f;
        x[3] = -0.0f;
    }
    tt::quantize24 (x);
    return x;
}

tt::ProjectData makeProject (size_t n)
{
    tt::ProjectData p;
    p.json = "{\"version\":1,\"state\":{\"bpm\":120}}";
    p.name = "kick loop \xD0\xBF\xD1\x80\xD0\xB8\xD0\xB2\xD0\xB5\xD1\x82.wav";
    p.source = makeSource (n, 7);
    p.sr = 48000.0;
    return p;
}

void putU32At (std::vector<uint8_t>& b, size_t at, uint32_t v)
{
    for (int i = 0; i < 4; ++i)
        b[at + static_cast<size_t> (i)] = static_cast<uint8_t> ((v >> (8 * i)) & 0xFFu);
}

bool sameBits (const std::vector<float>& a, const std::vector<float>& b)
{
    if (a.size() != b.size())
        return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (std::bit_cast<uint32_t> (a[i]) != std::bit_cast<uint32_t> (b[i]))
            return false;
    return true;
}

} // namespace

TEST_CASE("project_blob: quantize24 puts samples on the 2^23 grid and clamps", "[project_blob]")
{
    std::vector<float> x { 1.0f, -1.0f, 0.0f, 2.0f, -3.0f, 0.5f, 1.0f / 16777216.0f, NAN, INFINITY, -INFINITY };
    tt::quantize24 (x);
    CHECK (x[0] == 8388607.0f / 8388608.0f);
    CHECK (x[1] == -8388607.0f / 8388608.0f);
    CHECK (x[2] == 0.0f);
    CHECK (x[3] == 8388607.0f / 8388608.0f);
    CHECK (x[4] == -8388607.0f / 8388608.0f);
    CHECK (x[5] == 0.5f);
    CHECK (x[6] == 1.0f / 8388608.0f);   // the half step rounds up as Math.round does
    CHECK (x[7] == 0.0f);
    CHECK (x[8] == 8388607.0f / 8388608.0f);
    CHECK (x[9] == -8388607.0f / 8388608.0f);
}

TEST_CASE("project_blob: quantize24 is idempotent", "[project_blob]")
{
    auto a = makeSource (5000, 3);
    auto b = a;
    tt::quantize24 (b);
    CHECK (sameBits (a, b));
    // from an arbitrary float source too
    tt::Rng rng (11);
    std::vector<float> c (5000);
    for (float& v : c)
        v = static_cast<float> (rng() * 2.0 - 1.0);
    tt::quantize24 (c);
    auto d = c;
    tt::quantize24 (d);
    CHECK (sameBits (c, d));
}

TEST_CASE("project_blob: pack and unpack are bit for bit", "[project_blob]")
{
    for (size_t n : { size_t (4), size_t (5), size_t (1000), size_t (48000) })
    {
        const auto p = makeProject (n);
        const auto blob = tt::packProject (p);
        REQUIRE (blob.size() == 28 + p.json.size() + p.name.size() + 3 * n);
        CHECK (std::memcmp (blob.data(), "TTP1", 4) == 0);
        const auto r = tt::unpackProject (blob);
        REQUIRE (r.ok);
        CHECK (r.error.empty());
        CHECK (r.project.json == p.json);
        CHECK (r.project.name == p.name);
        CHECK (r.project.sr == p.sr);
        CHECK (sameBits (r.project.source, p.source));
    }
}

TEST_CASE("project_blob: the 24 bit edges survive", "[project_blob]")
{
    tt::ProjectData p;
    p.source = { 1.0f, -1.0f, 0.0f, 1.0f / 8388608.0f, -1.0f / 8388608.0f };
    tt::quantize24 (p.source);
    CHECK (p.source[0] == 8388607.0f / 8388608.0f);
    CHECK (p.source[1] == -8388607.0f / 8388608.0f);
    const auto r = tt::unpackProject (tt::packProject (p));
    REQUIRE (r.ok);
    CHECK (sameBits (r.project.source, p.source));
}

TEST_CASE("project_blob: the pack clamps an unquantized sample to the 24 bit range", "[project_blob]")
{
    tt::ProjectData p;
    p.source = { 1.0f, -1.0f, 5.0f, NAN };
    const auto r = tt::unpackProject (tt::packProject (p));
    REQUIRE (r.ok);
    CHECK (r.project.source[0] == 8388607.0f / 8388608.0f);
    CHECK (r.project.source[1] == -1.0f);
    CHECK (r.project.source[2] == 8388607.0f / 8388608.0f);
    CHECK (r.project.source[3] == 0.0f);
}

TEST_CASE("project_blob: an empty source and empty strings work", "[project_blob]")
{
    tt::ProjectData p;
    p.sr = 44100.0;
    const auto blob = tt::packProject (p);
    REQUIRE (blob.size() == 28);
    const auto r = tt::unpackProject (blob);
    REQUIRE (r.ok);
    CHECK (r.project.json.empty());
    CHECK (r.project.name.empty());
    CHECK (r.project.source.empty());
    CHECK (r.project.sr == 44100.0);
}

TEST_CASE("project_blob: a blob cut at every length is an error, not a crash", "[project_blob]")
{
    auto p = makeProject (40);
    p.json = "{\"a\":1}";
    p.name = "n";
    const auto blob = tt::packProject (p);
    for (size_t len = 0; len < blob.size(); ++len)
    {
        const auto r = tt::unpackProject (std::span<const uint8_t> (blob.data(), len));
        INFO ("len " << len);
        CHECK_FALSE (r.ok);
        CHECK_FALSE (r.error.empty());
    }
    CHECK (tt::unpackProject (blob).ok);
}

TEST_CASE("project_blob: a blob with extra bytes is an error", "[project_blob]")
{
    auto blob = tt::packProject (makeProject (10));
    blob.push_back (0);
    CHECK_FALSE (tt::unpackProject (blob).ok);
}

TEST_CASE("project_blob: bad magic, version and lengths", "[project_blob]")
{
    const auto good = tt::packProject (makeProject (100));
    const size_t jsonLenAt = 8, nameLenAt = 12, countAt = 24;

    SECTION ("magic")
    {
        auto b = good;
        b[0] = 'X';
        const auto r = tt::unpackProject (b);
        CHECK_FALSE (r.ok);
        CHECK_FALSE (r.error.empty());
    }
    SECTION ("a newer version")
    {
        auto b = good;
        putU32At (b, 4, 99);
        const auto r = tt::unpackProject (b);
        CHECK_FALSE (r.ok);
        CHECK (r.error.find ("newer") != std::string::npos);
    }
    SECTION ("version 0")
    {
        auto b = good;
        putU32At (b, 4, 0);
        CHECK_FALSE (tt::unpackProject (b).ok);
    }
    SECTION ("lengths bigger than the rest")
    {
        for (size_t at : { jsonLenAt, nameLenAt, countAt })
        {
            auto b = good;
            const uint32_t old = static_cast<uint32_t> (b[at]) | (static_cast<uint32_t> (b[at + 1]) << 8);
            putU32At (b, at, old + 1000);
            INFO ("field at " << at);
            CHECK_FALSE (tt::unpackProject (b).ok);
        }
    }
    SECTION ("lengths near 2^32")
    {
        for (uint32_t v : { 0xFFFFFFFFu, 0xFFFFFFFEu, 0xFFFFFFFDu, 0x80000000u, 0x55555556u, 0x55555555u, 0x40000000u })
            for (size_t at : { jsonLenAt, nameLenAt, countAt })
            {
                auto b = good;
                putU32At (b, at, v);
                INFO ("field at " << at << " value " << v);
                const auto r = tt::unpackProject (b);
                CHECK_FALSE (r.ok);
                CHECK_FALSE (r.error.empty());
            }
    }
    SECTION ("lengths that wrap a 32 bit sum")
    {
        auto b = good;
        putU32At (b, jsonLenAt, 0xFFFFFFF0u);
        putU32At (b, nameLenAt, 0x20u);   // json + name wraps to a small number in 32 bits
        putU32At (b, countAt, 0);
        CHECK_FALSE (tt::unpackProject (b).ok);
    }
    SECTION ("source over 90 s")
    {
        auto b = good;
        putU32At (b, countAt, static_cast<uint32_t> (tt::kProjectMaxSamples + 1));
        CHECK_FALSE (tt::unpackProject (b).ok);
    }
    SECTION ("json over 4 MB")
    {
        auto b = good;
        putU32At (b, jsonLenAt, static_cast<uint32_t> (tt::kProjectMaxJsonBytes + 1));
        CHECK_FALSE (tt::unpackProject (b).ok);
    }
    SECTION ("bad sample rate")
    {
        for (double sr : { 0.0, -48000.0, std::nan (""), HUGE_VAL })
        {
            auto b = good;
            uint64_t bits = std::bit_cast<uint64_t> (sr);
            putU32At (b, 16, static_cast<uint32_t> (bits & 0xFFFFFFFFu));
            putU32At (b, 20, static_cast<uint32_t> (bits >> 32));
            CHECK_FALSE (tt::unpackProject (b).ok);
        }
    }
}

TEST_CASE("project_blob: a blob over 32 MB is refused", "[project_blob]")
{
    std::vector<uint8_t> big (tt::kProjectBlobMaxBytes + 1, 0);
    std::memcpy (big.data(), "TTP1", 4);
    CHECK_FALSE (tt::unpackProject (big).ok);
}

TEST_CASE("project_blob: the limits hold on pack", "[project_blob]")
{
    tt::ProjectData p;
    p.source.assign (tt::kProjectMaxSamples, 0.25f);
    const auto edge = tt::packProject (p);
    REQUIRE_FALSE (edge.empty());
    CHECK (edge.size() < tt::kProjectBlobMaxBytes);
    const auto r = tt::unpackProject (edge);
    REQUIRE (r.ok);
    CHECK (r.project.source.size() == tt::kProjectMaxSamples);

    p.source.push_back (0.0f);
    CHECK (tt::packProject (p).empty());

    tt::ProjectData q;
    q.json.assign (tt::kProjectMaxJsonBytes + 1, ' ');
    CHECK (tt::packProject (q).empty());
    q.json.clear();
    q.sr = 0.0;
    CHECK (tt::packProject (q).empty());
}

TEST_CASE("project_blob: random garbage never crashes", "[project_blob]")
{
    tt::Rng rng (99);
    const auto good = tt::packProject (makeProject (30));
    for (int iter = 0; iter < 2000; ++iter)
    {
        auto b = good;
        const int flips = 1 + static_cast<int> (rng() * 4);
        for (int k = 0; k < flips; ++k)
            b[static_cast<size_t> (rng() * static_cast<double> (b.size()))] = static_cast<uint8_t> (rng() * 256.0);
        const auto r = tt::unpackProject (b);
        if (r.ok)
            CHECK (r.project.source.size() == 30);
        else
            CHECK_FALSE (r.error.empty());
    }
}
