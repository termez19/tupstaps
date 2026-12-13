#include "core/render.h"

#include <algorithm>
#include <cmath>

#include "core/jsmath.h"

namespace tt
{

namespace
{
    constexpr double kPi = 3.14159265358979323846;  // Math.PI
}

// dsp.js:839-850
void playInto (std::span<float> out, std::span<const float> data, double rate, double start, double maxLen, double g,
               double fade)
{
    const long long N = static_cast<long long> (out.size());
    if (N == 0 || data.empty())
        return;

    const double dn = static_cast<double> (N);
    const double len = jsMin (std::floor ((static_cast<double> (data.size()) - 1.0) / rate), maxLen);
    const double fo = jsMax (1.0, jsMin (static_cast<double> (toI32 (len) >> 1), fade != 0.0 && fade == fade ? fade : 240.0));
    // let idx = ((start % N) + N) % N
    long long idx = static_cast<long long> (std::fmod (std::fmod (start, dn) + dn, dn));
    const long long last = static_cast<long long> (data.size()) - 1;

    for (long long i = 0; static_cast<double> (i) < len; i++)
    {
        const double pos = static_cast<double> (i) * rate;
        const long long i0 = static_cast<long long> (pos);  // pos | 0, pos >= 0
        const double fr = pos - static_cast<double> (i0);
        const long long i1 = i0 + 1 <= last ? i0 + 1 : last;  // never past the end for rate > 0 (JS would read undefined)
        const double d0 = data[static_cast<std::size_t> (i0)];
        const double v = d0 + (static_cast<double> (data[static_cast<std::size_t> (i1)]) - d0) * fr;
        const double di = static_cast<double> (i);
        const double fadeGain = di > len - fo ? (len - di) / fo : 1.0;
        out[static_cast<std::size_t> (idx)] = f32 (static_cast<double> (out[static_cast<std::size_t> (idx)]) + v * g * fadeGain);
        if (++idx == N)
            idx = 0;
    }
}

// dsp.js:854-881
Stems renderStems (const Pattern& pat, double sr, const State& S, std::span<const Slice> slices)
{
    const std::size_t N = static_cast<std::size_t> (jsMax (1.0, jsRound (pat.dur * sr)));
    Stems stems;
    for (int l = 0; l < kLanes; l++)
    {
        std::vector<float>& out = stems[static_cast<std::size_t> (l)];
        out.assign (N, 0.0f);
        const Snd& sn = S.snd[static_cast<std::size_t> (l)];

        std::vector<const Hit*> hs;
        for (const Hit& h : pat.lanes[static_cast<std::size_t> (l)].hits)
            if (h.slice >= 0 && static_cast<std::size_t> (h.slice) < slices.size())
                hs.push_back (&h);

        const double pr = jsm::pow (2.0, sn.pitch / 12.0);
        for (std::size_t i = 0; i < hs.size(); i++)
        {
            const Hit& h = *hs[i];
            const double next = i + 1 < hs.size() ? hs[i + 1]->t : hs[0]->t + pat.dur;
            const double room = l == 4 ? 1e9 : jsMax (0.02, next - h.t);  // LANES[l] === 'texture'
            const Slice& sl = slices[static_cast<std::size_t> (h.slice)];
            const std::vector<float>& data = h.rev ? sl.rev : sl.data;
            const double rate = h.rate * pr;
            const double keep = jsRound (static_cast<double> (data.size()) / rate * sn.decay);
            const double fade = sn.decay < 1 ? jsRound (keep * 0.45) : 240.0;
            if (h.rat > 1)
            {
                const double sub = jsMin (room, pat.sd) / static_cast<double> (h.rat);
                for (int j = 0; j < h.rat; j++)
                    playInto (out, data, rate, jsRound ((h.t + static_cast<double> (j) * sub) * sr),
                              jsMin (keep, jsRound (sub * sr)), h.gain * jsm::pow (0.82, static_cast<double> (j)), fade);
            }
            else
                playInto (out, data, rate, jsRound (h.t * sr), jsMin (keep, jsRound (room * sr)), h.gain, fade);
        }
        if (sn.tone != 0.0)
            tilt (out, sn.tone, sr);
    }
    return stems;
}

// dsp.js:884-891
void tilt (std::span<float> x, double t, double sr)
{
    const double f = t < 0 ? 700.0 : 2500.0;
    const double a = jsm::exp (-2.0 * kPi * f / sr);
    double y = 0;
    for (int pass = 0; pass < 2; pass++)  // first pass settles the loop wrap
        for (std::size_t i = 0; i < x.size(); i++)
        {
            const double xi = x[i];
            y = (1 - a) * xi + a * y;
            if (pass)
                x[i] = f32 (t < 0 ? xi + (y - xi) * -t : xi + (xi - y) * t * 1.5);
        }
}

// dsp.js:894-919
std::vector<float> room (std::span<const float> x, double sr)
{
    const std::size_t N = x.size();
    std::vector<float> out (N, 0.0f);
    const double k = sr / 44100.0;

    struct Comb
    {
        std::vector<float> b;
        std::size_t i = 0;
        double f = 0;
    };
    struct Ap
    {
        std::vector<float> b;
        std::size_t i = 0;
    };
    const auto size = [&] (double d) { return static_cast<std::size_t> (jsMax (1.0, jsRound (d * k))); };
    std::array<Comb, 6> combs;
    std::array<Ap, 3> aps;
    const double cd[6] { 1116, 1188, 1277, 1356, 1422, 1491 }, ad[3] { 556, 441, 341 };
    for (int i = 0; i < 6; i++)
        combs[static_cast<std::size_t> (i)].b.assign (size (cd[i]), 0.0f);
    for (int i = 0; i < 3; i++)
        aps[static_cast<std::size_t> (i)].b.assign (size (ad[i]), 0.0f);

    const std::size_t pre = static_cast<std::size_t> (jsMin (static_cast<double> (N), jsRound (1.6 * sr)));  // warm up on the end of the loop
    for (std::size_t j = N - pre; j < N + N; j++)
    {
        const bool pass = j >= N;
        const std::size_t n = pass ? j - N : j;
        const double v0 = static_cast<double> (x[n]) * 0.03;
        double y = 0;
        for (Comb& c : combs)
        {
            const double v = c.b[c.i];
            c.f = v * 0.75 + c.f * 0.25;
            c.b[c.i] = f32 (v0 + c.f * 0.82);
            if (++c.i == c.b.size())
                c.i = 0;
            y += v;
        }
        for (Ap& a : aps)
        {
            const double v = a.b[a.i], o = v - y;
            a.b[a.i] = f32 (y + v * 0.5);
            if (++a.i == a.b.size())
                a.i = 0;
            y = o;
        }
        if (pass)
            out[n] = f32 (y);
    }
    return out;
}

// dsp.js:921-945
MixResult mix (const Stems& stems, const State& S, double sr, bool noRoom)
{
    const std::size_t N = stems[0].size();
    MixResult res;
    res.out.assign (N, 0.0f);
    std::vector<float> send (N, 0.0f);
    std::vector<float>& out = res.out;
    bool any = false;
    for (int l = 0; l < kLanes; l++)
    {
        const LaneState& L = S.lanes[static_cast<std::size_t> (l)];
        if (L.mute)
            continue;
        const std::vector<float>& st = stems[static_cast<std::size_t> (l)];
        const double g = jsm::pow (10.0, L.db / 20.0) * 0.7, sp = S.snd[static_cast<std::size_t> (l)].space;
        for (std::size_t i = 0; i < N; i++)
            out[i] = f32 (static_cast<double> (out[i]) + static_cast<double> (st[i]) * g);
        if (sp > 0)
        {
            any = true;
            for (std::size_t i = 0; i < N; i++)
                send[i] = f32 (static_cast<double> (send[i]) + static_cast<double> (st[i]) * g * sp);
        }
    }
    if (any && ! noRoom)
    {
        const std::vector<float> w = room (send, sr != 0.0 ? sr : 48000.0);
        for (std::size_t i = 0; i < N; i++)
            out[i] = f32 (static_cast<double> (out[i]) + static_cast<double> (w[i]));
    }
    const double a = S.dirt.amt;
    if (a > 0)
    {
        const double k = 1 + a * 9, n = jsm::tanh (k);
        const bool hard = S.dirt.ch == "hard", fold = S.dirt.ch == "fold";
        for (std::size_t i = 0; i < N; i++)
        {
            const double v = static_cast<double> (out[i]) * k;
            out[i] = f32 (hard ? jsMax (-1.0, jsMin (1.0, v)) * 0.9
                          : fold ? jsm::sin (v * kPi / 2) * 0.8
                                 : jsm::tanh (v) / n);
        }
    }
    double pk = 0;
    for (std::size_t i = 0; i < N; i++)
        pk = jsMax (pk, std::fabs (static_cast<double> (out[i])));
    if (pk > 0.89)  // one static gain, never a pump
    {
        const double g = 0.89 / pk;
        for (std::size_t i = 0; i < N; i++)
            out[i] = f32 (static_cast<double> (out[i]) * g);
    }
    res.peak = jsMin (pk, 0.89);
    return res;
}

// dsp.js:1070-1089
LaneStemsResult laneStems (const Stems& stems, const State& S, double sr)
{
    const std::size_t N = stems[0].size();
    std::vector<float> sum (N, 0.0f);
    LaneStemsResult res;
    for (int l = 0; l < kLanes; l++)
    {
        const LaneState& L = S.lanes[static_cast<std::size_t> (l)];
        const std::vector<float>& st = stems[static_cast<std::size_t> (l)];
        const double g = jsm::pow (10.0, L.db / 20.0) * 0.7, sp = S.snd[static_cast<std::size_t> (l)].space;
        std::vector<float>& out = res.stems[static_cast<std::size_t> (l)];
        out.assign (N, 0.0f);
        for (std::size_t i = 0; i < N; i++)
            out[i] = f32 (static_cast<double> (st[i]) * g);
        if (sp > 0)
        {
            std::vector<float> send (N, 0.0f);
            for (std::size_t i = 0; i < N; i++)
                send[i] = f32 (static_cast<double> (out[i]) * sp);
            const std::vector<float> w = room (send, sr != 0.0 ? sr : 48000.0);
            for (std::size_t i = 0; i < N; i++)
                out[i] = f32 (static_cast<double> (out[i]) + static_cast<double> (w[i]));
        }
        if (! L.mute)
            for (std::size_t i = 0; i < N; i++)
                sum[i] = f32 (static_cast<double> (sum[i]) + static_cast<double> (out[i]));
    }
    double pk = 0;
    for (std::size_t i = 0; i < N; i++)
        pk = jsMax (pk, std::fabs (static_cast<double> (sum[i])));
    const double k = pk > 0.89 ? 0.89 / pk : 1.0;
    if (k != 1.0)
        for (auto& o : res.stems)
            for (std::size_t i = 0; i < N; i++)
                o[i] = f32 (static_cast<double> (o[i]) * k);
    res.gain = k;
    return res;
}

// dsp.js:1092-1099
std::vector<float> renderHit (const Slice& sl, const Snd& sn, double sr)
{
    const double rate = jsm::pow (2.0, sn.pitch / 12.0);
    const double keep = jsRound (static_cast<double> (sl.data.size()) / rate * sn.decay);
    const double count = jsMax (1.0, jsMin (std::floor ((static_cast<double> (sl.data.size()) - 1.0) / rate), keep));
    std::vector<float> out (static_cast<std::size_t> (count), 0.0f);
    playInto (out, sl.data, rate, 0, keep, 1, sn.decay < 1 ? jsRound (keep * 0.45) : 240.0);
    if (sn.tone != 0.0)
        tilt (out, sn.tone, sr);
    return out;
}

}  // namespace tt
