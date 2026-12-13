// products and export_bundle: the whole beat in one call (computeProducts), the mix alone (remix) and the bytes of the
// export, on the real slices, the state and the references of kind render (ref/docs/render.md).
#include <algorithm>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/export_bundle.h"
#include "core/kit.h"
#include "core/products.h"
#include "core/jsmath.h"
#include "core/rng.h"
#include "core/state.h"
#include "core/state_json.h"
#include "support/fixtures.h"
#include "support/golden.h"

namespace g = tt::test::golden;
using tt::json::Value;

namespace
{
    constexpr double kPeakRel = 1e-6;
    constexpr double kSr = 48000;

    // A case of kind render rebuilt the way the reference made it: the slices, the kit of pickKit(8, rng(1)) in S.kit,
    // the random numbers of the seed.
    struct Fixture
    {
        std::string id;
        std::vector<tt::Slice> slices;
        tt::State S;
        tt::RSet R;
        tt::Pools pools;      // the pools of the reference
        Value ref, in, params;
        std::vector<float> refMix, refMixFast;
        std::size_t N = 0;
    };

    Fixture load (const std::string& id)
    {
        Fixture f;
        f.id = id;
        for (const auto& c : g::cases ("render"))
        {
            if (c.str ("id") != id)
                continue;
            const auto& files = c.obj ("files");
            f.in = g::loadJson (files.str ("input"));
            f.ref = g::loadJson (files.str ("result"));
            f.params = c.obj ("params");
            f.slices = tt::test::loadSlices (c);
            f.refMix = g::loadF32 (g::goldenDir() / files.str ("mix"));
            f.refMixFast = g::loadF32 (g::goldenDir() / files.str ("mixFast"));
            f.N = static_cast<std::size_t> (f.ref.num ("N"));
            std::string err;
            REQUIRE (tt::fromJson (f.in.obj ("S"), f.S, err));
            tt::Rng r (1);
            f.S.kit = tt::pickKit (f.slices, 8, r);
            f.R = tt::randAll (static_cast<uint32_t> (f.params.num ("seed")));
            for (std::size_t l = 0; l < tt::kLanes; ++l)
                for (const Value& v : f.in.arr ("pools")[l].items())
                    f.pools[l].push_back (static_cast<int> (v.asNum()));
            return f;
        }
        FAIL ("no render case " << id);
        return f;
    }

    bool sameAudio (const std::vector<float>& a, const std::vector<float>& b)
    {
        return a == b;
    }

    std::string text (const std::vector<uint8_t>& b, std::size_t at, std::size_t n)
    {
        return std::string (b.begin() + static_cast<std::ptrdiff_t> (at), b.begin() + static_cast<std::ptrdiff_t> (at + n));
    }

    std::uint32_t le32 (const std::vector<uint8_t>& b, std::size_t at)
    {
        return b[at] | (b[at + 1] << 8) | (b[at + 2] << 16) | (static_cast<std::uint32_t> (b[at + 3]) << 24);
    }

    bool hasRender()
    {
        return ! g::cases ("render").empty();
    }
}

TEST_CASE ("products: computeProducts gives the mix of the reference", "[products]")
{
    if (! hasRender())
        SKIP ("no golden cases of kind render");

    for (const char* id : { "render-neutral-boombap", "render-snd-space", "render-db", "render-mute" })
    {
        INFO ("case " << id);
        const Fixture f = load (id);

        const tt::Products full = tt::computeProducts (f.S, f.R, f.slices, nullptr, kSr, false);
        CHECK (full.pools == f.pools);
        CHECK_FALSE (full.fast);
        REQUIRE (full.mix != nullptr);
        REQUIRE (full.stems != nullptr);
        CHECK (full.pat.dur == f.in.obj ("pattern").num ("dur"));
        CHECK (full.pat.steps == static_cast<int> (f.in.obj ("pattern").num ("steps")));
        for (std::size_t l = 0; l < tt::kLanes; ++l)
            CHECK (full.pat.lanes[l].hits.size() == static_cast<std::size_t> (f.params.arr ("hits")[l].asNum()));
        CHECK (full.mix->size() == f.N);
        const auto r = g::compareAudio (f.refMix, *full.mix);
        CHECK (r.pass);
        CHECK (g::relEq (f.ref.num ("peak"), full.peak, kPeakRel));

        const tt::Products fast = tt::computeProducts (f.S, f.R, f.slices, nullptr, kSr, true);
        CHECK (fast.fast);
        CHECK (g::compareAudio (f.refMixFast, *fast.mix).pass);
        CHECK (g::relEq (f.ref.num ("peakFast"), fast.peak, kPeakRel));
    }
}

TEST_CASE ("products: remix after a change of db equals a full recompute", "[products]")
{
    if (! hasRender())
        SKIP ("no golden cases of kind render");

    const Fixture f = load ("render-snd-space");
    tt::State S2 = f.S;
    S2.lanes[0].db += 4;
    S2.lanes[1].db -= 6;
    S2.lanes[2].mute = true;

    const tt::Products before = tt::computeProducts (f.S, f.R, f.slices, nullptr, kSr, true);
    for (const bool fast : { true, false })
    {
        INFO ("fast " << fast);
        tt::Products P = before;
        remix (P, S2, kSr, fast);
        const tt::Products again = tt::computeProducts (S2, f.R, f.slices, nullptr, kSr, fast);
        CHECK (sameAudio (*P.mix, *again.mix));
        CHECK (P.peak == again.peak);
        CHECK (P.fast == fast);
        CHECK (P.stems == before.stems);                  // the stems are shared, not made again
        CHECK (P.mix != before.mix);                      // the old mix is still there for whoever holds it
        CHECK (before.fast);
        CHECK (P.pools == again.pools);
        CHECK ((*P.stems == *again.stems));
        CHECK_FALSE (sameAudio (*P.mix, *before.mix));    // the change is heard
    }

    tt::Products P = before;
    tt::fullQuality (P, f.S, kSr);
    CHECK_FALSE (P.fast);
    const auto keep = P.mix;
    tt::fullQuality (P, f.S, kSr);                        // nothing happens for a full mix
    CHECK (P.mix == keep);
}

TEST_CASE ("products: the fast mix differs from the full one only where space > 0", "[products]")
{
    if (! hasRender())
        SKIP ("no golden cases of kind render");

    {
        const Fixture f = load ("render-neutral-boombap");
        for (const auto& s : f.S.snd)
            REQUIRE (s.space == 0);
        const tt::Products a = tt::computeProducts (f.S, f.R, f.slices, nullptr, kSr, true);
        const tt::Products b = tt::computeProducts (f.S, f.R, f.slices, nullptr, kSr, false);
        CHECK (sameAudio (*a.mix, *b.mix));
    }
    {
        const Fixture f = load ("render-snd-space");
        REQUIRE (f.S.snd[0].space > 0);
        const tt::Products a = tt::computeProducts (f.S, f.R, f.slices, nullptr, kSr, true);
        const tt::Products b = tt::computeProducts (f.S, f.R, f.slices, nullptr, kSr, false);
        CHECK_FALSE (sameAudio (*a.mix, *b.mix));
        CHECK ((*a.stems == *b.stems));   // only the mix differs
    }
}

TEST_CASE ("export_bundle: the files of the export are 24 bit and exactly one loop long", "[products][export]")
{
    if (! hasRender())
        SKIP ("no golden cases of kind render");

    for (const char* id : { "render-snd-space", "render-mute" })
    {
        INFO ("case " << id);
        const Fixture f = load (id);
        const std::string src = "kitchen demo";
        const tt::Products fast = tt::computeProducts (f.S, f.R, f.slices, nullptr, kSr, true);
        const tt::Products full = tt::computeProducts (f.S, f.R, f.slices, nullptr, kSr, false);
        const auto plan = tt::exportPlan (src, f.S, full);
        const std::size_t wavSize = 44 + f.N * 3;

        // the loop: round(dur * sr) samples, 24 bit, mono; a fast mix is made again with room
        const tt::ExportFile beat = tt::beatWav (src, f.S, full, kSr);
        CHECK (beat.name == plan.beatName);
        REQUIRE (beat.bytes.size() == wavSize);
        CHECK (text (beat.bytes, 0, 4) == "RIFF");
        CHECK (beat.bytes[34] == 24);
        CHECK (le32 (beat.bytes, 40) == f.N * 3);
        CHECK (f.N == static_cast<std::size_t> (std::max (1.0, tt::jsRound (full.pat.dur * kSr))));
        CHECK (tt::beatWav (src, f.S, fast, kSr).bytes == beat.bytes);

        // the stems: the live lanes that are not muted
        const auto stems = tt::stemFiles (src, f.S, full, kSr);
        REQUIRE (stems.size() == plan.stems.size());
        if (std::string (id) == "render-mute")             // taps and percs are muted: they are live, but not in the zip
        {
            CHECK (plan.live[1]);
            CHECK (plan.live[2]);
            for (const auto& s : stems)
                CHECK ((s.name.find ("-2-taps") == std::string::npos && s.name.find ("-3-percs") == std::string::npos));
        }
        for (std::size_t i = 0; i < stems.size(); ++i)
        {
            CHECK (stems[i].name == plan.stems[i].name);
            CHECK (stems[i].bytes.size() == wavSize);
        }

        // the kit: a wav per pad, the .mid last
        const auto kit = tt::kitFiles (src, f.S, full, f.slices, kSr);
        REQUIRE (kit.size() == plan.kit.size());
        for (std::size_t i = 0; i < kit.size(); ++i)
            CHECK (kit[i].name == plan.kit[i].name);
        CHECK (text (kit.back().bytes, 0, 4) == "MThd");
        CHECK (kit.back().bytes[12] == 0x01);             // 480 ppq
        CHECK (kit.back().bytes[13] == 0xE0);
        CHECK (kit.front().bytes.size() > 44);
        CHECK (tt::midiBytes (src, f.S, full).bytes == kit.back().bytes);
        CHECK (tt::midiBytes (src, f.S, full).name == plan.midiName);

        // the zip files
        const tt::ZipDate when { 2026, 12, 12, 10, 30, 0 };
        const tt::ExportFile sz = tt::stemsZip (src, f.S, full, kSr, when);
        const tt::ExportFile kz = tt::kitZip (src, f.S, full, f.slices, kSr, when);
        CHECK (sz.name == plan.stemsZipName);
        CHECK (kz.name == plan.kitZipName);
        CHECK (text (sz.bytes, 0, 2) == "PK");
        CHECK (text (kz.bytes, 0, 2) == "PK");
        CHECK (tt::stemsZip (src, f.S, fast, kSr, when).bytes == sz.bytes);
    }
}

TEST_CASE ("export_bundle: names with a fractional tempo and odd source names", "[export]")
{
    CHECK (tt::baseName ("x", 141) == "tupstaps-x-141bpm");
    CHECK (tt::baseName ("x", 92.5) == "tupstaps-x-92.5bpm");
    CHECK (tt::baseName ("x", 0.1 + 0.2) == "tupstaps-x-0.30000000000000004bpm");
    CHECK (tt::baseName ("x", 128.25) == "tupstaps-x-128.25bpm");
    CHECK (tt::baseName ("x", 0.000001) == "tupstaps-x-0.000001bpm");
    CHECK (tt::baseName ("", 90) == "tupstaps-beat-90bpm");
    CHECK (tt::baseName ("  Kick & Snare!! ", 90) == "tupstaps-kick-snare-90bpm");
    CHECK (tt::baseName ("\xD0\x91\xD0\xB8\xD1\x82", 92) == "tupstaps--92bpm");
    CHECK (tt::sourceName ("a.b.wav") == "a.b");
    CHECK (tt::sourceName ("noext") == "noext");
    CHECK (tt::sourceName (".wav").empty());
    CHECK (tt::sourceName ("a.") == "a.");
    CHECK (tt::takeText ("") == "tupstaps");
}
