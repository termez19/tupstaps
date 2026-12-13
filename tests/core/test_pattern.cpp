// buildPattern and thump: what must hold for any input, without the reference (the numbers themselves are checked by
// tests/golden/test_golden_pattern.cpp).
#include <cstddef>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/pattern.h"
#include "core/state.h"
#include "core/styles.h"
#include "core/types.h"

namespace
{

// Pools that do not need real slices: two ids on each lane.
tt::Pools somePools()
{
    tt::Pools p;
    for (std::size_t l = 0; l < tt::kLanes; l++)
        p[l] = { static_cast<int> (2 * l), static_cast<int> (2 * l + 1) };
    return p;
}

tt::State stateOf (const std::string& style, const std::string& hat, int bars, double rolls)
{
    tt::State S = tt::defaultState();
    S.style = style;
    S.curves = tt::styleCurves (style, nullptr);
    S.hat = hat;
    S.bars = bars;
    S.rolls = rolls;
    return S;
}

tt::Pattern build (const tt::State& S, uint32_t seed, const tt::Pools& pools)
{
    return tt::buildPattern (S, tt::randAll (seed), pools, tt::styleTables (S.style, nullptr));
}

bool sameHit (const tt::Hit& a, const tt::Hit& b)
{
    return a.s == b.s && a.t == b.t && a.rep == b.rep && a.forced == b.forced && a.slice == b.slice && a.gain == b.gain
           && a.rev == b.rev && a.rat == b.rat && a.rate == b.rate && a.semis == b.semis && a.roll == b.roll && a.of == b.of
           && a.sub == b.sub;
}

} // namespace

TEST_CASE ("pattern: bars 1, 2 and 4 give 16, 32 and 64 steps", "[pattern]")
{
    for (int bars : { 1, 2, 4 })
    {
        const tt::State S = stateOf ("boom bap", "straight 8ths", bars, 0.15);
        const tt::Pattern p = build (S, 3, somePools());
        INFO ("bars " << bars);
        CHECK (p.steps == bars * 16);
        CHECK (p.sd == 60 / S.bpm / 4);
        CHECK (p.dur == p.steps * p.sd);
        std::size_t total = 0;
        for (const auto& lane : p.lanes)
        {
            CHECK (lane.on.size() == static_cast<std::size_t> (p.steps));
            CHECK (lane.rep.size() == static_cast<std::size_t> (p.steps));
            for (const tt::Hit& h : lane.hits)
            {
                CHECK (h.s >= 0);
                CHECK (h.s < p.steps);
                CHECK (h.t >= 0);
                CHECK (h.gain >= 0.15);
                CHECK (h.rate > 0);
                CHECK ((h.rat >= 1 && h.rat <= 3));
            }
            total += lane.hits.size();
        }
        CHECK (total > 0);
    }
}

TEST_CASE ("pattern: bars outside the grid stay inside the arrays", "[pattern]")
{
    tt::State S = stateOf ("trap", "double time", 8, 1);
    CHECK (build (S, 1, somePools()).steps == tt::kMaxSteps);
    S.bars = 0;
    const tt::Pattern none = build (S, 1, somePools());
    CHECK (none.steps == 0);
    for (const auto& lane : none.lanes)
    {
        CHECK (lane.on.empty());
        CHECK (lane.hits.empty());
    }
    S.bars = -3;
    CHECK (build (S, 1, somePools()).steps == 0);
}

TEST_CASE ("pattern: the same input gives the same pattern", "[pattern]")
{
    const tt::State S = stateOf ("drill", "uk drill gallop", 4, 1);
    const tt::Pattern a = build (S, 7, somePools()), b = build (S, 7, somePools());
    for (std::size_t l = 0; l < tt::kLanes; l++)
    {
        CHECK (a.lanes[l].on == b.lanes[l].on);
        CHECK (a.lanes[l].rep == b.lanes[l].rep);
        REQUIRE (a.lanes[l].hits.size() == b.lanes[l].hits.size());
        for (std::size_t i = 0; i < a.lanes[l].hits.size(); i++)
            CHECK (sameHit (a.lanes[l].hits[i], b.lanes[l].hits[i]));
    }
}

TEST_CASE ("pattern: empty pools give hits without a slice", "[pattern]")
{
    const tt::Pools none;
    std::vector<tt::Slice> noSlices;
    for (const char* hat : { "straight 8ths", "triplet flick", "uk drill flick" })
    {
        const tt::State S = stateOf ("drill", hat, 4, 1);
        const tt::Pattern p = build (S, 2, none);
        std::size_t total = 0;
        for (std::size_t l = 0; l < tt::kLanes; l++)
            for (const tt::Hit& h : p.lanes[l].hits)
            {
                CHECK (h.slice == -1);
                CHECK (tt::thump (h, static_cast<int> (l), S, noSlices) == 0.0);
                total++;
            }
        CHECK (total > 0);
    }
    // and with pools every hit has an id of its lane's pool
    const tt::Pools pools = somePools();
    const tt::Pattern p = build (stateOf ("drill", "triplet flick", 4, 1), 2, pools);
    for (std::size_t l = 0; l < tt::kLanes; l++)
        for (const tt::Hit& h : p.lanes[l].hits)
            CHECK ((h.slice == pools[l][0] || h.slice == pools[l][1]));
}

TEST_CASE ("pattern: a step forced off is silent, a step forced on plays", "[pattern]")
{
    const tt::Pools pools = somePools();
    // lanes without rolls: forced decides the step alone
    {
        tt::State S = stateOf ("boom bap", "straight 8ths", 2, 0);
        const tt::Pattern base = build (S, 5, pools);
        int checked = 0;
        for (std::size_t l = 0; l < tt::kLanes; l++)
        {
            // force off the first step that plays and force on the first one that does not
            int offAt = -1, onAt = -1;
            for (int s = 0; s < base.steps; s++)
            {
                if (offAt < 0 && base.lanes[l].on[static_cast<std::size_t> (s)] != 0)
                    offAt = s;
                if (onAt < 0 && base.lanes[l].on[static_cast<std::size_t> (s)] == 0)
                    onAt = s;
            }
            INFO ("lane " << l << ", off at " << offAt << ", on at " << onAt);
            if (offAt < 0 || onAt < 0)   // a lane that plays nothing (or everything) with this seed
                continue;
            checked++;
            tt::State F = S;
            F.forced[l][static_cast<std::size_t> (offAt)] = 0;
            F.forced[l][static_cast<std::size_t> (onAt)] = 1;
            const tt::Pattern p = build (F, 5, pools);
            CHECK (p.lanes[l].on[static_cast<std::size_t> (offAt)] == 0);
            CHECK (p.lanes[l].on[static_cast<std::size_t> (onAt)] == 1);
            CHECK (p.lanes[l].rep[static_cast<std::size_t> (offAt)] == 0);
            CHECK (p.lanes[l].rep[static_cast<std::size_t> (onAt)] == 0);
            int hitsOff = 0, hitsOn = 0;
            for (const tt::Hit& h : p.lanes[l].hits)
            {
                hitsOff += h.s == offAt;
                if (h.s == onAt)
                {
                    hitsOn++;
                    CHECK (h.forced);
                    CHECK_FALSE (h.rep);
                }
            }
            CHECK (hitsOff == 0);
            CHECK (hitsOn == 1);
        }
        CHECK (checked >= 3);   // the kick, the snare and the hats at least
    }
    // every step of a lane forced off: no hit at all, also inside rolls and grid parts of the hat figure
    for (const char* hat : { "double time", "stutter 1/64", "uk drill gallop", "ny drill rolls", "triplet run" })
        for (uint32_t seed : { 1u, 2u, 7u })
        {
            tt::State S = stateOf ("drill", hat, 4, 1);
            for (auto& v : S.forced[tt::kPerc])
                v = 0;
            const tt::Pattern p = build (S, seed, pools);
            INFO (hat << ", seed " << seed);
            CHECK (p.lanes[tt::kPerc].hits.empty());
            for (uint8_t v : p.lanes[tt::kPerc].on)
                CHECK (v == 0);
        }
    // every step of the kick lane forced on: one forced hit on each step
    {
        tt::State S = stateOf ("house", "offbeat open", 4, 1);
        for (auto& v : S.forced[0])
            v = 1;
        const tt::Pattern p = build (S, 4, pools);
        REQUIRE (p.lanes[0].hits.size() == 64);
        for (std::size_t i = 0; i < 64; i++)
        {
            CHECK (p.lanes[0].hits[i].s == static_cast<int> (i));
            CHECK (p.lanes[0].hits[i].forced);
        }
    }
}

TEST_CASE ("pattern: rolls and grid parts live on the percs lane only", "[pattern]")
{
    const tt::Pools pools = somePools();
    std::size_t rollNotes = 0, gridNotes = 0;
    for (const char* hat : { "double time", "32nd bursts", "uk drill gallop", "ny drill rolls" })
        for (uint32_t seed = 1; seed <= 8; seed++)
        {
            const tt::State S = stateOf ("drill", hat, 4, 1);
            const tt::Pattern p = build (S, seed, pools);
            INFO (hat << ", seed " << seed);
            for (std::size_t l = 0; l < tt::kLanes; l++)
            {
                const auto& hits = p.lanes[l].hits;
                bool anyRoll = false;
                for (const tt::Hit& h : hits)
                {
                    if (l != static_cast<std::size_t> (tt::kPerc))
                    {
                        CHECK (h.roll == 0);
                        CHECK (h.sub == 0);
                    }
                    if (h.roll != 0)
                    {
                        anyRoll = true;
                        rollNotes++;
                        CHECK (h.roll >= 1);
                        CHECK (h.roll <= h.of);
                        CHECK (h.sub == 0);
                        CHECK_FALSE (h.rev);
                        CHECK (h.rat == 1);
                        CHECK (tt::thump (h, static_cast<int> (l), S, {}) == 0.0);
                    }
                    else
                        CHECK (h.of == 0);
                    if (h.sub != 0)
                    {
                        gridNotes++;
                        CHECK ((h.sub == 1 || h.sub == 2));
                        CHECK_FALSE (h.rep);
                    }
                }
                if (anyRoll)   // a lane with a fired roll is sorted by time
                    for (std::size_t i = 1; i < hits.size(); i++)
                        CHECK (hits[i - 1].t <= hits[i].t);
            }
            // rolls at 0: no roll notes
            tt::State Z = S;
            Z.rolls = 0;
            const tt::Pattern z = build (Z, seed, pools);
            for (const tt::Hit& h : z.lanes[tt::kPerc].hits)
                CHECK (h.roll == 0);
        }
    CHECK (rollNotes > 0);
    CHECK (gridNotes > 0);
}

TEST_CASE ("thump: the gates", "[pattern]")
{
    tt::State S = tt::defaultState();
    std::vector<tt::Slice> slices (1);
    slices[0].id = 0;
    slices[0].feat.low.fill (1.0);   // all the low end there is
    slices[0].feat.dur = 200;
    slices[0].feat.lowNew = 1;

    tt::Hit h;
    h.s = 0;
    h.slice = 0;
    h.gain = 1;
    h.rate = 1;
    const double full = tt::thump (h, 0, S, slices);
    CHECK (full > 0.0);
    CHECK (full <= 1.0);

    tt::Hit off = h;
    off.s = 3;   // an odd 16th thumps less than the one of the bar
    CHECK (tt::thump (off, 0, S, slices) < full);
    CHECK (tt::thump (off, 0, S, slices) > 0.0);

    tt::Hit x = h;
    x.slice = -1;
    CHECK (tt::thump (x, 0, S, slices) == 0.0);
    x = h;
    x.slice = 5;   // not a slice
    CHECK (tt::thump (x, 0, S, slices) == 0.0);
    x = h;
    x.rev = true;
    CHECK (tt::thump (x, 0, S, slices) == 0.0);
    x = h;
    x.roll = 1;
    x.of = 2;
    CHECK (tt::thump (x, 0, S, slices) == 0.0);
    x = h;
    x.sub = 2;
    CHECK (tt::thump (x, 0, S, slices) == 0.0);
    x = h;
    x.gain = 0.2;   // a quiet hit is 0 however low
    CHECK (tt::thump (x, 0, S, slices) == 0.0);

    tt::State M = S;
    M.lanes[0].mute = true;
    CHECK (tt::thump (h, 0, M, slices) == 0.0);
    CHECK (tt::thump (h, -1, S, slices) == 0.0);
    CHECK (tt::thump (h, tt::kLanes, S, slices) == 0.0);

    slices[0].feat.low.fill (0.0);   // a thin hit is 0 however loud
    CHECK (tt::thump (h, 0, S, slices) == 0.0);
}

TEST_CASE ("pattern: the stutter never cuts up a main hit of the style", "[pattern]")
{
    // Stutter and tape at full on every lane: every hit that may be cut up is, and the x of the skeleton never is.
    for (const char* style : { "dembow", "boom bap", "trap" })
    {
        tt::State S = stateOf (style, "straight 8ths", 4, 0.15);
        S.skel = 0;
        S.tape.amt = 1;
        S.tape.rat = 1;
        S.tape.lanes = { true, true, true, true, true };
        const tt::StyleInfo info = tt::styleInfo (style, nullptr);
        REQUIRE_FALSE (info.skel.empty());
        const tt::SkelVariant& sk = info.skel.front();
        int mainHits = 0, cutOthers = 0;
        for (uint32_t seed = 1; seed <= 40; seed++)
        {
            const tt::Pattern p = build (S, seed, somePools());
            for (int l = 0; l <= 1; l++)
            {
                const std::string& anc = l == 0 ? sk.tups : sk.taps;
                for (const tt::Hit& h : p.lanes[static_cast<std::size_t> (l)].hits)
                {
                    const bool main = ! anc.empty() && anc[static_cast<std::size_t> (h.s) % anc.size()] == 'x';
                    if (main)
                    {
                        ++mainHits;
                        REQUIRE (h.rat == 1);
                    }
                    else if (h.rat > 1)
                        ++cutOthers;
                }
            }
        }
        CHECK (mainHits > 0);
        CHECK (cutOthers > 0);   // the rest is still cut up
    }
}
