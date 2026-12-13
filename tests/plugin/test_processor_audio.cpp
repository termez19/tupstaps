// The processor without a host (Standalone): the play button starts and stops the loop, a shot is heard over it,
// and what comes out is clean.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <vector>

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <juce_audio_processors/juce_audio_processors.h>

#include "tests/plugin/PluginTestSupport.h"

using namespace tt::plugin;
using tt::test::plugin_support::makeProcessor;
using tt::test::plugin_support::PluginTestFixture;

namespace
{

constexpr int kBlock = 512;
constexpr int kIdleMs = 120000;

// Runs blocks with no playhead at all and keeps the left channel.
struct Rig
{
    explicit Rig (Processor& p) : proc (p) {}

    void run (int blocks)
    {
        for (int b = 0; b < blocks; ++b)
        {
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < kBlock; ++i)
                    buffer.setSample (ch, i, 0.5f);
            midi.addEvent (juce::MidiMessage::noteOn (1, 36, 1.0f), 3);   // MIDI is taken and ignored
            proc.processBlock (buffer, midi);
            const float* l = buffer.getReadPointer (0);
            const float* r = buffer.getReadPointer (1);
            for (int i = 0; i < kBlock; ++i)
            {
                if (l[i] != r[i]) ++channelsDiffer;
                if (! std::isfinite (l[i])) ++notFinite;
                peak = std::max (peak, std::fabs (l[i]));
                out.push_back (l[i]);
            }
        }
    }

    Processor& proc;
    juce::AudioBuffer<float> buffer { 2, kBlock };
    juce::MidiBuffer midi;
    std::vector<float> out;
    int channelsDiffer = 0;
    int notFinite = 0;
    float peak = 0.0f;
};

void settle (Processor& p) { REQUIRE (p.engine().waitUntilIdle (kIdleMs)); }

void loadDemo (Processor& p, Rig& rig)
{
    p.engine().post (cmd::Demo { "kitchen" });
    settle (p);
    rig.run (1);      // the audio thread sees that there is no host
    p.pump();         // and the engine is told so
    settle (p);
    REQUIRE (p.engine().snapshot()->hasSource);
    REQUIRE_FALSE (p.engine().snapshot()->hostTempo);
    REQUIRE (rig.peak == 0.0f);
    rig.out.clear();
}

bool allZero (const std::vector<float>& v, std::size_t from = 0)
{
    for (std::size_t i = from; i < v.size(); ++i)
        if (v[i] != 0.0f) return false;
    return true;
}

// The audio thread runs with denormals off (juce::ScopedNoDenormals), and the mix of the engine has some in the
// tails of its hits: such a sample comes out as 0. Anything else must be the very same float.
bool sameSample (float got, float want)
{
    return got == want || (got == 0.0f && std::fabs (want) < std::numeric_limits<float>::min());
}

long firstDifference (const std::vector<float>& out, std::size_t from, const std::vector<float>& data, std::size_t at,
                      std::size_t count, bool wrap)
{
    for (std::size_t i = 0; i < count; ++i)
    {
        const std::size_t k = at + i;
        const float want = wrap ? data[k % data.size()] : (k < data.size() ? data[k] : 0.0f);
        if (! sameSample (out[from + i], want))
        {
            UNSCOPED_INFO ("sample " << i << ": got " << out[from + i] << ", wanted " << want);
            return static_cast<long> (i);
        }
    }
    return -1;
}

} // namespace

TEST_CASE_METHOD (PluginTestFixture, "processor audio: play is heard from the loop start, stop goes quiet", "[plugin][audio]")
{
    auto proc = makeProcessor (48000.0, kBlock, 2);
    Rig rig (*proc);
    loadDemo (*proc, rig);
    const double ownBpm = proc->engine().snapshot()->S.bpm;

    // Nothing plays until the button is pressed.
    rig.run (20);
    REQUIRE (allZero (rig.out));
    REQUIRE_FALSE (proc->engine().playView().playing.load());
    rig.out.clear();

    proc->engine().post (cmd::Play { true });
    settle (*proc);
    const auto snap = proc->engine().snapshot();
    REQUIRE (snap->playWanted);
    REQUIRE (snap->S.bpm == ownBpm);                 // without a host the tempo is the engine's own
    const tt::Buffer mix = snap->current()->mix;
    REQUIRE (mix != nullptr);
    const std::size_t n = mix->size();

    // From phase 0 with the 15 ms fade in of the page; after it a copy of the loop, cycle after cycle.
    rig.run (static_cast<int> ((n * 2 + n / 4) / kBlock) + 1);
    const std::size_t fade = 768;
    REQUIRE (rig.notFinite == 0);
    REQUIRE (rig.channelsDiffer == 0);
    REQUIRE_FALSE (allZero (rig.out));
    REQUIRE (firstDifference (rig.out, fade, *mix, fade, rig.out.size() - fade, true) == -1);
    REQUIRE (rig.peak <= 1.0f);
    REQUIRE (proc->engine().playView().playing.load());
    REQUIRE (proc->engine().playView().loopGeneration.load() == snap->loopGeneration);

    // The timer does not stop it: there is no host that plays.
    for (int i = 0; i < 10; ++i) proc->pump();
    settle (*proc);
    REQUIRE (proc->engine().snapshot()->playWanted);

    proc->engine().post (cmd::Play { false });
    settle (*proc);
    rig.out.clear();
    rig.run (20);
    REQUIRE (allZero (rig.out, kBlock));             // gone after the 5 ms fade
    REQUIRE_FALSE (proc->engine().playView().playing.load());

    // Again: from the start of the loop again.
    proc->engine().post (cmd::Play { true });
    settle (*proc);
    rig.out.clear();
    rig.run (40);
    REQUIRE (firstDifference (rig.out, fade, *mix, fade, rig.out.size() - fade, true) == -1);
}

TEST_CASE_METHOD (PluginTestFixture, "processor audio: a shot is heard, alone and over the loop", "[plugin][audio]")
{
    auto proc = makeProcessor (48000.0, kBlock, 2);
    Rig rig (*proc);
    loadDemo (*proc, rig);
    const auto snap = proc->engine().snapshot();
    REQUIRE (snap->slices != nullptr);
    REQUIRE_FALSE (snap->slices->empty());

    // A slice as it is, from its first sample, then silence.
    const std::vector<float>& slice = (*snap->slices)[0].data;
    REQUIRE_FALSE (slice.empty());
    proc->engine().post (cmd::ShotSlice { 0 });
    settle (*proc);
    rig.run (static_cast<int> (slice.size() / kBlock) + 4);
    REQUIRE (rig.notFinite == 0);
    REQUIRE (rig.channelsDiffer == 0);
    REQUIRE_FALSE (allZero (rig.out));
    REQUIRE (firstDifference (rig.out, 0, slice, 0, rig.out.size(), false) == -1);
    REQUIRE (rig.peak <= 1.0f);
    REQUIRE_FALSE (proc->engine().playView().playing.load());   // a shot is not the loop playing

    // The hit of a step of the pattern.
    REQUIRE (snap->main != nullptr);
    int lane = -1, step = -1;
    for (std::size_t l = 0; l < snap->main->pat.lanes.size() && lane < 0; ++l)
        if (! snap->main->pat.lanes[l].hits.empty())
        {
            lane = static_cast<int> (l);
            step = snap->main->pat.lanes[l].hits.front().s;
        }
    REQUIRE (lane >= 0);
    rig.out.clear();
    proc->engine().post (cmd::ShotHit { lane, step });
    settle (*proc);
    rig.run (8);
    REQUIRE_FALSE (allZero (rig.out));
    std::size_t longest = 0;
    for (const tt::Slice& sl : *snap->slices) longest = std::max (longest, sl.data.size());
    rig.run (static_cast<int> (longest / kBlock) + 2);   // whatever it was, it has ended

    // Over the playing loop: the sum of the two.
    proc->engine().post (cmd::Play { true });
    settle (*proc);
    rig.run (40);
    rig.out.clear();
    const tt::Buffer mix = proc->engine().snapshot()->current()->mix;
    proc->engine().post (cmd::ShotSlice { 0 });
    settle (*proc);
    rig.run (static_cast<int> (slice.size() / kBlock) + 4);
    REQUIRE (rig.notFinite == 0);
    REQUIRE (rig.channelsDiffer == 0);
    const std::size_t loopAt = 40u * kBlock;         // where the loop was when these blocks began
    bool isSum = true;
    for (std::size_t i = 0; i < rig.out.size() && isSum; ++i)
    {
        const float want = (*mix)[(loopAt + i) % mix->size()] + (i < slice.size() ? slice[i] : 0.0f);
        if (std::fabs (rig.out[i] - want) > 1.0e-6f) isSum = false;
    }
    REQUIRE (isSum);
}

TEST_CASE_METHOD (PluginTestFixture, "processor audio: other rates and channel counts stay clean", "[plugin][audio]")
{
    for (const double rate : { 44100.0, 96000.0 })
    {
        auto proc = makeProcessor (rate, kBlock, 2);
        Rig rig (*proc);
        loadDemo (*proc, rig);
        proc->engine().post (cmd::Play { true });
        settle (*proc);
        const auto snap = proc->engine().snapshot();
        const double seconds = snap->S.bars * 240.0 / snap->S.bpm;
        const std::size_t n = static_cast<std::size_t> (std::floor (seconds * rate + 0.5));

        rig.run (static_cast<int> ((n * 2 + n / 4) / kBlock) + 1);
        REQUIRE (rig.notFinite == 0);
        REQUIRE (rig.channelsDiffer == 0);
        REQUIRE (rig.peak > 0.01f);
        REQUIRE (rig.peak <= 1.0f);
        // The loop has the length of its bars at this rate: the second cycle is the first one again.
        const std::size_t fade = 2048;
        bool same = true;
        for (std::size_t i = fade; i + n < rig.out.size() && same; ++i)
            if (rig.out[i] != rig.out[i + n]) same = false;
        REQUIRE (same);

        // A shot at this rate: heard, and as long as the slice is.
        proc->engine().post (cmd::Play { false });
        settle (*proc);
        rig.run (4);
        rig.out.clear();
        const std::vector<float>& slice = (*snap->slices)[0].data;
        proc->engine().post (cmd::ShotSlice { 0 });
        settle (*proc);
        const std::size_t len = static_cast<std::size_t> (std::ceil (static_cast<double> (slice.size()) * rate / 48000.0));
        rig.run (static_cast<int> (len / kBlock) + 4);
        REQUIRE (rig.notFinite == 0);
        REQUIRE_FALSE (allZero (rig.out));
        REQUIRE (allZero (rig.out, len + 1));
        REQUIRE (rig.peak <= 1.0f);
    }

    // A host that gives one channel, or more than two: the mix in what is there, the rest is cleared.
    auto proc = makeProcessor (48000.0, kBlock, 2);
    Rig rig (*proc);
    loadDemo (*proc, rig);
    proc->engine().post (cmd::Play { true });
    settle (*proc);
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> wide (4, kBlock);
    bool pairSame = true, restClear = true;
    float widePeak = 0.0f;
    for (int b = 0; b < 400; ++b)   // four seconds: there is a hit in there
    {
        for (int ch = 0; ch < 4; ++ch)
            for (int i = 0; i < kBlock; ++i)
                wide.setSample (ch, i, 0.5f);
        proc->processBlock (wide, midi);
        for (int i = 0; i < kBlock; ++i)
        {
            if (wide.getSample (0, i) != wide.getSample (1, i)) pairSame = false;
            if (wide.getSample (2, i) != 0.0f || wide.getSample (3, i) != 0.0f) restClear = false;
        }
        widePeak = std::max (widePeak, wide.getMagnitude (0, 0, kBlock));
    }
    REQUIRE (pairSame);
    REQUIRE (restClear);
    REQUIRE (widePeak > 0.01f);
    juce::AudioBuffer<float> mono (1, kBlock);
    float monoPeak = 0.0f;
    for (int b = 0; b < 400; ++b)
    {
        mono.clear();
        proc->processBlock (mono, midi);
        monoPeak = std::max (monoPeak, mono.getMagnitude (0, 0, kBlock));
    }
    REQUIRE (monoPeak > 0.01f);
    juce::AudioBuffer<float> none (0, kBlock);
    proc->processBlock (none, midi);
    juce::AudioBuffer<float> empty (2, 0);
    proc->processBlock (empty, midi);
}
