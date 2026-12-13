#include "core/demo.h"

#include <array>
#include <cmath>

#include "core/jsmath.h"
#include "core/rng.h"

namespace tt
{

namespace
{
    constexpr double kPi = 3.14159265358979323846;  // Math.PI
}

// dsp.js:963-971
Biquad biquad (BiquadType type, double f, double q, double sr)
{
    const double w = 2 * kPi * f / sr, c = jsm::cos (w), al = jsm::sin (w) / (2 * q);
    double b0, b1, b2;
    if (type == BiquadType::bp)
    {
        b0 = al;
        b1 = 0;
        b2 = -al;
    }
    else if (type == BiquadType::hp)
    {
        b0 = (1 + c) / 2;
        b1 = -(1 + c);
        b2 = (1 + c) / 2;
    }
    else
    {
        b0 = (1 - c) / 2;
        b1 = 1 - c;
        b2 = (1 - c) / 2;
    }
    const double a0 = 1 + al;
    Biquad f2;
    f2.b0 = b0 / a0;
    f2.b1 = b1 / a0;
    f2.b2 = b2 / a0;
    f2.a1 = -2 * c / a0;
    f2.a2 = (1 - al) / a0;
    return f2;
}

// dsp.js:972-976
double bq (Biquad& f, double v)
{
    const double y = f.b0 * v + f.b1 * f.x1 + f.b2 * f.x2 - f.a1 * f.y1 - f.a2 * f.y2;
    f.x2 = f.x1;
    f.x1 = v;
    f.y2 = f.y1;
    f.y1 = y;
    return y;
}

// dsp.js:1045-1051
void normalize (std::span<float> x)
{
    double p = 0;
    for (const float v : x)
        p = jsMax (p, std::fabs (static_cast<double> (v)));
    if (p > 0)
        for (float& v : x)
            v = f32 (static_cast<double> (v) / p);
}

// dsp.js:983-1043
DemoSource demoSource (std::string_view name, double sr)
{
    DemoSource res;
    uint32_t seed = 0;
    std::array<double, kLanes> w {};
    if (name == "kitchen")
    {
        seed = 6;
        w = { .24, .22, .3, .14, .1 };
    }
    else if (name == "junk drawer")
    {
        seed = 23;
        w = { .16, .2, .36, .2, .08 };
    }
    else
        return res;

    Rng r (seed);
    const double dur = 8;
    const long long N = static_cast<long long> (jsRound (dur * sr));
    res.x.assign (static_cast<std::size_t> (N), 0.0f);
    std::vector<float>& x = res.x;
    const auto add = [&x] (long long k, double v) { x[static_cast<std::size_t> (k)] = f32 (static_cast<double> (x[static_cast<std::size_t> (k)]) + v); };

    Biquad roomF = biquad (BiquadType::lp, 900, 0.7, sr);
    for (long long i = 0; i < N; i++)
        x[static_cast<std::size_t> (i)] = f32 (bq (roomF, r() * 2 - 1) * 0.004);

    const double notes[6] { 523.25, 587.33, 659.25, 783.99, 880, 440 };

    const auto tups = [&] (long long o)
    {
        const double f0 = 42 + r() * 22;
        const double dk = 0.11 + r() * 0.12;
        const long long L = static_cast<long long> (jsRound (0.4 * sr));
        double ph = 0;
        for (long long i = 0; i < L && o + i < N; i++)
        {
            const double t = static_cast<double> (i) / sr, f = f0 + f0 * 3.2 * jsm::exp (-t / 0.03);
            ph += 2 * kPi * f / sr;
            const double a = jsm::sin (ph) * jsm::exp (-t / dk) * (0.8 + r() * 0.02);
            const double b = static_cast<double> (i) < sr * 0.002 ? (r() * 2 - 1) * 0.25 : 0.0;
            add (o + i, a + b);
        }
    };
    const auto taps = [&] (long long o)
    {
        Biquad bp = biquad (BiquadType::bp, 1100 + r() * 1700, 0.9, sr);
        const double dk = 0.04 + r() * 0.05;
        const double fb = 170 + r() * 70;
        const long long L = static_cast<long long> (jsRound (0.3 * sr));
        for (long long i = 0; i < L && o + i < N; i++)
        {
            const double t = static_cast<double> (i) / sr;
            const double a = bq (bp, r() * 2 - 1) * 1.6 * jsm::exp (-t / dk);
            add (o + i, a + jsm::sin (2 * kPi * fb * t) * 0.45 * jsm::exp (-t / 0.025));
        }
    };
    const auto percs = [&] (long long o)
    {
        Biquad hp = biquad (BiquadType::hp, 6000 + r() * 2000, 0.7, sr);
        const double dk = 0.008 + r() * 0.012;
        const long long L = static_cast<long long> (jsRound (0.09 * sr));
        double ps[3];
        ps[0] = 3700 + r() * 400;
        ps[1] = 5200 + r() * 600;
        ps[2] = 7900 + r() * 900;
        for (long long i = 0; i < L && o + i < N; i++)
        {
            const double t = static_cast<double> (i) / sr;
            double m = 0;
            for (const double p : ps)
                m += jsm::sin (2 * kPi * p * t);
            const double a = bq (hp, r() * 2 - 1) * 0.9 * jsm::exp (-t / dk);
            add (o + i, a + m * 0.08 * jsm::exp (-t / 0.02));
        }
    };
    const auto tones = [&] (long long o)
    {
        const double f = notes[static_cast<int> (std::floor (r() * 6))];
        const double dk = 0.25 + r() * 0.2;
        const long long L = static_cast<long long> (jsRound (1.0 * sr));
        for (long long i = 0; i < L && o + i < N; i++)
        {
            const double t = static_cast<double> (i) / sr, a = jsMin (1.0, t / 0.003) * jsm::exp (-t / dk);
            add (o + i, (jsm::sin (2 * kPi * f * t) + 0.25 * jsm::sin (4 * kPi * f * t) + 0.08 * jsm::sin (6 * kPi * f * t)) * 0.55 * a);
        }
    };
    const auto texture = [&] (long long o)
    {
        const long long L = static_cast<long long> (jsRound ((0.55 + r() * 0.3) * sr));
        Biquad lp = biquad (BiquadType::lp, 400, 0.8, sr);
        for (long long i = 0; i < L && o + i < N; i++)
        {
            const double t = static_cast<double> (i) / sr;
            if (i % 64 == 0)
            {
                const Biquad c = lp;
                lp = biquad (BiquadType::lp, 400 + 3200 * (static_cast<double> (i) / static_cast<double> (L)), 0.8, sr);
                lp.x1 = c.x1;
                lp.x2 = c.x2;
                lp.y1 = c.y1;
                lp.y2 = c.y2;
            }
            const double a = bq (lp, r() * 2 - 1) * 1.2 * (1 - jsm::exp (-t / 0.03));
            add (o + i, a * jsm::exp (-t / 0.28));
        }
    };

    double t = 0.15;
    while (t < dur - 1.0)
    {
        double u = r();
        int type = 1;  // 'taps'
        for (int k = 0; k < kLanes; k++)
        {
            if (u < w[static_cast<std::size_t> (k)])
            {
                type = k;
                break;
            }
            u -= w[static_cast<std::size_t> (k)];
        }
        const long long o = static_cast<long long> (jsRound (t * sr));
        switch (type)
        {
            case 0: tups (o); break;
            case 1: taps (o); break;
            case 2: percs (o); break;
            case 3: tones (o); break;
            default: texture (o); break;
        }
        res.truth.push_back ({ t, type });
        const double gap = 0.17 + r() * 0.32;
        t += gap + (type == 3 || type == 4 ? 0.45 : 0.0);
    }
    normalize (x);
    return res;
}

}  // namespace tt
