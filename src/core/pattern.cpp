#include "core/pattern.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

#include "core/analysis/analysis.h"
#include "core/grid.h"
#include "core/jsmath.h"
#include "core/tables.h"

namespace tt
{

namespace
{

// A note of a part of the hat line on its own grid (dsp.js:740).
struct GridNote
{
    double q = 0;        // the place in 16ths, may be a fraction
    char c = '.';        // the letter of the note: x a o g
    double semis = 0;
    bool on = false;
};

// A place where a roll may fire: [step, roll, chance] (dsp.js:767-769).
struct Slot
{
    int s = 0;
    const RollDef* r = nullptr;
    double p = 0;
};

// ACC[c] (dsp.js:487): false when the letter has no weight (ACC[c] === undefined).
bool accLookup (char c, double& w) noexcept
{
    for (const AccEntry& e : kAccTable)
        if (e.c == c)
        {
            w = e.w;
            return true;
        }
    return false;
}

// pool.length ? pool[Math.floor(v * pool.length)] : null (dsp.js:786, :801, :806). v is a draw of the generator,
// 0 <= v < 1; the index is still kept inside the pool so that a foreign R cannot read past it.
int pick (const std::vector<int>& pool, double v) noexcept
{
    if (pool.empty())
        return -1;
    const double n = static_cast<double> (pool.size());
    double i = std::floor (v * n);
    if (!(i >= 0))
        i = 0;
    if (i > n - 1)
        i = n - 1;
    return pool[static_cast<std::size_t> (i)];
}

} // namespace

// dsp.js:714-820
Pattern buildPattern (const State& S, const RSet& R, const Pools& pl, const Tables& tb)
{
    Pattern out;
    // S.bars * 16 (dsp.js:716). The arrays of R and S.forced hold kMaxSteps steps: the prototype never has more
    // (bars 1, 2, 4), a larger S.bars would read undefined there, so the count is limited here.
    const int steps = std::clamp (S.bars * 16, 0, kMaxSteps);
    const double sd = 60 / S.bpm / 4;
    const double dur = steps * sd;
    out.steps = steps;
    out.sd = sd;
    out.dur = dur;

    const StyleDef* st = findStyle (S.style);   // STYLES[S.style]: undefined for the source itself (dsp.js:717)
    const HatDef* fig = findHat (S.hat);        // HATS[S.hat] || null
    // sk = st && st.skel ? st.skel[min(len - 1, floor(clamp01(S.skel || 0) * len))] : null (dsp.js:718)
    const SkelVariant* sk = nullptr;
    if (st != nullptr && !st->skel.empty())
    {
        const double len = static_cast<double> (st->skel.size());
        const double v = S.skel != S.skel ? 0.0 : S.skel;   // S.skel || 0
        const double i = jsMin (len - 1, std::floor (clamp01 (v) * len));
        sk = &st->skel[static_cast<std::size_t> (i)];
    }

    // where the hat rolls may aim: the snare and the bar ends (dsp.js:721-724)
    std::vector<int> snares, barEnds;
    for (int s = 0; s < steps; s++)
    {
        // sk && sk[1] ? sk[1][s % sk[1].length] === 'x' : tb[1][s % 16] >= 0.8 (an empty string is falsy)
        const bool hit = (sk != nullptr && !sk->taps.empty())
                             ? sk->taps[static_cast<std::size_t> (s) % sk->taps.size()] == 'x'
                             : tb[1][static_cast<std::size_t> (s % 16)] >= 0.8;
        if (hit)
            snares.push_back (s);
    }
    if (snares.empty())
        for (int s = 8; s < steps; s += 16)
            snares.push_back (s);
    for (int s = 16; s <= steps; s += 16)
        barEnds.push_back (s);

    static const std::string kNoLine;
    const auto nSteps = static_cast<std::size_t> (steps);

    for (int l = 0; l < kLanes; l++)
    {
        const auto ul = static_cast<std::size_t> (l);
        std::vector<uint8_t> on (nSteps, 0), rep (nSteps, 0);
        std::vector<int> src (nSteps, 0);
        std::vector<Hit> hits;
        const auto& RL = R[ul].k;
        const bool tapeOn = S.tape.lanes[ul];
        const std::vector<int>& pool = pl[ul];
        const auto& forced = S.forced[ul];
        // anc = l === PERC ? fig && fig.line : sk && sk[l] (dsp.js:729). sk has the tups and the taps only: sk[3] and
        // sk[4] are undefined, and an empty string is falsy too, so "no anchors" is the empty line here.
        const std::string& anc = l == kPerc ? (fig != nullptr ? fig->line : kNoLine)
                                 : sk == nullptr ? kNoLine
                                 : l == 0 ? sk->tups
                                 : l == 1 ? sk->taps
                                          : kNoLine;

        // the parts of a hat line on their own grid: own = the steps they cover, gn = the notes that start in
        // each step (dsp.js:731-743). gn[s] === null is an empty list here.
        const bool hasOwn = l == kPerc && fig != nullptr && !fig->grid.empty() && !anc.empty();
        std::vector<uint8_t> own (nSteps, 0);
        std::vector<std::vector<GridNote>> gn (hasOwn ? nSteps : 0);
        if (hasOwn)
        {
            const int ancLen = static_cast<int> (anc.size());
            for (int s0 = 0; s0 < steps; s0 += ancLen)
                for (const GridSeg& sg : fig->grid)
                {
                    const int n = static_cast<int> (sg.pat.size());
                    for (int j = 0; j < sg.len; j++)
                        if (s0 + sg.at + j >= 0 && s0 + sg.at + j < steps)
                            own[static_cast<std::size_t> (s0 + sg.at + j)] = 1;
                    for (int j = 0; j < n; j++)
                    {
                        const char c = sg.pat[static_cast<std::size_t> (j)];
                        // q = s0 + sg.at + j * sg.len / n, sj = Math.floor(q + 1e-9) (dsp.js:738)
                        const double q = static_cast<double> (s0 + sg.at) + static_cast<double> (j * sg.len) / n;
                        const double sj = std::floor (q + 1e-9);
                        if (c == '.' || sj >= steps || sj < 0)
                            continue;
                        GridNote note;
                        note.q = q;
                        note.c = c;
                        // sg.pit ? sg.pit[0] + (sg.pit[1] - sg.pit[0]) * (n > 1 ? j / (n - 1) : 0) : 0 (dsp.js:740)
                        note.semis = sg.hasPit
                                         ? sg.pit[0] + (sg.pit[1] - sg.pit[0]) * (n > 1 ? static_cast<double> (j) / (n - 1) : 0.0)
                                         : 0.0;
                        gn[static_cast<std::size_t> (sj)].push_back (note);
                    }
                }
        }

        // at = s => own && own[s] ? '#' : anc ? anc[s % anc.length] : '.' (dsp.js:744)
        const auto at = [&] (int s) -> char {
            const auto us = static_cast<std::size_t> (s);
            if (hasOwn && own[us] != 0)
                return '#';
            return anc.empty() ? '.' : anc[us % anc.size()];
        };
        // dens = s => evalCurve(S.curves.density, (s + 0.5) / steps) * S.push * S.lanes[l].busy (dsp.js:745)
        const auto dens = [&] (int s) -> double {
            return evalCurve (S.curves.density, (s + 0.5) / steps) * S.push * S.lanes[ul].busy;
        };

        // the rule of each step (dsp.js:746-761)
        for (int s = 0; s < steps; s++)
        {
            const auto us = static_cast<std::size_t> (s);
            const double x = (s + 0.5) / steps;
            const int p16 = s % 16;
            const int f = forced[us];   // -1 = null
            const char a = at (s);
            if (hasOwn && own[us] != 0)
            {
                // a step of a grid part: each of its notes is an anchor; forced on with no note = a plain hit
                const double d = dens (s);
                bool any = false;
                for (GridNote& n : gn[us])
                {
                    n.on = f == 1 || (f != 0 && RL[kHit][us] < clamp01 ((d - 0.05) / (n.c == 'x' ? 0.2 : 0.3)));
                    any = any || n.on;
                }
                on[us] = (f == 1 || any) ? 1 : 0;
                src[us] = s;
                rep[us] = 0;
            }
            else if (f == 1 || f == 0)
            {
                on[us] = f == 1 ? 1 : 0;
                src[us] = s;
                rep[us] = 0;
            }
            else if (a != '.')
            {
                on[us] = RL[kHit][us] < clamp01 ((dens (s) - 0.05) / (a == 'x' ? 0.2 : 0.3)) ? 1 : 0;
                src[us] = s;
                rep[us] = 0;
            }
            else if (s >= 16 && at (s - 16) == '.' && RL[kRep][us] < evalCurve (S.curves.repeat, x))
            {
                on[us] = on[us - 16];
                src[us] = src[us - 16];
                rep[us] = 1;
            }
            else
            {
                on[us] = RL[kHit][us] < prob (weight (tb, l, p16, evalCurve (S.curves.offbeat, x)), dens (s)) ? 1 : 0;
                src[us] = s;
                rep[us] = 0;
            }
        }

        // the rolls of the hat figure (dsp.js:762-782)
        std::vector<uint8_t> cov (nSteps, 0);
        std::vector<Slot> rolls;   // the fired ones: [step, roll]
        if (l == kPerc && fig != nullptr && S.rolls > 0)
        {
            const auto& rr = RL[kRol];   // RL.rol || RL.hum: rol is always there
            std::vector<Slot> slots;
            const int cyc = fig->cyc > 0 ? fig->cyc : 16;   // fig.cyc || 16
            for (const RollDef& r : fig->rolls)
                if (r.isInto())
                {
                    const bool bar = r.to == "bar";
                    const std::vector<int>& tg = bar ? barEnds : snares;
                    const double share = bar ? 1.0 : jsMax (1.0, static_cast<double> (tg.size()) / S.bars);
                    for (std::size_t i = 0; i < tg.size(); i++)
                    {
                        // p = Array.isArray(r.p) ? r.p[i % r.p.length] : r.p; a number is a list of one here
                        // (an empty list would be undefined in JS: `p > 0` is false)
                        if (r.p.empty())
                            continue;
                        const double p = r.p[i % r.p.size()];
                        const int a = tg[i];
                        if (a - r.len >= 0 && p > 0)
                            slots.push_back ({ a - r.len, &r, p / share });
                    }
                }
            for (int s0 = 0; s0 < steps; s0 += cyc)
                for (const RollDef& r : fig->rolls)
                    if (!r.isInto() && !r.p.empty() && s0 + r.at >= 0 && s0 + r.at + r.len <= steps)
                        slots.push_back ({ s0 + r.at, &r, r.p[0] });
            // cycle by cycle; the aimed rolls first, then the figure's own order: the key is the cycle only, the rest
            // is the stability of the sort (dsp.js:770; a slot never starts below 0, so the division is the floor)
            std::stable_sort (slots.begin(), slots.end(),
                              [cyc] (const Slot& a, const Slot& b) { return a.s / cyc < b.s / cyc; });
            for (const Slot& sl : slots)
            {
                const int s = sl.s;
                const RollDef& r = *sl.r;
                const auto us = static_cast<std::size_t> (s);
                bool go = rr[us] < clamp01 (sl.p * S.rolls * 2) * clamp01 ((dens (s) - 0.05) / 0.2);
                for (int j = 0; go && j < r.len; j++)
                    if (cov[us + static_cast<std::size_t> (j)] != 0)
                        go = false;
                if (!go)
                    continue;
                for (int j = 0; j < r.len; j++)
                {
                    const auto uj = us + static_cast<std::size_t> (j);
                    const int f = forced[uj];
                    if (r.n == 0 && f == 1)   // a step forced on stays a plain hit inside a gap
                    {
                        on[uj] = 1;
                        continue;
                    }
                    cov[uj] = 1;
                    on[uj] = (r.n > 0 && f != 0) ? 1 : 0;
                }
                rolls.push_back ({ s, &r, 0.0 });
            }
        }

        // the hits (dsp.js:783-816)
        for (int s = 0; s < steps; s++)
        {
            const auto us = static_cast<std::size_t> (s);
            if (on[us] == 0 || cov[us] != 0)
                continue;
            if (hasOwn && own[us] != 0 && !gn[us].empty())
            {
                // the notes of a grid part, at their own places inside the step (sub: 1 on the 16th line, 2 off it)
                const int slice = pick (pool, RL[kVar][us]);
                const double off = (RL[kHum][us] - 0.5) * 2 * (1 - tightOf (S)) * kLooseMs / 1000;
                for (const GridNote& n : gn[us])
                {
                    if (!n.on)
                        continue;
                    double acc = 0;
                    accLookup (n.c, acc);   // the letters of a part are x a o g (a foreign one would be NaN in JS)
                    Hit h;
                    h.s = s;
                    h.t = jsMax (0.0, n.q * sd + off);
                    h.rep = false;
                    h.forced = forced[us] == 1;
                    h.slice = slice;
                    h.gain = jsMax (0.2, 0.55 + 0.45 * acc + (RL[kAcc][us] - 0.5) * 0.25);
                    h.rev = false;
                    h.rat = 1;
                    h.rate = jsm::pow (2, n.semis / 12);
                    h.semis = static_cast<int> (jsRound (n.semis));
                    h.sub = std::fabs (n.q - s) < 1e-6 ? 1 : 2;
                    hits.push_back (h);
                }
                continue;
            }
            const int k = src[us];
            const auto uk = static_cast<std::size_t> (k);
            const char ak = at (k);
            // w = ACC[ak] !== undefined ? ACC[ak] : Math.min(1, weight(...)) (dsp.js:795)
            double w = 0;
            if (!accLookup (ak, w))
                w = jsMin (1.0, weight (tb, l, k % 16, evalCurve (S.curves.offbeat, (k + 0.5) / steps)));
            const double amt = tapeOn ? S.tape.amt : 0.0;
            const double semis = jsRound ((RL[kPit][uk] - 0.5) * 2 * S.tape.pitch * amt);
            Hit h;
            h.s = s;
            h.t = hitTime (s, S, sd, RL[kHum][uk]);
            h.rep = rep[us] != 0;
            h.forced = forced[us] == 1;
            h.slice = pick (pool, RL[kVar][uk]);
            h.gain = jsMax (0.2, 0.55 + 0.45 * w + (RL[kAcc][uk] - 0.5) * 0.25);
            h.rev = RL[kRev][uk] < S.tape.rev * amt;
            // the main hits of the style (an x of the skeleton on tups and taps) are never cut up by the stutter
            h.rat = l <= 1 && ak == 'x' ? 1 : RL[kRat][uk] < S.tape.rat * amt ? (RL[kRat][uk] < S.tape.rat * amt * 0.4 ? 3 : 2) : 1;
            h.rate = jsm::pow (2, semis / 12);
            h.semis = static_cast<int> (semis);
            hits.push_back (h);
        }
        for (const Slot& sl : rolls)
        {
            const int s = sl.s;
            const RollDef& r = *sl.r;
            const int slice = pick (pool, RL[kVar][static_cast<std::size_t> (s)]);
            for (int j = 0; j < r.n; j++)
            {
                const double u = r.n > 1 ? static_cast<double> (j) / (r.n - 1) : 0.0;
                const double q = s + static_cast<double> (j * r.len) / r.n;
                const double sjd = std::floor (q + 1e-9);
                // a roll lies inside the steps, so sj is a step; the check keeps a foreign table from reading past
                if (!(sjd >= 0) || sjd >= steps)
                    continue;
                const int sj = static_cast<int> (sjd);
                if (forced[static_cast<std::size_t> (sj)] == 0)
                    continue;
                const double semis = r.pit[0] + (r.pit[1] - r.pit[0]) * u;
                Hit h;
                h.s = sj;
                h.t = q * sd;
                h.rep = false;
                h.forced = false;
                h.slice = slice;
                h.gain = jsMax (0.15, r.vel[0] + (r.vel[1] - r.vel[0]) * u);
                h.rev = false;
                h.rat = 1;
                h.rate = jsm::pow (2, semis / 12);
                h.semis = static_cast<int> (jsRound (semis));
                h.roll = j + 1;
                h.of = r.n;
                hits.push_back (h);
            }
        }
        // hits.sort((a, b) => a.t - b.t), only when a roll fired; stable as in V8 (dsp.js:817)
        if (!rolls.empty())
            std::stable_sort (hits.begin(), hits.end(), [] (const Hit& a, const Hit& b) { return a.t < b.t; });

        out.lanes[ul].on = std::move (on);
        out.lanes[ul].rep = std::move (rep);
        out.lanes[ul].hits = std::move (hits);
    }
    return out;
}

// dsp.js:828-837
double thump (const Hit& h, int lane, const State& S, std::span<const Slice> slices)
{
    if (lane < 0 || lane >= kLanes)
        return 0.0;
    const auto ul = static_cast<std::size_t> (lane);
    const LaneState& L = S.lanes[ul];
    const Snd& sn = S.snd[ul];   // S.snd[l] || NEUTRAL: a State always has it
    // !h.slice || h.rev || h.roll || h.sub || L.mute
    if (h.slice < 0 || static_cast<std::size_t> (h.slice) >= slices.size() || h.rev || h.roll != 0 || h.sub != 0 || L.mute)
        return 0.0;
    const Slice& sl = slices[static_cast<std::size_t> (h.slice)];
    const double rate = h.rate * jsm::pow (2, sn.pitch / 12);
    const double kept = jsm::sqrt (jsMin (1.0, sn.decay * jsMax (1.0, sl.feat.dur / 120)));
    // h.slice.feat.lowNew ?? 1: Feat::lowNew is 1 when the analysis did not set it
    const double low = lowAt (sl, 160 / rate) * kept * jsm::sqrt (sl.feat.lowNew);
    const double level = h.gain * jsm::pow (10, L.db / 20);
    const double beat = h.s % 16 == 0 ? 1.0 : h.s % 4 == 0 ? 0.9 : h.s % 2 == 0 ? 0.6 : 0.4;
    return clamp01 ((low - 0.2) / 0.4) * clamp01 ((level - 0.35) / 0.6) * beat;
}

} // namespace tt
