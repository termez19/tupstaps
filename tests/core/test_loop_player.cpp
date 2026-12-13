#include <atomic>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <memory>
#include <new>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/rt/loop_player.h"

#if defined(__SANITIZE_ADDRESS__)
#define TT_TEST_ASAN 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define TT_TEST_ASAN 1
#endif
#endif

// ---- allocation counter ------------------------------------------------------------------------------------------
// The whole test program allocates through these two (the array, sized and nothrow forms of the library call
// them). They count only while the calling thread has armed the counter. Not under the address sanitizer, which
// has its own operator new: there the test of allocations is not compiled.
#if ! defined(TT_TEST_ASAN)
namespace
{
thread_local bool ttCountAllocs = false;
std::atomic<long> ttAllocs { 0 };
}   // namespace

void* operator new (std::size_t size)
{
    if (ttCountAllocs)
        ttAllocs.fetch_add (1, std::memory_order_relaxed);
    if (void* p = std::malloc (size != 0 ? size : 1))
        return p;
    throw std::bad_alloc();
}

void operator delete (void* p) noexcept
{
    if (ttCountAllocs)
        ttAllocs.fetch_add (1, std::memory_order_relaxed);
    std::free (p);
}
#endif

namespace
{

using tt::LoopBuffer;
using tt::LoopPlayer;
using tt::Transport;

constexpr double kSr = 48000.0;
constexpr double kPi = 3.14159265358979323846;

// The length the engine renders: max (1, round (dur * sr)) (core/render.h).
int loopLen (int bars, double bpm, double sr = kSr)
{
    return std::max (1, static_cast<int> (std::floor (bars * 4.0 * 60.0 / bpm * sr + 0.5)));
}

std::shared_ptr<const LoopBuffer> makeLoop (int n, int bars, double bpm, uint64_t gen,
                                            const std::function<float (int, int)>& value)
{
    auto loop = std::make_shared<LoopBuffer>();
    loop->mono.resize (static_cast<size_t> (n));
    for (int i = 0; i < n; ++i)
        loop->mono[static_cast<size_t> (i)] = value (i, n);
    loop->bars = bars;
    loop->bpm = bpm;
    loop->generation = gen;
    return loop;
}

float indexValue (int i, int) { return static_cast<float> (i); }                               // the sample is its index
float rampValue (int i, int n) { return static_cast<float> (static_cast<double> (i) / n); }    // the sample is its phase
float oneValue (int, int) { return 1.0f; }

std::function<float (int, int)> sine (double amp, int cycles)
{
    return [amp, cycles] (int i, int n) { return static_cast<float> (amp * std::sin (2.0 * kPi * cycles * i / n)); };
}

double wrapDiff (double d, double period)
{
    return d - period * std::floor (d / period + 0.5);
}

// A host that plays: counts the samples and gives every block its ppq.
struct Rig
{
    LoopPlayer player;
    static constexpr int kMaxBlock = 16384;
    std::vector<float> left = std::vector<float> (kMaxBlock);
    std::vector<float> right = std::vector<float> (kMaxBlock);
    double sr = kSr;
    double bpm = 120.0;
    double ppqBase = 0.0;      // ppq at sample baseDone
    int64_t baseDone = 0;
    int64_t done = 0;
    float prev = 0.0f;         // the last sample of the block before
    double maxJump = 0.0;      // the largest step between two neighbouring samples so far

    explicit Rig (double rate = kSr) : sr (rate) { player.prepare (rate); }

    double ppqAt (int64_t sample) const { return ppqBase + static_cast<double> (sample - baseDone) * bpm / (60.0 * sr); }
    void setBpm (double b) { ppqBase = ppqAt (done); baseDone = done; bpm = b; }
    void jumpTo (double ppq) { ppqBase = ppq; baseDone = done; }

    void track (int n)
    {
        for (int i = 0; i < n; ++i)
        {
            maxJump = std::max (maxJump, static_cast<double> (std::fabs (left[static_cast<size_t> (i)] - prev)));
            prev = left[static_cast<size_t> (i)];
        }
        done += n;
    }

    void host (int n)
    {
        REQUIRE (n <= kMaxBlock);
        const Transport t { true, true, ppqAt (done), bpm };
        player.process (left.data(), right.data(), n, t);
        track (n);
    }

    // The host is stopped (hasHost) or there is none.
    void idle (int n, bool hasHost = false)
    {
        REQUIRE (n <= kMaxBlock);
        const Transport t { hasHost, false, 0.0, bpm };
        player.process (left.data(), right.data(), n, t);
        track (n);
    }

    // Phase 0..1 of the loop of the given number of bars at an output sample.
    double fracAt (int64_t sample, int bars) const
    {
        const double q = 4.0 * bars;
        double p = std::fmod (ppqAt (sample), q);
        if (p < 0.0)
            p += q;
        return p / q;
    }
};

bool allZero (const std::vector<float>& x, int n)
{
    for (int i = 0; i < n; ++i)
        if (x[static_cast<size_t> (i)] != 0.0f)
            return false;
    return true;
}

}   // namespace

TEST_CASE ("loop_player: ten minutes on the host, a copy of the buffer, no drift", "[loop_player]")
{
    // 120: the loop is a whole number of samples. 123.4: the buffer is 0.11 sample longer than the cycle of the
    // host. 121.9: 0.38 sample shorter.
    for (const double bpm : { 120.0, 123.4, 121.9 })
    {
        const int bars = 2;
        const int n = loopLen (bars, bpm);
        const double cycle = bars * 4.0 * 60.0 / bpm * kSr;

        Rig rig;
        rig.bpm = bpm;
        rig.ppqBase = 3.123456;
        rig.player.setLoop (makeLoop (n, bars, bpm, 1, indexValue));

        const int sizes[] = { 64, 480, 1024, 7 };
        const int64_t total = static_cast<int64_t> (600 * kSr);
        const int64_t skip = 1024;   // the fade in of the start
        double maxErr = 0.0;
        long notCopies = 0, badSteps = 0, slips = 0, wraps = 0, rightDiffers = 0;
        double last = -1.0;
        int k = 0;

        while (rig.done < total)
        {
            const int size = sizes[k++ % 4];
            const int64_t at = rig.done;
            rig.host (size);
            for (int i = 0; i < size; ++i)
            {
                if (rig.left[static_cast<size_t> (i)] != rig.right[static_cast<size_t> (i)])
                    ++rightDiffers;
                if (at + i < skip)
                    continue;

                const double v = rig.left[static_cast<size_t> (i)];
                if (v != std::floor (v) || v < 0.0 || v >= n)
                    ++notCopies;

                const double c = rig.fracAt (at + i, bars) * cycle;
                maxErr = std::max (maxErr, std::fabs (wrapDiff (v - c, cycle)));

                if (last >= 0.0 && v != last + 1.0)
                {
                    if (v == 0.0 && last == n - 1)
                        ++wraps;
                    else if ((v == 0.0 && last == n - 2) || (v == last && last == n - 1))
                        ++slips;   // the last sample dropped, or held once more
                    else
                        ++badSteps;
                }
                last = v;
            }
        }

        INFO ("bpm " << bpm << ", N " << n << ", cycle " << cycle << ", slips " << slips << ", max error " << maxErr);
        CHECK (rightDiffers == 0);
        CHECK (notCopies == 0);
        CHECK (badSteps == 0);
        CHECK (maxErr <= 1.0);
        CHECK (wraps + slips >= 140);
        if (cycle == n)
        {
            CHECK (slips == 0);
        }
        else
        {
            CHECK (slips >= 5);
        }

        CHECK (rig.player.isPlaying());
        CHECK_FALSE (rig.player.stretched());
        CHECK (rig.player.generation() == 1);
        CHECK (std::fabs (wrapDiff (rig.player.phase() - rig.fracAt (rig.done, bars), 1.0)) < 1e-4);
    }
}

TEST_CASE ("loop_player: a jump by a whole loop is no jump", "[loop_player]")
{
    const int n = loopLen (2, 120.0);
    Rig rig;
    rig.player.setLoop (makeLoop (n, 2, 120.0, 1, indexValue));

    rig.host (480);
    CHECK (rig.left[0] == 0.0f);        // the start of the loop: no fade in
    CHECK (rig.left[479] == 479.0f);

    rig.jumpTo (rig.ppqAt (rig.done) + 8.0 * 3);
    rig.host (480);
    for (int i = 0; i < 480; ++i)
        REQUIRE (rig.left[static_cast<size_t> (i)] == static_cast<float> (480 + i));
}

TEST_CASE ("loop_player: 1 ms off is left alone, 3 ms off is a crossfade", "[loop_player]")
{
    const int n = loopLen (2, 120.0);
    const auto notCopies = [] (const Rig& rig, int count)
    {
        int bad = 0;
        for (int i = 0; i < count; ++i)
            if (rig.left[static_cast<size_t> (i)] != std::floor (rig.left[static_cast<size_t> (i)]))
                ++bad;
        return bad;
    };

    Rig rig;
    rig.player.setLoop (makeLoop (n, 2, 120.0, 1, indexValue));
    rig.host (4800);

    rig.jumpTo (rig.ppqAt (rig.done) + 0.001 * 2.0);   // 120 bpm: 2 quarters per second
    rig.host (480);
    CHECK (notCopies (rig, 480) == 0);
    CHECK (rig.left[0] == 4800.0f);   // went on from where it was

    rig.jumpTo (rig.ppqAt (rig.done) + 0.003 * 2.0);
    const int64_t at = rig.done;
    rig.host (480);
    CHECK (notCopies (rig, 240) > 100);   // two positions mixed for 5 ms
    for (int i = 242; i < 480; ++i)       // then the buffer again, on the new position
    {
        const double v = rig.left[static_cast<size_t> (i)];
        REQUIRE (v == std::floor (v));
        REQUIRE (std::fabs (v - rig.fracAt (at + i, 2) * n) <= 1.0);
    }
}

TEST_CASE ("loop_player: a jump and a host cycle crossfade without a click", "[loop_player]")
{
    const int n = loopLen (2, 120.0);
    const double amp = 0.5;
    const int cycles = 2000;   // 500 Hz
    const double slope = amp * 2.0 * kPi * cycles / n;
    const double fade = LoopPlayer::kResyncFadeSec * kSr;

    Rig rig;
    rig.player.setLoop (makeLoop (n, 2, 120.0, 1, sine (amp, cycles)));
    rig.host (9600);
    CHECK (rig.maxJump <= slope * 1.001);

    rig.jumpTo (rig.ppqAt (rig.done) + 1.37);
    for (int i = 0; i < 20; ++i)
        rig.host (480);

    // The host cycles over quarters 2..6 of the 8 quarter loop: every pass ends with a jump back by 4 quarters.
    rig.jumpTo (2.0);
    for (int pass = 0; pass < 5; ++pass)
    {
        while (rig.ppqAt (rig.done + 64) < 6.0)
            rig.host (64);
        rig.jumpTo (2.0);
    }
    rig.host (4800);

    // Two sines of this size apart by anything: the crossfade adds at most 2 * amp / fade per sample.
    INFO ("max jump " << rig.maxJump << ", slope " << slope);
    CHECK (rig.maxJump <= slope + 2.0 * amp / fade + 1e-4);
    CHECK (rig.maxJump < 0.05);

    // And it is on the position of the host again.
    const int64_t at = rig.done;
    rig.host (64);
    for (int i = 0; i < 64; ++i)
    {
        const double want = amp * std::sin (2.0 * kPi * cycles * rig.fracAt (at + i, 2));
        REQUIRE (std::fabs (rig.left[static_cast<size_t> (i)] - want) < slope * 1.01);
    }
}

TEST_CASE ("loop_player: tempo change, the old loop is stretched until the new one comes", "[loop_player]")
{
    const int bars = 2;
    const int nA = loopLen (bars, 120.0);
    const int nB = loopLen (bars, 140.0);

    // The sample is the phase, so the output must be the phase of the host whatever is played and however.
    const auto followsHost = [] (Rig& rig, int blocks, double tol)
    {
        double worst = 0.0;
        for (int b = 0; b < blocks; ++b)
        {
            const int64_t at = rig.done;
            rig.host (480);
            for (int i = 0; i < 480; ++i)
            {
                const double f = rig.fracAt (at + i, bars);
                if (f < 1e-4 || f > 1.0 - 1e-4)
                    continue;   // the wrap of a ramp is a step
                worst = std::max (worst, std::fabs (rig.left[static_cast<size_t> (i)] - f));
            }
        }
        INFO ("worst " << worst);
        CHECK (worst <= tol);
    };

    SECTION ("the tempo first, then the loop")
    {
        Rig rig;
        rig.player.setLoop (makeLoop (nA, bars, 120.0, 1, rampValue));
        followsHost (rig, 200, 1e-6);
        CHECK_FALSE (rig.player.stretched());

        rig.setBpm (140.0);
        followsHost (rig, 1000, 1e-5);   // 10 s, the loop wraps twice
        CHECK (rig.player.stretched());
        CHECK (rig.player.generation() == 1);

        rig.player.setLoop (makeLoop (nB, bars, 140.0, 2, rampValue));
        followsHost (rig, 400, 2e-5);    // the crossfade is in here: same phase, so no trace of it
        CHECK_FALSE (rig.player.stretched());
        CHECK (rig.player.generation() == 2);

        // A copy of the new buffer again.
        const double v = static_cast<double> (rig.left[100]) * nB;
        CHECK (std::fabs (v - std::floor (v + 0.5)) < 0.02);
        CHECK (std::fabs (static_cast<double> (rig.left[101] - rig.left[100]) * nB - 1.0) < 0.05);
    }

    SECTION ("the loop first, then the tempo")
    {
        Rig rig;
        rig.ppqBase = 1.6180339;
        rig.player.setLoop (makeLoop (nA, bars, 120.0, 1, rampValue));
        rig.host (480);   // the fade in of a start in the middle of the loop
        followsHost (rig, 200, 5e-6);   // whole samples: up to half a sample from the host

        rig.player.setLoop (makeLoop (nB, bars, 140.0, 2, rampValue));
        followsHost (rig, 600, 2e-5);
        CHECK (rig.player.stretched());
        CHECK (rig.player.generation() == 2);

        rig.setBpm (140.0);
        followsHost (rig, 1000, 2e-5);
        CHECK_FALSE (rig.player.stretched());
    }

    SECTION ("a tempo that moves every block")
    {
        Rig rig;
        rig.player.setLoop (makeLoop (nA, bars, 120.0, 1, rampValue));
        for (int b = 0; b < 400; ++b)
        {
            rig.setBpm (120.0 + 0.1 * b);   // up to 160
            followsHost (rig, 1, 1e-5);
        }
    }
}

TEST_CASE ("loop_player: a small difference at 192 kHz never runs the loop backwards", "[loop_player]")
{
    // At a rate over 128 kHz the deadband (2 ms = 384 samples) is over 256 samples, and with a short block the old
    // step, rate - e / 256, went negative: the position under the start of the buffer read before it (the
    // address sanitizer sees it).
    const double sr = 192000.0;
    const int bars = 2;
    const int nA = loopLen (bars, 120.0, sr);

    Rig rig (sr);
    rig.bpm = 140.0;         // the loop of 120 is stretched
    rig.ppqBase = 8.0;       // a whole loop: the loop starts at phase 0
    rig.player.setLoop (makeLoop (nA, bars, 120.0, 1, rampValue));
    rig.host (1);            // the position is a sample or two from the start

    rig.jumpTo (rig.ppqAt (rig.done) - 380.0 * rig.bpm / (60.0 * sr));   // the host is 380 samples behind
    double lo = 1.0, hi = 0.0;
    for (int b = 0; b < 400; ++b)
    {
        rig.host (8);
        for (int i = 0; i < 8; ++i)
        {
            lo = std::min (lo, static_cast<double> (rig.left[static_cast<size_t> (i)]));
            hi = std::max (hi, static_cast<double> (rig.left[static_cast<size_t> (i)]));
        }
    }
    INFO ("lo " << lo << " hi " << hi);
    CHECK (rig.player.stretched());
    CHECK (lo >= -1e-6);     // the ramp is 0..1: a read before the start is not
    CHECK (hi <= 1.0 + 1e-6);

    double worst = 0.0;      // and it has come back to the host
    for (int b = 0; b < 100; ++b)
    {
        const int64_t at = rig.done;
        rig.host (8);
        for (int i = 0; i < 8; ++i)
        {
            const double f = rig.fracAt (at + i, bars);
            if (f < 1e-4 || f > 1.0 - 1e-4)
                continue;
            worst = std::max (worst, std::fabs (rig.left[static_cast<size_t> (i)] - f));
        }
    }
    INFO ("worst " << worst);
    CHECK (worst <= 1e-5);
}

TEST_CASE ("loop_player: a new loop comes in at the same phase without a step", "[loop_player]")
{
    const int n = loopLen (2, 120.0);
    const int cycles = 2000;
    const double slope = 0.5 * 2.0 * kPi * cycles / n;
    const double fade = LoopPlayer::kSwapFadeSec * kSr;

    Rig rig;
    rig.player.setLoop (makeLoop (n, 2, 120.0, 1, sine (0.5, cycles)));
    rig.host (4800);

    rig.player.setLoop (makeLoop (n, 2, 120.0, 2, sine (0.25, cycles)));
    rig.host (480);
    CHECK (rig.player.generation() == 2);

    // At most one swap in 70 ms (3360 samples): the third loop waits.
    rig.player.setLoop (makeLoop (n, 2, 120.0, 3, sine (0.4, cycles)));
    for (int b = 0; b < 5; ++b)
        rig.host (480);
    CHECK (rig.player.generation() == 2);
    for (int b = 0; b < 3; ++b)
        rig.host (480);
    CHECK (rig.player.generation() == 3);
    rig.host (4800);

    // The same sine all the time, only its size moves, by at most 0.25 over the fade.
    INFO ("max jump " << rig.maxJump << ", slope " << slope);
    CHECK (rig.maxJump <= slope + 0.25 / fade + 1e-4);

    const int64_t at = rig.done;
    rig.host (64);
    for (int i = 0; i < 64; ++i)
    {
        const double want = 0.4 * std::sin (2.0 * kPi * cycles * rig.fracAt (at + i, 2));
        REQUIRE (std::fabs (rig.left[static_cast<size_t> (i)] - want) < 1e-3);
    }
}

TEST_CASE ("loop_player: the start of the loop keeps the attack of the first hit", "[loop_player]")
{
    const int n = loopLen (1, 120.0);   // 4 quarters, 2 s

    SECTION ("free run start")
    {
        Rig rig;
        rig.player.setLoop (makeLoop (n, 1, 120.0, 1, oneValue));
        rig.player.setFreeRun (true);
        rig.idle (64);
        CHECK (rig.left[0] == 1.0f);
        CHECK (rig.left[63] == 1.0f);
    }

    SECTION ("stop and at once play again: a short crossfade, never over the level")
    {
        Rig rig;
        rig.player.setLoop (makeLoop (n, 1, 120.0, 1, oneValue));
        rig.player.setFreeRun (true);
        rig.idle (4800);
        rig.player.setFreeRun (false);
        rig.idle (64);             // the old one fades out (5 ms = 240 samples)...
        rig.player.setFreeRun (true);
        rig.idle (480);            // ...when play comes again
        for (int i = 0; i < 480; ++i)
            REQUIRE (rig.left[static_cast<size_t> (i)] <= 1.0f + 1e-5f);
        CHECK (rig.left[100] == 1.0f);   // full level after the 1 ms crossfade
    }

    SECTION ("the host cycles back to the start of the loop")
    {
        Rig rig;
        rig.player.setLoop (makeLoop (n, 1, 120.0, 1, oneValue));
        rig.jumpTo (1.0);          // the host starts in the middle of the loop: a fade in there is fine
        rig.host (4800);
        rig.jumpTo (0.0);          // a cycle of the DAW back to bar 1
        rig.host (480);
        for (int i = 0; i < 480; ++i)   // a crossfade: the two positions never add up over the level of one
            REQUIRE (std::fabs (rig.left[static_cast<size_t> (i)] - 1.0f) < 1e-5f);
    }

    SECTION ("the host cycles back: the start reaches full level within 1 ms")
    {
        Rig rig;
        // the first half of the loop is 1, the second half silent: the old position (second half) gives 0
        rig.player.setLoop (makeLoop (n, 1, 120.0, 1, [] (int i, int len) { return i < len / 2 ? 1.0f : 0.0f; }));
        rig.jumpTo (2.0);
        rig.host (4800);
        rig.jumpTo (0.0);
        rig.host (480);
        const int ms = static_cast<int> (LoopPlayer::kAttackFadeSec * kSr);   // 48 samples
        CHECK (rig.left[0] > 0.0f);
        CHECK (rig.left[static_cast<size_t> (ms / 2)] > 0.4f);
        CHECK (rig.left[static_cast<size_t> (ms)] == 1.0f);
    }

    SECTION ("the host jumps into the middle: still a short fade in")
    {
        Rig rig;
        rig.player.setLoop (makeLoop (n, 1, 120.0, 1, indexValue));
        rig.host (4800);
        rig.jumpTo (2.0);
        rig.host (480);
        CHECK (rig.left[300] == static_cast<float> (n / 2 + 300));
        CHECK (rig.maxJump < 1000.0);   // no step from one position to the other
    }
}

TEST_CASE ("loop_player: free run", "[loop_player]")
{
    const int n = 9600;
    Rig rig;
    rig.player.setLoop (makeLoop (n, 1, 1200.0, 1, indexValue));

    rig.idle (480);
    CHECK (allZero (rig.left, 480));
    CHECK_FALSE (rig.player.isPlaying());

    SECTION ("starts at phase 0, loops, stops with a 5 ms fade")
    {
        rig.player.setFreeRun (true);
        CHECK (rig.player.freeRun());
        const int64_t start = rig.done;
        for (int b = 0; b < 50; ++b)   // 2.5 loops
        {
            const int64_t at = rig.done - start;
            rig.idle (480, b % 2 == 0);
            for (int i = 0; i < 480; ++i)
            {
                const int64_t s = at + i;
                const float v = rig.left[static_cast<size_t> (i)];
                REQUIRE (v == static_cast<float> (s % n));   // a copy from index 0 at full level (no fade in), wraps at N
            }
            REQUIRE (rig.left == rig.right);
        }
        CHECK (rig.player.isPlaying());
        CHECK (std::fabs (rig.player.phase() - static_cast<float> ((rig.done - start) % n) / static_cast<float> (n)) < 1e-4f);

        rig.player.setFreeRun (true);   // already on: nothing
        rig.idle (480);
        CHECK (rig.left[0] == static_cast<float> ((rig.done - start - 480) % n));

        rig.player.setFreeRun (false);
        rig.idle (480);
        CHECK_FALSE (rig.player.isPlaying());
        CHECK (rig.player.phase() == 0.0f);
        CHECK (rig.left[0] != 0.0f);
        for (int i = 240; i < 480; ++i)
            REQUIRE (rig.left[static_cast<size_t> (i)] == 0.0f);
    }

    SECTION ("the fade out is a straight line")
    {
        rig.player.setLoop (makeLoop (n, 1, 1200.0, 2, oneValue));
        rig.player.setFreeRun (true);
        rig.idle (1024);
        CHECK (rig.left[1023] == 1.0f);

        rig.player.setFreeRun (false);
        rig.idle (480);
        for (int i = 0; i < 480; ++i)
        {
            const float want = i < 240 ? 1.0f - static_cast<float> (i + 1) / 240.0f : 0.0f;
            REQUIRE (std::fabs (rig.left[static_cast<size_t> (i)] - want) < 1e-4f);
        }
    }

    SECTION ("off and on again between two blocks starts over")
    {
        rig.player.setFreeRun (true);
        rig.idle (4800);
        rig.player.setFreeRun (false);
        rig.player.setFreeRun (true);
        rig.idle (720);
        rig.idle (64);
        CHECK (rig.left[0] == 720.0f);
    }

    SECTION ("a new loop of another length keeps the phase")
    {
        rig.player.setLoop (makeLoop (9600, 1, 1200.0, 2, rampValue));
        rig.player.setFreeRun (true);
        rig.idle (4800);
        rig.maxJump = 0.0;
        rig.player.setLoop (makeLoop (7200, 1, 800.0, 3, rampValue));
        rig.idle (1440);
        CHECK (rig.player.generation() == 3);
        CHECK (rig.maxJump < 2.0 / 7200.0);
        CHECK (std::fabs (rig.left[1439] - (0.5 + 1440.0 / 7200.0)) < 1e-3);
    }

    SECTION ("a playing host wins and switches the free run off")
    {
        rig.player.setFreeRun (true);
        rig.idle (4800);

        rig.jumpTo (1.0);        // the loop is 4 quarters at 1200 bpm
        rig.bpm = 1200.0;
        const int64_t at = rig.done;
        rig.host (480);
        CHECK_FALSE (rig.player.freeRun());
        CHECK (rig.player.isPlaying());
        for (int i = 242; i < 480; ++i)   // after the crossfade: on the position of the host
            REQUIRE (rig.left[static_cast<size_t> (i)] == static_cast<float> (static_cast<int> (std::floor (rig.fracAt (at + i, 1) * n + 0.5)) % n));

        rig.idle (480, true);    // the host stops: so does the sound
        CHECK_FALSE (rig.player.isPlaying());
        rig.idle (480, true);
        CHECK (allZero (rig.left, 480));
    }
}

TEST_CASE ("loop_player: no loop or an empty loop is silence", "[loop_player]")
{
    Rig rig;
    for (float& v : rig.left)
        v = 7.0f;   // process replaces what was in the buffers
    rig.right = rig.left;

    rig.host (480);
    CHECK (allZero (rig.left, 480));
    CHECK (allZero (rig.right, 480));
    CHECK_FALSE (rig.player.isPlaying());
    CHECK (rig.player.generation() == 0);

    rig.player.setFreeRun (true);
    rig.idle (480);
    CHECK (allZero (rig.left, 480));
    CHECK_FALSE (rig.player.isPlaying());

    auto empty = std::make_shared<LoopBuffer>();
    empty->bars = 2;
    empty->bpm = 120.0;
    empty->generation = 5;
    rig.player.setLoop (empty);
    rig.host (480);
    CHECK (allZero (rig.left, 480));
    CHECK (rig.player.generation() == 5);
    CHECK_FALSE (rig.player.isPlaying());

    // A loop, then none: it fades out in 5 ms.
    rig.player.setLoop (makeLoop (9600, 1, 1200.0, 6, oneValue));
    rig.host (4800);
    CHECK (rig.player.isPlaying());
    CHECK (rig.left[4799] == 1.0f);
    rig.maxJump = 0.0;
    rig.player.setLoop (nullptr);
    rig.host (480);
    CHECK (rig.player.generation() == 0);
    CHECK_FALSE (rig.player.isPlaying());
    CHECK (rig.left[479] == 0.0f);
    CHECK (rig.maxJump < 1.01 / 240.0);

    // One channel only, and none at all.
    rig.player.setLoop (makeLoop (9600, 1, 1200.0, 7, oneValue));
    const Transport t { true, true, 0.0, 1200.0 };
    rig.player.process (nullptr, rig.right.data(), 64, t);
    CHECK (rig.right[10] == 1.0f);
    rig.player.process (nullptr, nullptr, 64, t);
    rig.player.process (rig.left.data(), rig.right.data(), 0, t);
}

TEST_CASE ("loop_player: one shot voice", "[loop_player]")
{
    Rig rig;
    const auto shot = [] (int n, float v) { return std::make_shared<const std::vector<float>> (static_cast<size_t> (n), v); };

    SECTION ("plays once at its gain")
    {
        rig.player.triggerShot (shot (1000, 1.0f), 0.5f);
        rig.idle (480);
        rig.idle (480);
        rig.idle (480);
        CHECK (rig.left[0] == 0.5f);       // samples 960..1439
        CHECK (rig.left[39] == 0.5f);
        CHECK (rig.left[40] == 0.0f);
        rig.idle (480);
        CHECK (allZero (rig.left, 480));
    }

    SECTION ("a new shot cuts the old one in 3 ms")
    {
        rig.player.triggerShot (shot (48000, 0.5f), 1.0f);
        rig.idle (480);
        CHECK (rig.left[479] == 0.5f);

        rig.maxJump = 0.0;
        rig.player.triggerShot (shot (48000, 0.0f), 1.0f);   // a silent one: only the old one is heard
        rig.idle (480);
        for (int i = 0; i < 480; ++i)
        {
            const float want = i < 144 ? 0.5f * (1.0f - static_cast<float> (i + 1) / 144.0f) : 0.0f;
            REQUIRE (std::fabs (rig.left[static_cast<size_t> (i)] - want) < 1e-4f);
        }
        CHECK (rig.maxJump < 0.51 / 144.0);

        rig.player.triggerShot (shot (48000, 0.25f), 2.0f);
        rig.idle (480);
        CHECK (rig.left[0] == 0.5f);       // the new one starts at once, at full gain

        rig.player.triggerShot (nullptr, 1.0f);   // nothing: only cuts
        rig.idle (480);
        CHECK (rig.left[479] == 0.0f);
        rig.idle (480);
        CHECK (allZero (rig.left, 480));
    }

    SECTION ("on top of the loop")
    {
        rig.player.setLoop (makeLoop (9600, 1, 1200.0, 1, [] (int, int) { return 0.25f; }));
        rig.bpm = 1200.0;
        rig.host (480);
        CHECK (rig.left[100] == 0.25f);
        rig.player.triggerShot (shot (100, 1.0f), 0.5f);
        rig.host (480);
        CHECK (rig.left[0] == 0.75f);
        CHECK (rig.left[99] == 0.75f);
        CHECK (rig.left[100] == 0.25f);
        CHECK (rig.left == rig.right);
    }
}

TEST_CASE ("loop_player: prepare sets the sample rate and stops the sound", "[loop_player]")
{
    Rig rig;
    rig.player.prepare (96000.0);
    rig.player.setLoop (makeLoop (19200, 1, 1200.0, 1, oneValue));   // 4 quarters at 1200 bpm, 96 kHz
    rig.player.setFreeRun (true);
    rig.idle (4096);
    CHECK (rig.left[0] == 1.0f);      // the start: full level at once

    rig.player.setFreeRun (false);
    rig.idle (1024);
    CHECK (std::fabs (rig.left[399] - (1.0f - 400.0f / 480.0f)) < 1e-3f);   // the fades are in seconds: 5 ms is 480 samples here
    CHECK (rig.left[480] == 0.0f);

    rig.player.setFreeRun (true);
    rig.idle (4096);
    CHECK (rig.left[0] == 1.0f);

    rig.player.prepare (96000.0);
    CHECK_FALSE (rig.player.isPlaying());
    rig.player.setFreeRun (false);
    rig.idle (64);
    CHECK (allZero (rig.left, 64));   // no tail left over
    CHECK (rig.player.generation() == 1);
}

#if ! defined(TT_TEST_ASAN)
TEST_CASE ("loop_player: process does not allocate or free", "[loop_player]")
{
    const int nA = loopLen (2, 120.0);
    const int nB = loopLen (2, 140.0);
    Rig rig;
    const auto loopA = makeLoop (nA, 2, 120.0, 1, sine (0.5, 100));
    const auto loopB = makeLoop (nB, 2, 140.0, 2, sine (0.5, 100));
    const auto loopC = makeLoop (nB, 2, 140.0, 3, sine (0.3, 100));
    const auto shotA = std::make_shared<const std::vector<float>> (2000, 0.1f);
    const auto shotB = std::make_shared<const std::vector<float>> (2000, 0.2f);

    // Everything process can do, with the counter armed only around it.
    const auto run = [&rig] (int blocks, bool host)
    {
        ttCountAllocs = true;
        for (int b = 0; b < blocks; ++b)
        {
            if (host)
                rig.host (b % 3 == 0 ? 64 : 480);
            else
                rig.idle (480);
        }
        ttCountAllocs = false;
    };

    ttAllocs.store (0);
    rig.player.setLoop (loopA);
    run (20, true);                       // start
    rig.player.triggerShot (shotA, 1.0f);
    run (2, true);
    rig.player.triggerShot (shotB, 1.0f);
    run (20, true);                       // shot cut, shots end
    rig.jumpTo (5.5);
    run (20, true);                       // jump
    rig.setBpm (140.0);
    run (20, true);                       // stretched
    rig.player.setLoop (loopB);
    run (20, true);                       // swap
    rig.player.setLoop (loopC);
    rig.player.setLoop (nullptr);
    rig.player.setLoop (loopC);
    run (20, true);
    run (5, false);                       // host stop
    rig.player.setFreeRun (true);
    run (20, false);                      // free run
    rig.player.setLoop (loopA);
    run (20, false);
    rig.player.setFreeRun (false);
    run (5, false);

    CHECK (rig.player.generation() == 1);
    CHECK (ttAllocs.load() == 0);

    // The counter does count.
    static int* volatile sink;
    ttCountAllocs = true;
    sink = new int (1);
    delete sink;
    ttCountAllocs = false;
    CHECK (ttAllocs.load() == 2);
}
#endif
