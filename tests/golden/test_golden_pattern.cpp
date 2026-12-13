// kind pattern (ref/docs/pattern.md): buildPattern (dsp.js:714-820) and thump (dsp.js:828-837) against the prototype
// on every recorded case. The input of a case is its state S, the seed of R, the pools and the style (with the
// rhythm of the recording for "the source itself").
// Exact: steps, on, rep, the number of hits and their s, rep, forced, slice, rev, rat, semis, roll, of, sub.
// t and gain abs 1e-12, rate rel 1e-12, sd and dur rel 1e-15, thump rel 1e-9.
// A difference names the case, the lane and the number of the hit. A case listed in
// tests/golden/known-diffs/pattern.txt prints WARN instead of failing; every other case stays strict.
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/json.h"
#include "core/pattern.h"
#include "core/state.h"
#include "core/state_json.h"
#include "core/styles.h"
#include "core/types.h"
#include "support/fixtures.h"
#include "support/fixtures_grid.h"
#include "support/golden.h"

namespace g = tt::test::golden;
using tt::json::Value;
using tt::test::grid::Diffs;

namespace
{

constexpr std::size_t kPatternCases = 4477;   // ref/docs/pattern.md
constexpr std::size_t kThumpCases = 200;
constexpr int kDetailedFails = 25;            // cases printed in full; the rest are counted and named

std::string fmt (double v)
{
    std::ostringstream o;
    o.precision (17);
    o << v;
    return o.str();
}

// |want - got| <= tol
void numAbs (Diffs& d, const std::string& what, double want, double got, double tol)
{
    if (want == got)
        return;
    if (std::fabs (want - got) <= tol)
        return;
    d.add (what + ": expected " + fmt (want) + ", got " + fmt (got));
}

// |want - got| <= tol * max(|want|, |got|)
void numRel (Diffs& d, const std::string& what, double want, double got, double tol)
{
    if (want == got)
        return;
    if (g::relEq (want, got, tol))
        return;
    d.add (what + ": expected " + fmt (want) + ", got " + fmt (got));
}

void intEq (Diffs& d, const std::string& what, double want, double got)
{
    if (want != got)
        d.add (what + ": expected " + fmt (want) + ", got " + fmt (got));
}

// The steps of a 0/1 row that are on, as text: "0 4 8 12".
std::string onList (const std::vector<int>& row)
{
    std::string s;
    for (std::size_t i = 0; i < row.size(); i++)
        if (row[i] != 0)
            s += (s.empty() ? "" : " ") + std::to_string (i);
    return s;
}

// The hits of a lane in short, to see where two lists part: "s/roll/sub@t".
std::string hitList (const std::vector<tt::Hit>& hits)
{
    std::string s;
    for (const tt::Hit& h : hits)
    {
        char buf[64];
        std::snprintf (buf, sizeof buf, "%d/%d/%d@%.6f ", h.s, h.roll, h.sub, h.t);
        s += buf;
    }
    return s;
}

std::string wantHitList (const Value::Array& hits)
{
    std::string s;
    for (const Value& h : hits)
    {
        const auto& f = h.items();
        if (f.size() != 13)
            return "(a hit is not a list of 13)";
        char buf[64];
        std::snprintf (buf, sizeof buf, "%d/%d/%d@%.6f ", static_cast<int> (f[0].asNum()), static_cast<int> (f[10].asNum()),
                       static_cast<int> (f[12].asNum()), f[1].asNum());
        s += buf;
    }
    return s;
}

struct Seen
{
    std::size_t hits = 0, roll = 0, sub1 = 0, sub2 = 0, forced = 0, rep = 0, rev = 0, rat2 = 0, rat3 = 0, noSlice = 0,
                semis = 0, thumpCases = 0, thumpPositive = 0, withRhythm = 0;
};

// Compares one case; the differences go to d.
void compareCase (const Value& rec, const tt::Pattern& got, const tt::State& S, const std::vector<tt::Slice>& slices,
                  Diffs& d, Seen& seen)
{
    const Value& want = rec.obj ("out");
    intEq (d, "steps", want.num ("steps", -1), got.steps);
    numRel (d, "sd", want.num ("sd", -1), got.sd, 1e-15);
    numRel (d, "dur", want.num ("dur", -1), got.dur, 1e-15);

    const auto& wlanes = want.arr ("lanes");
    if (wlanes.size() != tt::kLanes)
    {
        d.add ("out.lanes is not a list of 5");
        return;
    }
    const Value* wthump = rec.find ("thump");
    if (wthump != nullptr)
        seen.thumpCases++;

    for (std::size_t l = 0; l < tt::kLanes; l++)
    {
        const std::string lane = "lane " + std::to_string (l);
        const tt::LanePattern& gl = got.lanes[l];

        // on and rep: rows of 0/1 of `steps`
        for (const char* key : { "on", "rep" })
        {
            const auto& wrow = wlanes[l].arr (key);
            const auto& grow = std::string (key) == "on" ? gl.on : gl.rep;
            std::vector<int> w, gt;
            for (const Value& v : wrow)
                w.push_back (v.isBool() ? (v.asBool() ? 1 : 0) : static_cast<int> (v.asNum()));
            for (uint8_t v : grow)
                gt.push_back (v);
            if (w != gt)
            {
                std::string first;
                for (std::size_t i = 0; i < w.size() && i < gt.size(); i++)
                    if (w[i] != gt[i])
                    {
                        first = ", first at step " + std::to_string (i);
                        break;
                    }
                d.add (lane + " " + key + ": expected [" + onList (w) + "] (" + std::to_string (w.size()) + " steps), got ["
                       + onList (gt) + "] (" + std::to_string (gt.size()) + " steps)" + first);
            }
        }

        const auto& whits = wlanes[l].arr ("hits");
        if (whits.size() != gl.hits.size())
        {
            d.add (lane + " hits: expected " + std::to_string (whits.size()) + ", got " + std::to_string (gl.hits.size())
                   + "\n    expected (s/roll/sub@t): " + wantHitList (whits) + "\n    got: " + hitList (gl.hits));
            continue;
        }
        for (std::size_t i = 0; i < whits.size(); i++)
        {
            const auto& f = whits[i].items();
            const tt::Hit& h = gl.hits[i];
            const std::string at = lane + " hit " + std::to_string (i) + " (step " + std::to_string (h.s) + ") ";
            if (f.size() != 13)
            {
                d.add (at + "expected hit is not a list of 13");
                continue;
            }
            intEq (d, at + "s", f[0].asNum (-1), h.s);
            numAbs (d, at + "t", f[1].asNum (-1), h.t, 1e-12);
            intEq (d, at + "rep", f[2].asNum (-1), h.rep ? 1 : 0);
            intEq (d, at + "forced", f[3].asNum (-1), h.forced ? 1 : 0);
            intEq (d, at + "slice", f[4].isNull() ? -1 : f[4].asNum (-2), h.slice);
            numAbs (d, at + "gain", f[5].asNum (-1), h.gain, 1e-12);
            intEq (d, at + "rev", f[6].asNum (-1), h.rev ? 1 : 0);
            intEq (d, at + "rat", f[7].asNum (-1), h.rat);
            numRel (d, at + "rate", f[8].asNum (-1), h.rate, 1e-12);
            intEq (d, at + "semis", f[9].asNum (-99), h.semis);
            intEq (d, at + "roll", f[10].asNum (-1), h.roll);
            intEq (d, at + "of", f[11].asNum (-1), h.of);
            intEq (d, at + "sub", f[12].asNum (-1), h.sub);

            seen.hits++;
            seen.roll += h.roll != 0;
            seen.sub1 += h.sub == 1;
            seen.sub2 += h.sub == 2;
            seen.forced += h.forced;
            seen.rep += h.rep;
            seen.rev += h.rev;
            seen.rat2 += h.rat == 2;
            seen.rat3 += h.rat == 3;
            seen.noSlice += h.slice < 0;
            seen.semis += h.semis != 0;
        }

        if (wthump != nullptr)
        {
            const auto& wl = wthump->items();
            if (wl.size() != tt::kLanes || wl[l].size() != gl.hits.size())
            {
                d.add (lane + " thump: the expected list does not fit the hits");
                continue;
            }
            for (std::size_t i = 0; i < gl.hits.size(); i++)
            {
                const double w = wl[l].items()[i].asNum (-1);
                const double t = tt::thump (gl.hits[i], static_cast<int> (l), S, slices);
                numRel (d, lane + " hit " + std::to_string (i) + " (step " + std::to_string (gl.hits[i].s) + ") thump", w, t, 1e-9);
                seen.thumpPositive += t > 0;
            }
        }
    }
}

} // namespace

TEST_CASE ("golden pattern: buildPattern and thump on every case", "[golden][pattern]")
{
    const auto cases = g::cases ("pattern");
    if (cases.empty())
        SKIP ("no golden cases of kind pattern");
    REQUIRE (cases.size() == kPatternCases);

    // every case has the same slices (kitchen, 48000, sens 0.55) and, for the source itself, the same rhythm
    const std::vector<tt::Slice> slices = tt::test::loadSlices (cases.front());
    REQUIRE (! slices.empty());
    for (std::size_t i = 0; i < slices.size(); i++)
        REQUIRE (slices[i].id == static_cast<int> (i));

    std::map<std::string, Value> batches;
    std::map<std::string, tt::Rhythm> rhythms;
    Seen seen;
    int failed = 0, known = 0;
    std::string failedIds;

    for (const auto& c : cases)
    {
        const std::string id = c.str ("id");
        INFO (id);
        const std::string batchName = c.obj ("files").str ("batch");
        REQUIRE (! batchName.empty());
        auto b = batches.find (batchName);
        if (b == batches.end())
            b = batches.emplace (batchName, g::loadJson (g::goldenDir() / batchName)).first;
        const auto& recs = b->second.arr ("cases");
        const auto index = static_cast<std::size_t> (c.obj ("params").num ("index", -1));
        REQUIRE (index < recs.size());
        const Value& rec = recs[index];
        REQUIRE (rec.str ("id") == id);

        std::string error;
        tt::State S;
        REQUIRE (tt::fromJson (rec.obj ("S"), S, error));
        REQUIRE (rec.str ("style") == S.style);

        // the pools: 5 lists of slice ids
        tt::Pools pools;
        const auto& wpools = rec.arr ("pools");
        REQUIRE (wpools.size() == tt::kLanes);
        for (std::size_t l = 0; l < tt::kLanes; l++)
            for (const Value& v : wpools[l].items())
            {
                const int sid = static_cast<int> (v.asNum (-1));
                REQUIRE (sid >= 0);
                REQUIRE (static_cast<std::size_t> (sid) < slices.size());
                pools[l].push_back (sid);
            }

        // the style tables: with the rhythm of the recording for the source itself
        const tt::Rhythm* rp = nullptr;
        if (rec.boolean ("rhythm", false))
        {
            const std::string rname = c.obj ("files").str ("rhythm");
            REQUIRE (! rname.empty());
            auto r = rhythms.find (rname);
            if (r == rhythms.end())
            {
                tt::Rhythm rh;
                const Value in = g::loadJson (g::goldenDir() / rname);
                REQUIRE (tt::fromJson (in.obj ("rhythm"), rh, error));
                r = rhythms.emplace (rname, rh).first;
            }
            rp = &r->second;
            seen.withRhythm++;
        }
        const tt::Tables tb = tt::styleTables (S.style, rp);
        const tt::RSet R = tt::randAll (static_cast<uint32_t> (rec.num ("seed", 0)));

        const tt::Pattern got = tt::buildPattern (S, R, pools, tb);

        Diffs d;
        compareCase (rec, got, S, slices, d, seen);
        if (d.total == 0)
            continue;
        if (g::isKnownDiff ("pattern", id))
        {
            known++;
            d.report ("pattern", id);   // WARN and a line for check.sh
            continue;
        }
        failed++;
        if (failed <= kDetailedFails)
            d.report ("pattern", id);
        else
            failedIds += " " + id;
    }

    if (failed > kDetailedFails)
        FAIL_CHECK ((failed - kDetailedFails) << " more cases differ:" << failedIds);
    CHECK (failed == 0);
    // the ceiling of known differences: 5 cases or 1% of the kind, whichever is more
    CHECK (known <= static_cast<int> (kPatternCases / 100));

    // the reference really walks every branch
    CHECK (seen.thumpCases == kThumpCases);
    CHECK (seen.withRhythm > 0);
    if (failed == 0 && known == 0)
    {
        CHECK (seen.hits > 0);
        CHECK (seen.roll > 0);
        CHECK (seen.sub1 > 0);
        CHECK (seen.sub2 > 0);
        CHECK (seen.forced > 0);
        CHECK (seen.rep > 0);
        CHECK (seen.rev > 0);
        CHECK (seen.rat2 > 0);
        CHECK (seen.rat3 > 0);
        CHECK (seen.noSlice > 0);
        CHECK (seen.semis > 0);
        CHECK (seen.thumpPositive > 0);
    }
}
