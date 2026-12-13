// kind analysis (ref/docs/analysis.md): onsets, slices, features and classes against the prototype.
// The input of every case is the signal the reference wrote (files.input), not a signal made here.
// Onsets, slice count, id, start, end and class: exact. strength, pre, feat: rel 1e-9 (abs 1e-12 near zero).
// Slice data: maxAbs <= 1e-6. A case listed in tests/golden/known-diffs/analysis.txt prints WARN instead of failing.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <span>
#include <sstream>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/analysis/analysis.h"
#include "core/jsmath.h"
#include "support/golden.h"

namespace g = tt::test::golden;
using tt::json::Value;

namespace
{
    constexpr double kRel = 1e-9, kAbs = 1e-12, kDataMaxAbs = 1e-6;
    const char* const kLaneNames[5] = { "tups", "taps", "percs", "tones", "texture" };

    bool startsWith (const std::string& s, const char* prefix) { return s.rfind (prefix, 0) == 0; }

    // Collects the differences of one case; the caller decides between FAIL and WARN (known diff).
    struct Diffs
    {
        std::vector<std::string> lines;
        std::size_t total = 0;

        void add (const std::string& line)
        {
            total++;
            if (lines.size() < 25)
                lines.push_back (line);
        }

        // A number of the reference JSON against the port. null in the JSON is a non-number of JS.
        void num (const std::string& what, const Value* refPtr, double got)
        {
            if (refPtr == nullptr || ! (refPtr->isNull() || refPtr->isNumber()))
            {
                add (what + ": no such number in the reference");
                return;
            }
            const Value& ref = *refPtr;
            if (ref.isNull())
            {
                if (std::isfinite (got))
                    add (what + ": expected a non-number (null), got " + std::to_string (got));
                return;
            }
            const double want = ref.asNum();
            if (g::relEq (want, got, kRel) || std::fabs (want - got) <= kAbs)
                return;
            std::ostringstream o;
            o.precision (17);
            o << what << ": expected " << want << ", got " << got;
            add (o.str());
        }

        void exact (const std::string& what, long long want, long long got)
        {
            if (want != got)
                add (what + ": expected " + std::to_string (want) + ", got " + std::to_string (got));
        }

        std::string text() const
        {
            std::string s;
            for (const auto& l : lines)
                s += "\n  " + l;
            if (total > lines.size())
                s += "\n  ... " + std::to_string (total - lines.size()) + " more";
            return s;
        }
    };

    // FAIL for a case with differences, WARN when the case is a recorded known difference.
    void report (const std::string& id, const Diffs& d)
    {
        if (d.total == 0)
            return;
        if (g::isKnownDiff ("analysis", id))
        {
            WARN ("known diff " << id << ": " << d.total << " differences" << d.text());
            std::printf ("WARN known-diff analysis %s\n", id.c_str());
            std::fflush (stdout);
            return;
        }
        FAIL_CHECK (id << ": " << d.total << " differences" << d.text());
    }

    std::vector<int> intArray (const Value::Array& items)
    {
        std::vector<int> out;
        for (const auto& item : items)
            out.push_back (static_cast<int> (item.asNum()));
        return out;
    }

    std::string listInts (const std::vector<int>& v, std::size_t from, std::size_t n)
    {
        std::string s;
        for (std::size_t i = from; i < std::min (v.size(), from + n); i++)
            s += (s.empty() ? "" : " ") + std::to_string (v[i]);
        return s;
    }

    void compareOnsets (Diffs& d, const std::vector<int>& want, const std::vector<int>& got)
    {
        if (want == got)
            return;
        std::size_t i = 0;
        while (i < want.size() && i < got.size() && want[i] == got[i])
            i++;
        d.add ("onsets: expected " + std::to_string (want.size()) + ", got " + std::to_string (got.size())
               + ", first difference at index " + std::to_string (i) + ": expected [" + listInts (want, i, 4) + "], got ["
               + listInts (got, i, 4) + "]");
    }

    void compareFeat (Diffs& d, const std::string& at, const Value& ref, const tt::Feat& f)
    {
        d.num (at + ".lowR", ref.find ("lowR"), f.lowR);
        d.num (at + ".centroid", ref.find ("centroid"), f.centroid);
        d.num (at + ".flat", ref.find ("flat"), f.flat);
        d.num (at + ".conf", ref.find ("conf"), f.conf);
        d.num (at + ".f0", ref.find ("f0"), f.f0);
        d.num (at + ".attack", ref.find ("attack"), f.attack);
        d.num (at + ".rise", ref.find ("rise"), f.rise);
        d.num (at + ".decay", ref.find ("decay"), f.decay);
        d.num (at + ".dur", ref.find ("dur"), f.dur);
        const auto& low = ref.arr ("low");
        d.exact (at + ".low.length", static_cast<long long> (low.size()), static_cast<long long> (f.low.size()));
        for (std::size_t i = 0; i < std::min (low.size(), f.low.size()); i++)
            d.num (at + ".low[" + std::to_string (i) + "]", &low[i], f.low[i]);
        const auto& nb = ref.arr ("nb");
        d.exact (at + ".nb.length", static_cast<long long> (nb.size()), static_cast<long long> (f.nb.size()));
        for (std::size_t i = 0; i < std::min (nb.size(), f.nb.size()); i++)
            d.num (at + ".nb[" + std::to_string (i) + "]", &nb[i], f.nb[i]);
        d.num (at + ".fresh", ref.find ("fresh"), f.fresh);
        d.num (at + ".lowNew", ref.find ("lowNew"), f.lowNew);
    }

    // The data of slice `ref` inside the data file of its case.
    std::span<const float> sliceData (const std::vector<float>& data, const Value& ref)
    {
        const auto off = static_cast<std::size_t> (ref.num ("dataOffset"));
        const auto n = static_cast<std::size_t> (ref.num ("dataLength"));
        if (off + n > data.size())
            return {};
        return std::span<const float> (data).subspan (off, n);
    }

    bool isSliceCase (const std::string& id)
    {
        return startsWith (id, "analysis-") && ! startsWith (id, "analysis-bands-") && id != "analysis-env";
    }
} // namespace

TEST_CASE("golden analysis: onsets, slices, features and classes match the prototype", "[golden][analysis]")
{
    const auto list = g::cases ("analysis");
    if (list.empty())
        SKIP ("no golden cases of kind analysis");

    int ran = 0;
    for (const auto& c : list)
    {
        const std::string id = c.str ("id");
        if (! isSliceCase (id))
            continue;
        ran++;
        const auto& params = c.obj ("params");
        const auto& files = c.obj ("files");
        const double sr = params.num ("sr"), sens = params.num ("sens");
        const std::vector<float> x = g::loadF32 (g::goldenDir() / files.str ("input"));
        const Value ref = g::loadJson (files.str ("result"));
        const std::vector<float> data = g::loadF32 (g::goldenDir() / files.str ("data"));
        INFO ("case " << id);
        REQUIRE (static_cast<double> (x.size()) == params.num ("length"));

        Diffs d;
        // onsets before analyze drops any (dsp.js:62)
        compareOnsets (d, intArray (ref.arr ("onsets")), tt::detectOnsets (x, sr, sens));
        // noise floor (dsp.js:286)
        const int ms = static_cast<int> (tt::jsRound (sr / 1000.0));
        const std::vector<float> whole = tt::blockEnv (x, 5 * ms);
        d.num ("nf", ref.find ("nf"), tt::percentile (std::span<const float> (whole), 0.2));

        const auto t0 = std::chrono::steady_clock::now();
        const std::vector<tt::Slice> slices = tt::analyze (x, sr, sens);
        const double tookMs = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
        // Not a check: the time of analyze for the log (8 s of kitchen is the figure of the plan). ctest hides the
        // output of a passing test, so the line also goes to the file named by TUPSTAPS_TIMING_LOG, if set.
        char line[160];
        std::snprintf (line, sizeof line, "analyze %-34s %6.2f s of audio, %3zu slices, %7.1f ms\n", id.c_str(),
                       static_cast<double> (x.size()) / sr, slices.size(), tookMs);
        std::fputs (line, stdout);
        if (const char* path = std::getenv ("TUPSTAPS_TIMING_LOG"); path != nullptr && *path != 0)
            if (std::FILE* f = std::fopen (path, "a"))
            {
                std::fputs (line, f);
                std::fclose (f);
            }

        const auto& want = ref.arr ("slices");
        d.exact ("slices.length", static_cast<long long> (want.size()), static_cast<long long> (slices.size()));
        for (std::size_t i = 0; i < std::min (want.size(), slices.size()); i++)
        {
            const Value& w = want[i];
            const tt::Slice& s = slices[i];
            const std::string at = "slices[" + std::to_string (i) + "]";
            d.exact (at + ".id", static_cast<long long> (w.num ("id")), s.id);
            d.exact (at + ".start", static_cast<long long> (w.num ("start")), s.start);
            d.exact (at + ".end", static_cast<long long> (w.num ("end")), s.end);
            const std::string lane = s.autoLane >= 0 && s.autoLane < 5 ? kLaneNames[s.autoLane] : "?";
            if (w.str ("auto") != lane)
                d.add (at + ".auto: expected " + w.str ("auto") + ", got " + lane);
            if (w.find ("cls") == nullptr || ! w.find ("cls")->isNull() || s.cls != -1)
                d.add (at + ".cls: expected null on both sides");
            if (w.boolean ("off") != s.off || w.boolean ("fav") != s.fav)
                d.add (at + ".off / fav differ");
            d.num (at + ".strength", w.find ("strength"), s.strength);
            d.num (at + ".pre", w.find ("pre"), s.pre);
            compareFeat (d, at + ".feat", w.obj ("feat"), s.feat);

            const std::span<const float> wd = sliceData (data, w);
            d.exact (at + ".data.length", static_cast<long long> (w.num ("dataLength")), static_cast<long long> (s.data.size()));
            if (wd.size() == s.data.size())
            {
                double maxAbs = 0.0;
                std::size_t worst = 0;
                for (std::size_t k = 0; k < wd.size(); k++)
                {
                    const double a = std::fabs (static_cast<double> (wd[k]) - static_cast<double> (s.data[k]));
                    if (! (a <= maxAbs))
                    {
                        maxAbs = a;
                        worst = k;
                    }
                }
                if (! (maxAbs <= kDataMaxAbs))
                    d.add (at + ".data: maxAbs " + std::to_string (maxAbs) + " at sample " + std::to_string (worst));
            }
            // rev is the data backwards (dsp.js:308-309)
            if (s.rev.size() != s.data.size() || ! std::equal (s.data.rbegin(), s.data.rend(), s.rev.begin()))
                d.add (at + ".rev is not the data backwards");
        }
        report (id, d);
    }
    std::fflush (stdout);
    CHECK (ran > 0);
}

TEST_CASE("golden analysis: lowBands and newBands on their own", "[golden][analysis]")
{
    const auto list = g::cases ("analysis");
    if (list.empty())
        SKIP ("no golden cases of kind analysis");

    int ran = 0;
    for (const auto& c : list)
    {
        const std::string id = c.str ("id");
        if (! startsWith (id, "analysis-bands-"))
            continue;
        ran++;
        const auto& files = c.obj ("files");
        const std::vector<float> x = g::loadF32 (g::goldenDir() / files.str ("input"));
        const std::vector<float> data = g::loadF32 (g::goldenDir() / files.str ("data"));
        const Value from = g::loadJson (files.str ("slicesFrom"));
        const Value ref = g::loadJson (files.str ("result"));
        const auto& refSlices = from.arr ("slices");
        INFO ("case " << id);

        Diffs d;
        for (const auto& e : ref.arr ("lowBands"))
        {
            const auto idx = static_cast<std::size_t> (e.num ("slice"));
            REQUIRE (idx < refSlices.size());
            const std::span<const float> sd = sliceData (data, refSlices[idx]);
            REQUIRE (! sd.empty());
            const auto got = tt::lowBands (sd, e.num ("sr"));
            const auto& out = e.arr ("out");
            d.exact ("lowBands.out.length", static_cast<long long> (out.size()), static_cast<long long> (got.size()));
            for (std::size_t i = 0; i < std::min (out.size(), got.size()); i++)
                d.num ("lowBands(slice " + std::to_string (idx) + ")[" + std::to_string (i) + "]", &out[i], got[i]);
        }
        for (const auto& e : ref.arr ("newBands"))
        {
            const int s = static_cast<int> (e.num ("s")), n = static_cast<int> (e.num ("n"));
            const auto got = tt::newBands (x, s, n, e.num ("sr"));
            const std::string at = "newBands(s " + std::to_string (s) + ", n " + std::to_string (n) + ")";
            const auto& out = e.obj ("out");
            const auto& nb = out.arr ("nb");
            d.exact (at + ".nb.length", static_cast<long long> (nb.size()), static_cast<long long> (got.nb.size()));
            for (std::size_t i = 0; i < std::min (nb.size(), got.nb.size()); i++)
                d.num (at + ".nb[" + std::to_string (i) + "]", &nb[i], got.nb[i]);
            d.num (at + ".fresh", out.find ("fresh"), got.fresh);
            d.num (at + ".lowNew", out.find ("lowNew"), got.lowNew);
        }
        report (id, d);
    }
    CHECK (ran > 0);
}

TEST_CASE("golden analysis: blockEnv and percentile", "[golden][analysis]")
{
    const auto list = g::cases ("analysis");
    if (list.empty())
        SKIP ("no golden cases of kind analysis");

    int ran = 0;
    for (const auto& c : list)
    {
        const std::string id = c.str ("id");
        if (id != "analysis-env")
            continue;
        ran++;
        const auto& files = c.obj ("files");
        const std::vector<float> x = g::loadF32 (g::goldenDir() / files.str ("input"));
        const std::vector<float> want = g::loadF32 (g::goldenDir() / files.str ("env"));
        const Value pct = g::loadJson (files.str ("percentile"));
        const int bs = static_cast<int> (c.obj ("params").num ("bs"));
        INFO ("case " << id);

        Diffs d;
        const std::vector<float> env = tt::blockEnv (x, bs);
        d.exact ("env.length", static_cast<long long> (want.size()), static_cast<long long> (env.size()));
        d.exact ("percentile.length", static_cast<long long> (pct.num ("length")), static_cast<long long> (env.size()));
        if (want.size() == env.size())
            for (std::size_t i = 0; i < env.size(); i++)
                if (want[i] != env[i])                                        // exact after float32
                {
                    d.add ("env[" + std::to_string (i) + "]: expected " + std::to_string (want[i]) + ", got " + std::to_string (env[i]));
                    break;
                }
        for (const auto& e : pct.arr ("percentile"))
        {
            const double q = e.num ("q"), value = e.num ("value");
            const bool empty = e.has ("note");                                // percentile([], 0.2) = -120
            const double got = empty ? tt::percentile (std::span<const float>(), q) : tt::percentile (std::span<const float> (env), q);
            if (got != value)                                                 // a pick of an element: exact
            {
                std::ostringstream o;
                o.precision (17);
                o << "percentile(q " << q << (empty ? ", empty" : "") << "): expected " << value << ", got " << got;
                d.add (o.str());
            }
        }
        report (id, d);
    }
    CHECK (ran > 0);
}
