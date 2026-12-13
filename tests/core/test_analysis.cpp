// Unit tests of the analysis port (src/core/analysis). The numbers against the prototype are in
// tests/golden/test_golden_analysis.cpp; here: the shape of the results and the rules that must not drift.
#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/analysis/analysis.h"
#include "core/jsmath.h"
#include "core/rng.h"

namespace
{
    constexpr double kPi = 3.141592653589793;
    constexpr double kSr = 48000.0;

    // A decaying sine: a kick when f is low.
    void addTone (std::vector<float>& x, int at, double f, double amp, double decayMs, double lenMs)
    {
        const int n = static_cast<int> (lenMs * kSr / 1000.0);
        for (int i = 0; i < n && at + i < static_cast<int> (x.size()); i++)
        {
            const double t = i / kSr;
            x[static_cast<std::size_t> (at + i)] += static_cast<float> (amp * std::sin (2.0 * kPi * f * t) * std::exp (-t * 1000.0 / decayMs));
        }
    }

    // A decaying burst of white noise: a hat.
    void addNoise (std::vector<float>& x, int at, double amp, double decayMs, double lenMs, tt::Rng& r)
    {
        const int n = static_cast<int> (lenMs * kSr / 1000.0);
        for (int i = 0; i < n && at + i < static_cast<int> (x.size()); i++)
        {
            const double t = i / kSr;
            x[static_cast<std::size_t> (at + i)] += static_cast<float> (amp * (2.0 * r() - 1.0) * std::exp (-t * 1000.0 / decayMs));
        }
    }

    tt::Feat tapsFeat()
    {
        tt::Feat f;
        f.nb = { 0.05, 0.05, 0.8, 0.05, 0.05 };
        f.low = { 0.1, 0.1, 0.1, 0.1, 0.2, 0.2, 0.4, 0.4, 0.4 };
        f.conf = 0.75;
        f.flat = 0.2;
        f.dur = 150;
        f.decay = 60;
        f.rise = 1;
        f.fresh = 1;
        return f;
    }
} // namespace

TEST_CASE("jsmath: jsMax and jsMin follow Math.max and Math.min", "[jsmath][analysis]")
{
    const double nan = std::numeric_limits<double>::quiet_NaN();
    CHECK (tt::jsMax (1.0, 2.0) == 2.0);
    CHECK (tt::jsMin (1.0, 2.0) == 1.0);
    CHECK (std::isnan (tt::jsMax (nan, 1.0)));
    CHECK (std::isnan (tt::jsMax (1.0, nan)));
    CHECK (std::isnan (tt::jsMin (nan, 1.0)));
    CHECK_FALSE (std::signbit (tt::jsMax (-0.0, 0.0)));
    CHECK_FALSE (std::signbit (tt::jsMax (0.0, -0.0)));
    CHECK (std::signbit (tt::jsMin (-0.0, 0.0)));
    CHECK (std::signbit (tt::jsMin (0.0, -0.0)));
    CHECK (tt::jsMin (std::numeric_limits<double>::infinity(), -3.0) == -3.0);

    const double v[2] { 3.0, -4.0 };
    CHECK (tt::jsm::hypot (3.0, -4.0) == tt::jsm::hypot (std::span<const double> (v)));
    CHECK (tt::jsm::hypot (3.0, -4.0) == 5.0);
    CHECK (tt::jsm::hypot (0.0, 0.0) == 0.0);
}

TEST_CASE("analysis: fft of an impulse is flat, of a sine a single bin", "[analysis]")
{
    constexpr int N = 64;
    std::vector<double> re (N, 0.0), im (N, 0.0);
    re[0] = 1.0;
    tt::fft (re, im);
    for (int k = 0; k < N; k++)
    {
        CHECK (re[static_cast<std::size_t> (k)] == 1.0);
        CHECK (im[static_cast<std::size_t> (k)] == 0.0);
    }

    for (int i = 0; i < N; i++)
    {
        re[static_cast<std::size_t> (i)] = std::cos (2.0 * kPi * 5.0 * i / N);
        im[static_cast<std::size_t> (i)] = 0.0;
    }
    tt::fft (re, im);
    for (int k = 0; k < N; k++)
    {
        const double mag = std::hypot (re[static_cast<std::size_t> (k)], im[static_cast<std::size_t> (k)]);
        if (k == 5 || k == N - 5)
            CHECK (std::fabs (mag - N / 2.0) < 1e-9);
        else
            CHECK (mag < 1e-9);
    }
}

TEST_CASE("analysis: hann window and its per-thread cache", "[analysis]")
{
    const std::vector<double> a = tt::hann (9);
    REQUIRE (a.size() == 9);
    CHECK (a[0] == 0.0);
    CHECK (std::fabs (a[4] - 1.0) < 1e-15);
    for (std::size_t i = 0; i < 9; i++)
        CHECK (std::fabs (a[i] - a[8 - i]) < 1e-15);
    CHECK (tt::hann (9) == a);                 // the cached window
    CHECK (tt::hann (16).size() == 16);        // another n replaces it
    CHECK (tt::hann (9) == a);                 // and the same n gives the same numbers again
    CHECK (tt::hann (0).empty());
}

TEST_CASE("analysis: percentile picks an element of the sorted values", "[analysis]")
{
    const std::vector<float> v { 3.0f, 1.0f, 2.0f, 5.0f, 4.0f };
    const std::span<const float> s (v);
    CHECK (tt::percentile (s, 0.0) == 1.0);
    CHECK (tt::percentile (s, 0.2) == 2.0);    // floor(0.2 * 5) = 1
    CHECK (tt::percentile (s, 0.5) == 3.0);
    CHECK (tt::percentile (s, 0.99) == 5.0);
    CHECK (tt::percentile (s, 1.0) == 5.0);    // clamped to the last one
    CHECK (tt::percentile (std::span<const float>(), 0.2) == -120.0);
    CHECK (tt::percentile (std::span<const double>(), 0.2) == -120.0);
    const std::vector<double> dv { -3.5, 7.25 };
    CHECK (tt::percentile (std::span<const double> (dv), 0.5) == 7.25);
}

TEST_CASE("analysis: blockEnv is the peak of each block, the last block may be short", "[analysis]")
{
    const std::vector<float> x { 0.1f, -0.5f, 0.2f, 0.3f, -0.25f, 0.0f, -0.9f };
    const std::vector<float> e = tt::blockEnv (x, 3);
    REQUIRE (e.size() == 3);                   // ceil(7 / 3)
    CHECK (e[0] == 0.5f);
    CHECK (e[1] == 0.3f);
    CHECK (e[2] == 0.9f);
    CHECK (tt::blockEnv (std::span<const float>(), 3).empty());
    CHECK (tt::blockEnv (x, 7).size() == 1);
}

TEST_CASE("analysis: no onsets in silence or in a signal shorter than one frame", "[analysis]")
{
    const std::vector<float> silence (48000, 0.0f);
    CHECK (tt::detectOnsets (silence, kSr, 0.55).empty());
    CHECK (tt::analyze (silence, kSr, 0.55).empty());
    const std::vector<float> tiny (500, 0.5f);
    CHECK (tt::detectOnsets (tiny, kSr, 0.55).empty());
    CHECK (tt::analyze (tiny, kSr, 0.55).empty());
    CHECK (tt::detectOnsets (std::span<const float>(), kSr, 0.55).empty());
    CHECK (tt::analyze (std::span<const float>(), kSr, 0.55).empty());

    // a sample rate that is not one gives nothing instead of reading outside the signal
    std::vector<float> click (48000, 0.0f);
    tt::Rng r (5);
    addNoise (click, 12000, 0.8, 30.0, 200.0, r);
    REQUIRE (tt::analyze (click, kSr, 0.55).size() == 1);
    for (const double bad : { 0.0, -48000.0, std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity() })
    {
        CHECK (tt::detectOnsets (click, bad, 0.55).empty());
        CHECK (tt::analyze (click, bad, 0.55).empty());
        (void) tt::features (click, bad);                                         // must not crash (ASan)
        (void) tt::lowBands (click, bad);
        (void) tt::newBands (click, 100, 2880, bad);
    }
}

TEST_CASE("analysis: onsets are found at the hits, ascending and 45 ms apart", "[analysis]")
{
    std::vector<float> x (static_cast<std::size_t> (2 * kSr), 0.0f);
    tt::Rng r (7);
    const int at[4] { 9600, 28800, 48000, 72000 };
    for (const int a : at)
        addNoise (x, a, 0.8, 30.0, 200.0, r);

    const std::vector<int> ons = tt::detectOnsets (x, kSr, 0.55);
    REQUIRE (ons.size() == 4);
    for (std::size_t i = 0; i < 4; i++)
    {
        // the onset is put 1 ms before the rise of the envelope, which for noise is within a few ms of the hit
        CHECK (ons[i] <= at[i] + 240);
        CHECK (ons[i] >= at[i] - 240);
        if (i > 0)
            CHECK (ons[i] - ons[i - 1] >= 2160);
    }
}

TEST_CASE("analysis: slices are normalised, faded and mirrored", "[analysis]")
{
    std::vector<float> x (static_cast<std::size_t> (2 * kSr), 0.0f);
    tt::Rng r (11);
    addTone (x, 9600, 55.0, 0.9, 120.0, 400.0);      // a kick
    addNoise (x, 48000, 0.5, 25.0, 150.0, r);        // a hat

    const std::vector<tt::Slice> slices = tt::analyze (x, kSr, 0.55);
    REQUIRE (slices.size() == 2);
    for (std::size_t i = 0; i < slices.size(); i++)
    {
        const tt::Slice& s = slices[i];
        CHECK (s.id == static_cast<int> (i));
        CHECK (s.start < s.end);
        REQUIRE (s.data.size() == static_cast<std::size_t> (s.end - s.start));
        REQUIRE (s.rev.size() == s.data.size());
        CHECK (std::equal (s.data.rbegin(), s.data.rend(), s.rev.begin()));
        float peak = 0.0f;
        for (const float v : s.data)
            peak = std::max (peak, std::fabs (v));
        CHECK (peak == 0.85f);
        CHECK (s.data.front() == 0.0f);              // fade in starts at k / fi = 0
        CHECK (s.data.back() == 0.0f);               // fade out ends at 0
        CHECK (s.cls == -1);
        CHECK_FALSE (s.off);
        CHECK_FALSE (s.fav);
        CHECK (s.strength >= 0.02);
        CHECK (s.feat.dur == static_cast<double> (s.data.size()) / kSr * 1000.0);
    }
    CHECK (slices[0].autoLane == 0);                 // tups
    CHECK (slices[1].autoLane == 2);                 // percs
    CHECK (slices[0].feat.nb[0] > 0.9);              // the kick is in the sub band
    CHECK (slices[0].feat.fresh > 0.9);              // a hit out of silence
}

TEST_CASE("analysis: a kick and a hat on one onset stay one slice", "[analysis]")
{
    std::vector<float> x (static_cast<std::size_t> (2 * kSr), 0.0f);
    tt::Rng r (3);
    addTone (x, 24000, 55.0, 0.8, 120.0, 400.0);
    addNoise (x, 24000, 0.25, 20.0, 120.0, r);

    const std::vector<int> ons = tt::detectOnsets (x, kSr, 0.55);
    const std::vector<tt::Slice> slices = tt::analyze (x, kSr, 0.55);
    REQUIRE (ons.size() == 1);
    REQUIRE (slices.size() == 1);                    // no layer split
    CHECK (slices[0].start == ons[0]);
    CHECK (slices[0].start <= 24000 + 240);
    CHECK (slices[0].start >= 24000 - 240);
    CHECK (slices[0].end > 24000 + 2400);
}

TEST_CASE("analysis: classify applies its rules in the order tups, tones, percs, texture, taps", "[analysis]")
{
    CHECK (tt::classify (tapsFeat()) == 1);          // taps: nothing else fits

    tt::Feat f = tapsFeat();
    f.nb = { 0.5, 0.1, 0.2, 0.1, 0.1 };
    CHECK (tt::classify (f) == 0);                   // tups: the lows carry it and the sub is there
    f.nb = { 0.05, 0.45, 0.3, 0.1, 0.1 };            // a low body without sub...
    f.low = { 0.1, 0.1, 0.1, 0.1, 0.2, 0.2, 0.4, 0.4, 0.4 };
    CHECK (tt::classify (f) == 1);                   // ...is a snare's drum (low[3] / low[6] squared < 0.4)
    f.low[3] = 0.3;
    CHECK (tt::classify (f) == 0);                   // ...unless the low end settles under 113 Hz
    f.nb = { 0.5, 0.1, 0.05, 0.15, 0.2 };
    CHECK (tt::classify (f) != 0);                   // 30% or more above 2.5 kHz is not a kick

    f = tapsFeat();
    f.conf = 0.9;
    f.flat = 0.05;
    f.dur = 300;
    f.decay = 150;
    CHECK (tt::classify (f) == 3);                   // tones
    f.fresh = 0.4;
    CHECK (tt::classify (f) == 1);                   // a tone that is not new sound is not a tone
    f.fresh = 1;
    f.nb = { 0.5, 0.1, 0.2, 0.1, 0.1 };
    CHECK (tt::classify (f) == 0);                   // tups goes before tones

    f = tapsFeat();
    f.nb = { 0.0, 0.0, 0.3, 0.3, 0.4 };              // 0.7 + 0.3 * 0.4 >= 0.65
    CHECK (tt::classify (f) == 2);                   // percs
    f.conf = 0.9;
    f.flat = 0.05;
    f.dur = 300;
    f.decay = 150;
    CHECK (tt::classify (f) == 3);                   // tones goes before percs

    f = tapsFeat();
    f.conf = 0.3;
    f.rise = 12;
    CHECK (tt::classify (f) == 4);                   // texture: a slow rise
    f.rise = 1;
    f.decay = 301;
    CHECK (tt::classify (f) == 4);                   // texture: a long tail
    f.decay = 250;
    f.flat = 0.3;
    CHECK (tt::classify (f) == 4);                   // texture: a noisy tail over 200 ms
    f.fresh = 0.4;
    CHECK (tt::classify (f) == 1);                   // only when the hit is mostly new sound
    f.fresh = 1;
    f.nb = { 0.0, 0.0, 0.3, 0.3, 0.4 };
    CHECK (tt::classify (f) == 2);                   // percs goes before texture
}

TEST_CASE("analysis: lowAt reads lowBands between the half octaves", "[analysis]")
{
    tt::Slice sl;
    sl.feat.low = { 0.0, 1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0, 8.0 };
    CHECK (tt::lowFreqs()[0] == 40.0);
    CHECK (tt::lowFreqs()[2] == 80.0);
    CHECK (tt::lowFreqs()[8] == 640.0);
    CHECK (tt::lowAt (sl, 40.0) == 0.0);
    CHECK (tt::lowAt (sl, 80.0) == 2.0);
    CHECK (tt::lowAt (sl, 160.0) == 4.0);
    CHECK (tt::lowAt (sl, 640.0) == 8.0);
    CHECK (tt::lowAt (sl, 10.0) == 0.0);             // clamped below
    CHECK (tt::lowAt (sl, 5000.0) == 8.0);           // clamped above
    CHECK (std::fabs (tt::lowAt (sl, 40.0 * std::pow (2.0, 0.25)) - 0.5) < 1e-12);
}

TEST_CASE("analysis: bandEnergy counts samples outside the signal as silence", "[analysis]")
{
    std::vector<float> x (4800, 0.0f);
    addTone (x, 0, 1000.0, 0.5, 1000.0, 100.0);
    const auto inside = tt::bandEnergy (x, 0, 2880, kSr, false);
    CHECK (inside[2] > 0.0);                         // 1 kHz is in the mid band (220-2500)
    CHECK (inside[2] > 100.0 * (inside[0] + inside[1] + inside[3] + inside[4]));
    const auto before = tt::bandEnergy (x, -5000, 2880, kSr, true);
    const auto after = tt::bandEnergy (x, 4800, 2880, kSr, false);
    for (std::size_t i = 0; i < 5; i++)
    {
        CHECK (before[i] == 0.0);
        CHECK (after[i] == 0.0);
    }
    // at sample 0 there is no window before the onset: everything is new
    const tt::NewBands nw = tt::newBands (x, 0, 2880, kSr);
    CHECK (std::fabs (nw.fresh - 1.0) < 1e-12);
    CHECK (std::fabs (nw.nb[0] + nw.nb[1] + nw.nb[2] + nw.nb[3] + nw.nb[4] - 1.0) < 1e-12);
    // silence: no shares at all
    const std::vector<float> silence (4800, 0.0f);
    const tt::NewBands none = tt::newBands (silence, 100, 2880, kSr);
    CHECK (none.fresh == 0.0);
    CHECK (none.lowNew == 0.0);
    CHECK (none.nb[2] == 0.0);
}
