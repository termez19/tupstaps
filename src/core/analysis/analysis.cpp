// A literal port of the analysis of the prototype (proto/dsp.js:31-319). The order of the floating point
// operations, the float32 stores and the comparisons follow the JS line by line: onsets and classes sit on
// thresholds, so a "cleaner" formula can move a slice. Line numbers in the comments are those of proto/dsp.js.
#include "core/analysis/analysis.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <utility>

#include "core/jsmath.h"

namespace tt
{

namespace
{
    constexpr double kPi = 3.141592653589793;   // Math.PI
    constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

    // A JS number that the code uses as an integer (a length, an index, a result of Math.round / floor / ceil).
    // Out of the int range (a senseless sample rate) it saturates instead of being undefined behaviour.
    int toInt (double v) noexcept
    {
        if (v != v)
            return 0;
        if (v >= 2147483647.0)
            return std::numeric_limits<int>::max();
        if (v <= -2147483648.0)
            return std::numeric_limits<int>::min();
        return static_cast<int> (v);
    }

    int roundInt (double v) noexcept { return toInt (jsRound (v)); }

    // A sample rate the integer arithmetic below is safe for. Anything else is not audio: the public entry
    // points return nothing for it (the JS has no defined result there either).
    bool validRate (double sr) noexcept { return sr > 0.0 && sr <= 1.0e7; }

    // Math.floor(a / b) for integers, b > 0.
    int floorDiv (int a, int b) noexcept
    {
        const int q = a / b;
        return (a % b != 0 && a < 0) ? q - 1 : q;
    }

    // Math.ceil(a / b) for integers, a >= 0, b > 0.
    int ceilDiv (int a, int b) noexcept { return a / b + (a % b != 0 ? 1 : 0); }

    double percentileSorted (std::vector<double>& c, double q)
    {
        std::stable_sort (c.begin(), c.end());                                    // dsp.js:134
        const double len = static_cast<double> (c.size());
        const double idx = jsMin (len - 1.0, std::floor (q * len));               // dsp.js:135
        if (! (idx >= 0.0) || idx >= len)
            return -120.0;                                                        // c[...] ?? -120
        return c[static_cast<std::size_t> (idx)];
    }

    constexpr std::array<double, 4> kBand { 140.0, 220.0, 2500.0, 5000.0 };       // BAND (dsp.js:177)
    constexpr int kLowB = 2;                                                      // LOWB
    constexpr double kGrow = 1.5;                                                 // GROW
} // namespace

// ---------- FFT (dsp.js:32-52) ----------
void fft (std::span<double> re, std::span<double> im)
{
    const int n = static_cast<int> (re.size());
    for (int i = 1, j = 0; i < n; i++)                                            // dsp.js:34
    {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
        {
            std::swap (re[static_cast<std::size_t> (i)], re[static_cast<std::size_t> (j)]);
            std::swap (im[static_cast<std::size_t> (i)], im[static_cast<std::size_t> (j)]);
        }
    }
    double* const r = re.data();
    double* const m = im.data();
    for (int len = 2; len <= n; len <<= 1)                                        // dsp.js:40
    {
        const double ang = -2.0 * kPi / len;
        const double wr = jsm::cos (ang), wi = jsm::sin (ang);
        const int h = len >> 1;
        for (int i = 0; i < n; i += len)
        {
            double cr = 1.0, ci = 0.0;
            for (int k = 0; k < h; k++)
            {
                const int a = i + k, b = a + h;
                const double tr = r[b] * cr - m[b] * ci, ti = r[b] * ci + m[b] * cr;   // dsp.js:46
                r[b] = r[a] - tr;
                m[b] = m[a] - ti;
                r[a] += tr;
                m[a] += ti;
                const double nc = cr * wr - ci * wi;                              // dsp.js:48
                ci = cr * wi + ci * wr;
                cr = nc;
            }
        }
    }
}

// ---------- hann (dsp.js:54-59) ----------
// The JS cache is a global object keyed by n. Here it is the last n per thread: the values are the same with
// or without a cache, and there is no state shared between threads or plugin instances.
const std::vector<double>& hann (int n)
{
    thread_local int cachedN = -1;
    thread_local std::vector<double> w;
    if (n == cachedN)
        return w;

    w.assign (static_cast<std::size_t> (std::max (0, n)), 0.0);
    for (int i = 0; i < n; i++)
        w[static_cast<std::size_t> (i)] = 0.5 - 0.5 * jsm::cos (2.0 * kPi * i / (n - 1));   // dsp.js:57
    cachedN = n;
    return w;
}

// ---------- percentile (dsp.js:133-136) ----------
double percentile (std::span<const float> a, double q)
{
    std::vector<double> c (a.begin(), a.end());                                   // Array.from: numbers
    return percentileSorted (c, q);
}

double percentile (std::span<const double> a, double q)
{
    std::vector<double> c (a.begin(), a.end());
    return percentileSorted (c, q);
}

// ---------- blockEnv (dsp.js:138-146) ----------
std::vector<float> blockEnv (std::span<const float> x, int bs)
{
    const int len = static_cast<int> (x.size());
    if (bs < 1 || len == 0)
        return {};
    const int n = ceilDiv (len, bs);
    std::vector<float> e (static_cast<std::size_t> (n));
    for (int b = 0; b < n; b++)
    {
        float m = 0.0f;
        for (int i = b * bs, j = std::min (len, i + bs); i < j; i++)
        {
            const float a = std::fabs (x[static_cast<std::size_t> (i)]);
            if (a > m)
                m = a;
        }
        e[static_cast<std::size_t> (b)] = m;
    }
    return e;
}

// ---------- onsets (dsp.js:62-131) ----------
std::vector<int> detectOnsets (std::span<const float> x, double sr, double sens)
{
    constexpr int N = 1024, H = 256, nb = N >> 1;
    if (! validRate (sr))
        return {};
    const int len = static_cast<int> (x.size());
    const int frames = std::max (0, floorDiv (len - N, H) + 1);                   // dsp.js:64
    std::vector<double> flux (static_cast<std::size_t> (frames), 0.0);
    {
        const std::vector<double>& win = hann (N);
        std::vector<double> prev (nb, 0.0), cur (nb, 0.0), re (N), im (N);
        for (int f = 0; f < frames; f++)
        {
            const int o = f * H;
            for (int i = 0; i < N; i++)
            {
                re[static_cast<std::size_t> (i)] = static_cast<double> (x[static_cast<std::size_t> (o + i)]) * win[static_cast<std::size_t> (i)];
                im[static_cast<std::size_t> (i)] = 0.0;
            }
            fft (re, im);
            double s = 0.0;
            for (int k = 1; k < nb; k++)
            {
                const auto ku = static_cast<std::size_t> (k);
                cur[ku] = jsm::log1p (10.0 * jsm::hypot (re[ku], im[ku]));        // dsp.js:74
                const double d = cur[ku] - prev[ku];
                if (d > 0.0)
                    s += d;
            }
            flux[static_cast<std::size_t> (f)] = f ? s : 0.0;                     // dsp.js:78
            std::swap (prev, cur);
        }
    }
    double mx = 0.0;
    for (int f = 0; f < frames; f++)
        mx = jsMax (mx, flux[static_cast<std::size_t> (f)]);
    // dsp.js:83 is `if (mx <= 0) return []`. A NaN or infinite mx (NaN or infinite samples in x) also ends here:
    // the JS goes on with a flux of NaN, which has no defined result worth keeping.
    if (! (mx > 0.0) || ! std::isfinite (mx))
        return {};
    for (int f = 0; f < frames; f++)
        flux[static_cast<std::size_t> (f)] /= mx;

    const double delta = 0.035 + (1.0 - sens) * 0.22;                             // dsp.js:86
    constexpr int W = 8;
    const int minGap = roundInt (0.045 * sr);
    const int bs = std::max (1, roundInt (sr / 2000.0));
    const std::vector<float> env = blockEnv (x, bs);                              // 0.5 ms blocks
    const int envLen = static_cast<int> (env.size());
    std::vector<std::pair<int, int>> cand;
    std::vector<double> buf;
    buf.reserve (2 * W + 1);
    for (int f = 1; f < frames - 1; f++)                                          // dsp.js:91
    {
        const double v = flux[static_cast<std::size_t> (f)];
        bool isMax = true;
        for (int k = -3; k <= 3 && isMax; k++)
            if (k && f + k >= 0 && f + k < frames && flux[static_cast<std::size_t> (f + k)] > v)
                isMax = false;
        if (! isMax || v < 0.03)
            continue;
        buf.clear();
        for (int k = std::max (0, f - W); k <= std::min (frames - 1, f + W); k++)
            buf.push_back (flux[static_cast<std::size_t> (k)]);
        std::stable_sort (buf.begin(), buf.end());                                // dsp.js:98
        if (v < buf[buf.size() >> 1] + delta)
            continue;
        cand.emplace_back (std::max (0, f * H - H), f * H + N);
    }

    // a second detector: a jump in loudness (dsp.js:102-118). 20 ms RMS, 2.5 ms hop
    const int eb = roundInt (sr / 400.0);
    constexpr int win2 = 8;
    if (eb >= 1)
    {
        const int ne = len / eb;
        std::vector<double> db (static_cast<std::size_t> (ne));
        for (int b = 0; b < ne; b++)
        {
            double q = 0.0;
            const int i0 = std::max (0, (b - win2 + 1) * eb), i1 = (b + 1) * eb;
            for (int i = i0; i < i1; i++)
            {
                const double xi = static_cast<double> (x[static_cast<std::size_t> (i)]);
                q += xi * xi;
            }
            db[static_cast<std::size_t> (b)] = 10.0 * jsm::log10 (q / (i1 - i0) + 1e-12);   // dsp.js:108
        }
        const double floorDb = percentile (std::span<const double> (db), 0.2);
        const double thr = 6.0 + (1.0 - sens) * 10.0;                             // dsp.js:110
        for (int b = 16; b < ne; b++)
        {
            double lo = std::numeric_limits<double>::infinity(), hi = -std::numeric_limits<double>::infinity();
            for (int k = b - 16; k < b - 8; k++)
            {
                lo = jsMin (lo, db[static_cast<std::size_t> (k)]);
                hi = jsMax (hi, db[static_cast<std::size_t> (k)]);
            }
            const double cur = db[static_cast<std::size_t> (b)];
            if (cur - lo > thr && cur - hi > thr * 0.6 && cur > floorDb + 15.0)    // dsp.js:114
            {
                cand.emplace_back (std::max (0, (b - 12) * eb), (b + 2) * eb);
                b += 16;
            }
        }
    }

    // refine each candidate to the rise of the envelope, then keep one onset per 45 ms (dsp.js:119-130)
    const auto E = [&env, envLen] (int b) noexcept -> double                      // env[b], undefined outside
    {
        return b >= 0 && b < envLen ? static_cast<double> (env[static_cast<std::size_t> (b)]) : kNaN;
    };
    const int lead = roundInt (0.001 * sr);
    std::vector<int> ons;
    ons.reserve (cand.size());
    for (const auto& [a, z] : cand)
    {
        const int b0 = a / bs, b1 = std::min (envLen - 1, ceilDiv (z, bs));
        int pk = b0;
        for (int b = b0; b <= b1; b++)
            if (E (b) > E (pk))
                pk = b;
        int b = pk;
        while (b > b0 && E (b - 1) > 0.12 * E (pk) && E (b - 1) <= E (b) * 1.02)  // dsp.js:125
            b--;
        ons.push_back (std::max (0, b * bs - lead));
    }
    std::stable_sort (ons.begin(), ons.end());                                    // dsp.js:127
    std::vector<int> out;
    for (const int s : ons)
        if (out.empty() || s - out.back() >= minGap)
            out.push_back (s);
    return out;
}

// ---------- low end (dsp.js:152-171) ----------
const std::array<double, 9>& lowFreqs()
{
    static const std::array<double, 9> f = []
    {
        std::array<double, 9> a {};
        for (int i = 0; i < 9; i++)
            a[static_cast<std::size_t> (i)] = 40.0 * jsm::pow (2.0, i / 2.0);     // dsp.js:152
        return a;
    }();
    return f;
}

std::array<double, 9> lowBands (std::span<const float> d, double sr)
{
    constexpr int N = 8192;
    const int n = std::min ({ static_cast<int> (d.size()), N, roundInt (0.12 * sr) });   // dsp.js:154
    std::vector<double> re (N, 0.0), im (N, 0.0);
    for (int i = 0; i < n; i++)
    {
        const double w = i < n / 2.0 ? 1.0 : 0.5 + 0.5 * jsm::cos (kPi * (2.0 * i / n - 1.0));   // dsp.js:156
        re[static_cast<std::size_t> (i)] = static_cast<double> (d[static_cast<std::size_t> (i)]) * w;
    }
    fft (re, im);
    const double ref = 0.85 * 0.85 / 2.0 * 0.06 * sr * N / 2.0;                   // dsp.js:158
    std::array<double, 9> out {};
    double acc = 0.0;
    int k = std::max (1, toInt (std::ceil (25.0 * N / sr)));                      // below 25 Hz is rumble
    std::size_t o = 0;
    for (const double fc : lowFreqs())
    {
        for (; k < N / 2 && k * sr / N < fc; k++)
        {
            const auto ku = static_cast<std::size_t> (k);
            acc += re[ku] * re[ku] + im[ku] * im[ku];
        }
        out[o++] = jsm::sqrt (jsMin (1.0, acc / ref));                            // dsp.js:162
    }
    return out;
}

double lowAt (const Slice& sl, double fc)
{
    const auto& b = sl.feat.low;
    const auto& lowf = lowFreqs();
    const double last = static_cast<double> (lowf.size() - 1);
    const double p = jsMax (0.0, jsMin (last, 2.0 * jsm::log2 (fc / lowf[0])));   // dsp.js:169
    if (p != p)
        return kNaN;                                                              // b[NaN] in JS
    const int i = std::min (static_cast<int> (lowf.size()) - 2, static_cast<int> (std::floor (p)));
    const auto iu = static_cast<std::size_t> (i);
    return b[iu] + (b[iu + 1] - b[iu]) * (p - i);
}

// ---------- what is new at an onset (dsp.js:177-215) ----------
std::array<double, 5> bandEnergy (std::span<const float> x, int o, int n, double sr, bool rev)
{
    constexpr int N = 4096;
    std::vector<double> re (N, 0.0), im (N, 0.0);
    n = std::min (n, N);
    const int up = std::max (1, roundInt (0.001 * sr)), h = n >> 1;               // dsp.js:181
    const long long len = static_cast<long long> (x.size());
    for (int i = 0; i < n; i++)
    {
        const int j = rev ? n - 1 - i : i;
        const long long at = static_cast<long long> (o) + i;
        double v = at >= 0 && at < len ? static_cast<double> (x[static_cast<std::size_t> (at)]) : 0.0;
        if (! (v != 0.0) || v != v)
            v = 0.0;                                                              // (x[o + i] || 0)
        const double w = j < up ? 0.5 - 0.5 * jsm::cos (kPi * j / up)
                       : j < h  ? 1.0
                                : 0.5 + 0.5 * jsm::cos (kPi * (j - h) / (n - h));  // dsp.js:184
        re[static_cast<std::size_t> (i)] = v * w;
    }
    fft (re, im);
    std::array<double, 5> b {};
    std::size_t i = 0;
    for (int k = std::max (1, toInt (std::ceil (30.0 * N / sr))); k < N / 2; k++)   // dsp.js:188
    {
        const double f = k * sr / N;
        while (i < kBand.size() && f >= kBand[i])
            i++;
        const auto ku = static_cast<std::size_t> (k);
        b[i] += re[ku] * re[ku] + im[ku] * im[ku];
    }
    return b;
}

NewBands newBands (std::span<const float> x, int s, int n, double sr)
{
    const std::array<double, 5> post = bandEnergy (x, s, n, sr, false);
    const bool hasPre = s > 0;                                                    // pre = null at the very start
    std::array<double, 5> pre {};
    if (hasPre)
    {
        const long long o = static_cast<long long> (s) - roundInt (0.002 * sr) - n;   // dsp.js:204
        pre = bandEnergy (x, static_cast<int> (std::clamp<long long> (o, std::numeric_limits<int>::min(), std::numeric_limits<int>::max())), n, sr, true);
    }
    NewBands r;
    auto& nb = r.nb;
    double all = 0.0, fresh = 0.0, lw = 0.0, lp = 0.0, ld = 0.0;
    for (std::size_t i = 0; i < post.size(); i++)
    {
        nb[i] = jsMax (0.0, post[i] - (hasPre ? kGrow * pre[i] : 0.0));           // dsp.js:207
        all += post[i];
    }
    for (std::size_t i = 0; i < static_cast<std::size_t> (kLowB); i++)
    {
        lw += post[i];
        lp += hasPre ? pre[i] : 0.0;
        ld += nb[i];
    }
    const double ln = jsMax (0.0, lw - kGrow * lp), k = ld > 0.0 ? ln / ld : 0.0;   // dsp.js:209
    for (std::size_t i = 0; i < static_cast<std::size_t> (kLowB); i++)
        nb[i] *= k;
    for (std::size_t i = 0; i < nb.size(); i++)
        fresh += nb[i];
    const bool plain = ! (fresh > 0.005 * all);                                   // dsp.js:212
    for (std::size_t i = 0; i < nb.size(); i++)
        nb[i] = plain ? (all > 0.0 ? post[i] / all : 0.0) : nb[i] / fresh;
    r.fresh = all > 0.0 ? fresh / all : 0.0;
    r.lowNew = lw > 0.0 ? ln / lw : 0.0;
    return r;
}

// ---------- features (dsp.js:218-263) ----------
Feat features (std::span<const float> d, double sr, const NewBands* nw)
{
    constexpr int N = 4096;
    const int dn = static_cast<int> (d.size());
    const int n = std::min (dn, 4096);
    std::vector<double> re (N, 0.0), im (N, 0.0);
    {
        const std::vector<double>& w = hann (n);
        for (int i = 0; i < n; i++)
            re[static_cast<std::size_t> (i)] = static_cast<double> (d[static_cast<std::size_t> (i)]) * w[static_cast<std::size_t> (i)];
    }
    fft (re, im);
    std::vector<double> P (N / 2, 0.0);
    double tot = 0.0, low = 0.0, cen = 0.0;
    for (int k = 1; k < N / 2; k++)                                               // dsp.js:225
    {
        const auto ku = static_cast<std::size_t> (k);
        const double f = k * sr / N, p = re[ku] * re[ku] + im[ku] * im[ku];
        P[ku] = p;
        tot += p;
        cen += f * p;
        if (f < 160.0)
            low += p;
    }
    double acc = 0.0;
    int roll = N / 2 - 1;
    for (int k = 1; k < N / 2; k++)                                               // dsp.js:231
    {
        acc += P[static_cast<std::size_t> (k)];
        if (acc > 0.85 * tot)
        {
            roll = k;
            break;
        }
    }
    double lg = 0.0, ar = 0.0;
    int cnt = 0;
    for (int k = std::max (1, toInt (std::floor (60.0 * N / sr))); k <= roll; k++)   // dsp.js:233
    {
        const auto ku = static_cast<std::size_t> (k);
        lg += jsm::log (P[ku] + 1e-12);
        ar += P[ku];
        cnt++;
    }
    Feat ft;
    ft.lowR = tot > 0.0 ? low / tot : 0.0;
    ft.centroid = tot > 0.0 ? cen / tot : 0.0;
    ft.flat = cnt && ar > 0.0 ? jsm::exp (lg / cnt) / (ar / cnt) : 0.0;           // dsp.js:235

    // pitch confidence: normalised autocorrelation after the attack (dsp.js:236-249)
    const int off = roundInt (0.006 * sr);
    const int L = static_cast<int> (std::clamp<long long> (static_cast<long long> (dn) - off - roundInt (sr / 60.0), -1, 2048));   // min(2048, ...)
    double conf = 0.0, f0 = 0.0;
    if (L > 600 && off >= 0 && off <= dn - L)                                     // the last two always hold for sr > 0
    {
        const int lo = toInt (std::floor (sr / 1500.0)), hi = toInt (std::ceil (sr / 60.0));
        const std::vector<double> dd (d.begin(), d.end());                        // the samples as numbers
        const double* const a = dd.data() + off;
        double e0 = 0.0;
        for (int i = 0; i < L; i++)
            e0 += a[i] * a[i];
        for (int lag = lo; lag <= hi; lag++)
        {
            // Past the end the JS reads undefined: c and r are NaN and `r > conf` is false. Skip the lag.
            if (lag < 0 || off + L - 1 + lag >= dn)
                continue;
            const double* const bp = a + lag;
            double c = 0.0, e1 = 0.0;
            for (int i = 0; i < L; i++)
            {
                const double b = bp[i];
                c += a[i] * b;
                e1 += b * b;
            }
            const double r = c / jsm::sqrt (e0 * e1 + 1e-12);                     // dsp.js:246
            if (r > conf)
            {
                conf = r;
                f0 = sr / lag;
            }
        }
    }
    ft.conf = conf;
    ft.f0 = f0;

    // the time it takes to fall 20 dB from the peak (dsp.js:250-259)
    const std::vector<float> env = blockEnv (d, roundInt (sr / 1000.0));
    const int envLen = static_cast<int> (env.size());
    const auto E = [&env] (int i) noexcept { return env[static_cast<std::size_t> (i)]; };
    int pk = 0;
    for (int i = 0, z = envLen > 30 ? envLen - 5 : envLen; i < z; i++)
        if (E (i) > E (pk))
            pk = i;
    int dec = pk;
    while (dec < envLen && static_cast<double> (E (dec)) > static_cast<double> (E (pk)) * 0.1)
        dec++;
    int rise = 0;
    while (rise < pk && static_cast<double> (E (rise)) < 0.5 * static_cast<double> (E (pk)))
        rise++;

    const NewBands own = nw ? *nw : newBands (d, 0, std::min (dn, roundInt (0.06 * sr)), sr);   // dsp.js:260
    ft.attack = pk;
    ft.rise = rise;
    ft.decay = dec - pk;
    ft.dur = dn / sr * 1000.0;
    ft.low = lowBands (d, sr);
    ft.nb = own.nb;
    ft.fresh = own.fresh;
    ft.lowNew = own.lowNew;
    return ft;
}

// ---------- classify (dsp.js:274-282) ----------
int classify (const Feat& f)
{
    const double sub = f.nb[0], body = f.nb[1], high = f.nb[3], air = f.nb[4], hi = high + air;
    // `(a / b) ** 2`: the square, exactly as V8 computes x ** 2.
    const double q = f.low[6] > 0.0 ? f.low[3] / f.low[6] : 0.0;
    const bool settles = f.low[6] > 0.0 && q * q >= 0.4;
    if (sub + body >= 0.4 && hi < 0.3 && (sub >= 0.25 * body || settles))
        return 0;                                                                 // tups
    if (f.conf > 0.85 && f.flat < 0.08 && f.dur > 100.0 && f.decay >= 100.0 && f.fresh >= 0.5)
        return 3;                                                                 // tones
    if (hi + 0.3 * air >= 0.65)
        return 2;                                                                 // percs
    if (f.conf < 0.7 && (f.rise >= 12.0 || (f.fresh >= 0.5 && (f.decay > 300.0 || (f.flat > 0.25 && f.decay > 200.0)))))
        return 4;                                                                 // texture
    return 1;                                                                     // taps
}

// ---------- analyze (dsp.js:284-319) ----------
std::vector<Slice> analyze (std::span<const float> x, double sr, double sens)
{
    if (! validRate (sr))
        return {};
    const std::vector<int> ons = detectOnsets (x, sr, sens);
    const int len = static_cast<int> (x.size());
    const int ms = roundInt (sr / 1000.0);
    const std::vector<float> whole = blockEnv (x, 5 * ms);
    const double nf = percentile (std::span<const float> (whole), 0.2);           // dsp.js:286
    std::vector<Slice> slices;
    const int count = static_cast<int> (ons.size());
    for (int i = 0; i < count; i++)
    {
        const int s = ons[static_cast<std::size_t> (i)];
        const int next = i + 1 < count ? ons[static_cast<std::size_t> (i + 1)] - ms : len;
        int e = std::min ({ next, s + roundInt (1.6 * sr), len });                // dsp.js:290
        if (e - s < 15 * ms)
            continue;
        const std::vector<float> env = blockEnv (x.subspan (static_cast<std::size_t> (s), static_cast<std::size_t> (e - s)), ms);
        const int envLen = static_cast<int> (env.size());
        double pk = 0.0;
        for (int b = 0; b < envLen; b++)
            if (static_cast<double> (env[static_cast<std::size_t> (b)]) > pk)
                pk = static_cast<double> (env[static_cast<std::size_t> (b)]);
        if (pk < 0.02)
            continue;
        int last = envLen - 1;
        const double tail = jsMax (pk * 0.01, nf * 2.5);                          // dsp.js:297
        while (last > 15 && static_cast<double> (env[static_cast<std::size_t> (last)]) < tail)
            last--;
        e = std::min (e, s + (last + 1) * ms);

        Slice sl;
        std::vector<float>& d = sl.data;
        d.assign (x.begin() + s, x.begin() + e);
        const int dn = static_cast<int> (d.size());
        const int fi = std::max (1, roundInt (0.0003 * sr)), fo = std::min (roundInt (0.004 * sr), dn >> 2);   // dsp.js:301
        for (int k = 0; k < fi && k < dn; k++)
            d[static_cast<std::size_t> (k)] = f32 (static_cast<double> (d[static_cast<std::size_t> (k)]) * (static_cast<double> (k) / fi));
        for (int k = 0; k < fo; k++)
        {
            float& v = d[static_cast<std::size_t> (dn - 1 - k)];
            v = f32 (static_cast<double> (v) * (static_cast<double> (k) / fo));
        }
        double p = 0.0;
        for (int k = 0; k < dn; k++)
            p = jsMax (p, std::fabs (static_cast<double> (d[static_cast<std::size_t> (k)])));
        const double g = 0.85 / p;                                                // dsp.js:306
        for (int k = 0; k < dn; k++)
            d[static_cast<std::size_t> (k)] = f32 (static_cast<double> (d[static_cast<std::size_t> (k)]) * g);
        sl.rev.assign (d.rbegin(), d.rend());

        // what is new at the onset is read in the recording: up to 60 ms, never into the next hit
        const int lim = next;                                                     // dsp.js:311
        const NewBands nw = newBands (x, s, std::max (20 * ms, std::min (60 * ms, lim - s)), sr);
        sl.feat = features (d, sr, &nw);
        double pre = 0.0;
        for (int k = std::max (0, s - 20 * ms); k < s; k++)
            pre = jsMax (pre, std::fabs (static_cast<double> (x[static_cast<std::size_t> (k)])));
        sl.id = static_cast<int> (slices.size());
        sl.start = s;
        sl.end = e;
        sl.autoLane = classify (sl.feat);
        sl.strength = pk;
        sl.pre = pre / pk;
        slices.push_back (std::move (sl));
    }
    return slices;
}

} // namespace tt
