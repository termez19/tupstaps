// The processor on a host: the loop of the engine comes out locked to the position of a fake playhead, follows its
// tempo and its transport, and is made again at the rate of the host.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <vector>

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <juce_audio_processors/juce_audio_processors.h>

#include "plugin/audio/LoopFeed.h"
#include "plugin/audio/Resample.h"
#include "plugin/audio/TempoWatch.h"
#include "tests/plugin/PluginTestSupport.h"

using namespace tt::plugin;
using tt::test::plugin_support::makeProcessor;
using tt::test::plugin_support::PluginTestFixture;

namespace
{

constexpr int kBlock = 512;
constexpr int kIdleMs = 120000;

struct FakePlayHead final : juce::AudioPlayHead
{
    bool hasPosition = true;
    bool hasPpq = true;
    double bpm = 120.0;   // 0: the host gives no tempo
    double ppq = 0.0;
    bool playing = false;

    juce::Optional<PositionInfo> getPosition() const override
    {
        if (! hasPosition) return {};
        PositionInfo p;
        if (bpm > 0.0) p.setBpm (bpm);
        if (hasPpq) p.setPpqPosition (ppq);
        p.setIsPlaying (playing);
        return p;
    }
};

// A host around the processor: runs blocks, moves the playhead while it plays, keeps the left channel.
struct Host
{
    Host (Processor& p, double sampleRate) : proc (p), sr (sampleRate) { proc.setPlayHead (&head); }
    ~Host() { proc.setPlayHead (nullptr); }

    // The transport from here on: this tempo, this position.
    void locate (double bpm, double ppq)
    {
        head.bpm = bpm;
        ppq0 = ppq;
        since = 0;
        head.ppq = ppq;
    }

    void setTempo (double bpm) { locate (bpm, head.ppq); }

    void run (int blocks, bool pumpEachBlock = false)
    {
        for (int b = 0; b < blocks; ++b)
        {
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < kBlock; ++i)
                    buffer.setSample (ch, i, 0.5f);   // what was in the buffer must not come out
            proc.processBlock (buffer, midi);
            const float* l = buffer.getReadPointer (0);
            const float* r = buffer.getReadPointer (1);
            for (int i = 0; i < kBlock; ++i)
            {
                if (l[i] != r[i]) ++channelsDiffer;
                if (! std::isfinite (l[i])) ++notFinite;
                out.push_back (l[i]);
            }
            if (head.playing)
            {
                since += kBlock;
                head.ppq = ppq0 + static_cast<double> (since) * head.bpm / (60.0 * sr);
            }
            if (pumpEachBlock) proc.pump();
        }
    }

    Processor& proc;
    const double sr;
    FakePlayHead head;
    juce::AudioBuffer<float> buffer { 2, kBlock };
    juce::MidiBuffer midi;
    std::vector<float> out;
    double ppq0 = 0.0;
    int64_t since = 0;
    int channelsDiffer = 0;
    int notFinite = 0;
};

void settle (Processor& p) { REQUIRE (p.engine().waitUntilIdle (kIdleMs)); }

// The demo is loaded, the host stands at `bpm`, the engine has rendered the loop for that tempo.
void loadAtTempo (Processor& p, Host& host, double bpm)
{
    p.engine().post (cmd::Demo { "kitchen" });
    settle (p);
    host.locate (bpm, 0.0);
    host.head.playing = false;
    host.run (1);     // the audio thread sees the tempo
    p.pump();         // the first tempo goes to the engine at once
    settle (p);
    const auto snap = p.engine().snapshot();
    REQUIRE (snap->hasSource);
    REQUIRE (snap->hostTempo);
    REQUIRE (snap->S.bpm == bpm);
    host.out.clear();
}

// The audio thread runs with denormals off (juce::ScopedNoDenormals), and the mix of the engine has some in the
// tails of its hits: such a sample comes out as 0. Anything else must be the very same float.
bool sameSample (float got, float want)
{
    return got == want || (got == 0.0f && std::fabs (want) < std::numeric_limits<float>::min());
}

// out[from + i] is loop[(at + i) mod size] for count samples; the index of the first one that is not, or -1.
long firstDifference (const std::vector<float>& out, std::size_t from, const std::vector<float>& loop, std::size_t at,
                      std::size_t count)
{
    for (std::size_t i = 0; i < count; ++i)
        if (! sameSample (out[from + i], loop[(at + i) % loop.size()]))
        {
            UNSCOPED_INFO ("sample " << i << ": got " << out[from + i] << ", the loop has "
                                     << loop[(at + i) % loop.size()] << " at " << (at + i) % loop.size());
            return static_cast<long> (i);
        }
    return -1;
}

bool allZero (const std::vector<float>& v, std::size_t from = 0)
{
    for (std::size_t i = from; i < v.size(); ++i)
        if (v[i] != 0.0f) return false;
    return true;
}

int blocksFor (std::size_t samples) { return static_cast<int> (samples / kBlock) + 1; }

} // namespace

TEST_CASE_METHOD (PluginTestFixture, "processor sync: 120 bpm from ppq 0 is the loop sample for sample", "[plugin][sync]")
{
    auto proc = makeProcessor (48000.0, kBlock, 2);
    REQUIRE (proc->getLatencySamples() == 0);
    Host host (*proc, 48000.0);
    loadAtTempo (*proc, host, 120.0);

    const auto snap = proc->engine().snapshot();
    REQUIRE (snap->current() != nullptr);
    const tt::Buffer mix = snap->current()->mix;
    REQUIRE (mix != nullptr);
    const std::size_t n = mix->size();
    REQUIRE (n == static_cast<std::size_t> (snap->S.bars) * 96000u);   // bars * 4 quarters at 120 bpm, 48 kHz

    host.head.playing = true;
    host.run (blocksFor (n * 2 + n / 4));
    REQUIRE (host.notFinite == 0);
    REQUIRE (host.channelsDiffer == 0);
    REQUIRE (firstDifference (host.out, 0, *mix, 0, host.out.size()) == -1);
    REQUIRE_FALSE (allZero (host.out));

    const PlayView& view = proc->engine().playView();
    REQUIRE (view.playing.load());
    REQUIRE (view.loopGeneration.load() == snap->loopGeneration);
    const float phase = view.phase.load();
    const float expected = static_cast<float> (host.out.size() % n) / static_cast<float> (n);
    REQUIRE (std::fabs (phase - expected) < 1.0e-3f);
}

TEST_CASE_METHOD (PluginTestFixture, "processor sync: a start inside the bar lands on the phase of the host", "[plugin][sync]")
{
    auto proc = makeProcessor (48000.0, kBlock, 2);
    Host host (*proc, 48000.0);
    loadAtTempo (*proc, host, 120.0);

    const auto snap = proc->engine().snapshot();
    const tt::Buffer mix = snap->current()->mix;
    const std::size_t n = mix->size();
    const double quarters = 4.0 * snap->S.bars;

    // Three loops and a quarter and a half in: the same as a quarter and a half.
    host.locate (120.0, 3.0 * quarters + 1.5);
    host.head.playing = true;
    host.run (blocksFor (n + n / 2));
    const std::size_t at = 36000;                // 1.5 quarters at 120 bpm, 48 kHz
    const std::size_t fade = 256;                // the 5 ms fade in of a start off the loop start, with room
    REQUIRE (host.notFinite == 0);
    REQUIRE (firstDifference (host.out, fade, *mix, at + fade, host.out.size() - fade) == -1);
    bool louder = false;
    for (std::size_t i = 0; i < fade; ++i)
        if (std::fabs (host.out[i]) > std::fabs ((*mix)[(at + i) % n]) + 1.0e-6f) louder = true;
    REQUIRE_FALSE (louder);
}

TEST_CASE_METHOD (PluginTestFixture, "processor sync: 120 to 100 bpm, exact again when the engine has rendered", "[plugin][sync]")
{
    auto proc = makeProcessor (48000.0, kBlock, 2);
    Host host (*proc, 48000.0);
    loadAtTempo (*proc, host, 120.0);
    const auto before = proc->engine().snapshot();

    host.head.playing = true;
    host.run (50);                               // 25600 samples at 120 bpm
    REQUIRE (firstDifference (host.out, 0, *before->current()->mix, 0, host.out.size()) == -1);

    // The host goes to 100 bpm. The tempo must rest for kRestTicks ticks before the engine hears of it.
    host.setTempo (100.0);
    for (int i = 0; i < audio::TempoWatch::kRestTicks - 1; ++i)
        host.run (1, true);
    settle (*proc);
    REQUIRE (proc->engine().snapshot()->S.bpm == 120.0);
    host.run (1, true);
    settle (*proc);

    const auto after = proc->engine().snapshot();
    REQUIRE (after->S.bpm == 100.0);
    REQUIRE (after->hostTempo);
    REQUIRE (after->canUndo == before->canUndo);         // the tempo of the host is no undo step
    REQUIRE (after->S.bars == before->S.bars);
    const tt::Buffer mix = after->current()->mix;
    const std::size_t n = mix->size();
    REQUIRE (n == static_cast<std::size_t> (after->S.bars) * 115200u);   // bars * 4 quarters at 100 bpm, 48 kHz

    // The new loop comes in with a 15 ms crossfade; after that the output is a copy of it on the host's position.
    host.run (16);
    REQUIRE (host.notFinite == 0);
    const std::size_t from = host.out.size();
    const double quarters = 4.0 * after->S.bars;
    const double c = std::fmod (host.head.ppq, quarters) / quarters * static_cast<double> (n);
    REQUIRE (std::fabs (c - std::round (c)) < 1.0e-3);
    const std::size_t at = static_cast<std::size_t> (std::llround (c)) % n;
    host.run (blocksFor (n * 2 + n / 4));
    REQUIRE (host.notFinite == 0);
    REQUIRE (firstDifference (host.out, from, *mix, at, host.out.size() - from) == -1);
    REQUIRE (proc->engine().playView().loopGeneration.load() == after->loopGeneration);

    // A host without a tempo: the engine is told so and keeps its own.
    host.head.bpm = 0.0;
    for (int i = 0; i < audio::TempoWatch::kRestTicks; ++i)
        host.run (1, true);
    settle (*proc);
    REQUIRE_FALSE (proc->engine().snapshot()->hostTempo);
    REQUIRE (proc->engine().snapshot()->S.bpm == 100.0);
}

TEST_CASE_METHOD (PluginTestFixture, "processor sync: a stopped transport is silence", "[plugin][sync]")
{
    auto proc = makeProcessor (48000.0, kBlock, 2);
    Host host (*proc, 48000.0);
    loadAtTempo (*proc, host, 120.0);

    host.locate (120.0, 2.25);
    host.head.playing = false;
    host.run (40);
    REQUIRE (allZero (host.out));
    REQUIRE (host.channelsDiffer == 0);
    REQUIRE_FALSE (proc->engine().playView().playing.load());

    // It plays, then stops: the sound is gone after the 5 ms fade and stays gone.
    host.head.playing = true;
    host.run (100);                              // two quarters and more: there is a hit in there
    REQUIRE_FALSE (allZero (host.out));
    REQUIRE (proc->engine().playView().playing.load());
    host.head.playing = false;
    host.out.clear();
    host.run (20);
    REQUIRE (allZero (host.out, kBlock));
    REQUIRE_FALSE (proc->engine().playView().playing.load());

    // No position at all and a position without ppq: no host to follow, silence.
    host.head.playing = true;
    host.head.hasPpq = false;
    host.out.clear();
    host.run (10);
    REQUIRE (allZero (host.out));
    host.head.hasPpq = true;
    host.head.hasPosition = false;
    host.run (10);
    REQUIRE (allZero (host.out));
}

TEST_CASE_METHOD (PluginTestFixture, "processor sync: a playing host takes over from the play button", "[plugin][sync]")
{
    auto proc = makeProcessor (48000.0, kBlock, 2);
    Host host (*proc, 48000.0);
    loadAtTempo (*proc, host, 120.0);
    const tt::Buffer mix = proc->engine().snapshot()->current()->mix;
    const bool undoBefore = proc->engine().snapshot()->canUndo;

    // The host stands: the play button plays the loop on its own.
    proc->engine().post (cmd::Play { true });
    settle (*proc);
    host.run (200, true);                                // two seconds: there is a hit in there
    REQUIRE_FALSE (allZero (host.out));
    REQUIRE (proc->engine().playView().playing.load());
    settle (*proc);
    REQUIRE (proc->engine().snapshot()->playWanted);     // the timer leaves the button alone while the host stands

    // The host starts: after a 5 ms crossfade the loop is on the position of the host, and the button goes off.
    host.locate (120.0, 0.0);
    host.head.playing = true;
    host.out.clear();
    host.run (40, true);
    REQUIRE (host.notFinite == 0);
    REQUIRE (firstDifference (host.out, kBlock, *mix, kBlock, host.out.size() - kBlock) == -1);
    settle (*proc);
    REQUIRE_FALSE (proc->engine().snapshot()->playWanted);
    REQUIRE_FALSE (proc->engine().playView().wantPlay.load());
    REQUIRE (proc->engine().snapshot()->canUndo == undoBefore);   // the button is no undo step

    // The host stops: silence, the free run does not come back by itself.
    host.head.playing = false;
    host.out.clear();
    host.run (20, true);
    REQUIRE (allZero (host.out, kBlock));
    REQUIRE_FALSE (proc->engine().playView().playing.load());

    // The button again: the loop plays on its own again, and stays.
    proc->engine().post (cmd::Play { true });
    settle (*proc);
    host.out.clear();
    host.run (200, true);
    REQUIRE_FALSE (allZero (host.out));
    settle (*proc);
    REQUIRE (proc->engine().snapshot()->playWanted);
    REQUIRE (proc->engine().playView().playing.load());
}

TEST_CASE_METHOD (PluginTestFixture, "processor sync: at 44100 the loop has the length of the host and no break", "[plugin][sync]")
{
    auto proc = makeProcessor (48000.0, kBlock, 2);
    auto host = std::make_unique<Host> (*proc, 48000.0);
    loadAtTempo (*proc, *host, 120.0);
    const auto snap = proc->engine().snapshot();
    const tt::Buffer mix = snap->current()->mix;

    // The host changes its rate: the loop that is there is made again in prepareToPlay.
    host.reset();
    proc->setPlayConfigDetails (0, 2, 44100.0, kBlock);
    proc->prepareToPlay (44100.0, kBlock);
    host = std::make_unique<Host> (*proc, 44100.0);

    const std::size_t n = static_cast<std::size_t> (snap->S.bars) * 88200u;   // bars * 4 quarters at 120 bpm, 44.1 kHz
    const auto made = audio::LoopFeed::makeBuffer ({ mix, 120.0, snap->S.bars, snap->loopGeneration, false }, 44100.0);
    REQUIRE (made->mono.size() == n);
    REQUIRE (made->bars == snap->S.bars);

    host->locate (120.0, 0.0);
    host->head.playing = true;
    host->run (blocksFor (n * 2 + n / 4));
    REQUIRE (host->notFinite == 0);
    REQUIRE (host->channelsDiffer == 0);
    REQUIRE_FALSE (allZero (host->out));
    // The same samples again every n samples, and they are the resampled loop: the end runs into the start.
    REQUIRE (firstDifference (host->out, 0, made->mono, 0, host->out.size()) == -1);

    // The resampled loop is the loop: its level is the same, it is not shifted.
    double e48 = 0.0, e44 = 0.0;
    for (float v : *mix) e48 += static_cast<double> (v) * v;
    for (float v : made->mono) e44 += static_cast<double> (v) * v;
    const double rms48 = std::sqrt (e48 / static_cast<double> (mix->size()));
    const double rms44 = std::sqrt (e44 / static_cast<double> (n));
    REQUIRE (rms48 > 0.0);
    REQUIRE (std::fabs (rms44 / rms48 - 1.0) < 0.05);

    // And back: at 48 kHz the output is the mix itself again.
    host.reset();
    proc->setPlayConfigDetails (0, 2, 48000.0, kBlock);
    proc->prepareToPlay (48000.0, kBlock);
    host = std::make_unique<Host> (*proc, 48000.0);
    host->locate (120.0, 0.0);
    host->head.playing = true;
    host->run (64);
    REQUIRE (firstDifference (host->out, 0, *mix, 0, host->out.size()) == -1);
}

TEST_CASE ("resample: a loop of sines keeps its shape, also across the wrap", "[plugin][sync]")
{
    // Whole numbers of periods in 2 s at 48 kHz, so the loop is endless without a step.
    constexpr double kPi = 3.14159265358979323846;
    constexpr std::size_t nIn = 96000;
    const double freqs[] = { 110.0, 1000.0, 5000.0 };
    const auto signal = [&freqs] (double seconds)
    {
        double v = 0.0;
        for (double f : freqs) v += 0.3 * std::sin (2.0 * kPi * f * seconds + 0.5);
        return v;
    };
    std::vector<float> in (nIn);
    for (std::size_t i = 0; i < nIn; ++i) in[i] = static_cast<float> (signal (static_cast<double> (i) / 48000.0));

    for (const double rate : { 44100.0, 88200.0, 96000.0, 32000.0 })
    {
        const std::size_t nOut = static_cast<std::size_t> (std::llround (2.0 * rate));
        const std::vector<float> out = audio::resampleLoop (in, nOut);
        REQUIRE (out.size() == nOut);
        double worst = 0.0;
        for (std::size_t i = 0; i < nOut; ++i)
            worst = std::max (worst, std::fabs (out[i] - signal (static_cast<double> (i) / rate)));
        INFO ("rate " << rate << " worst " << worst);
        REQUIRE (worst < 0.01);
    }

    // The same length: the samples as they are. Nothing in: nothing out.
    REQUIRE (audio::resampleLoop (in, nIn) == in);
    REQUIRE (audio::resampleLoop ({}, 100).empty());
    REQUIRE (audio::resampleLoop (in, 0).empty());

    // A one-off sound: silence around it, the length follows the rates, the start stays the start.
    std::vector<float> click (4800, 0.0f);
    for (std::size_t i = 0; i < click.size(); ++i)
        click[i] = static_cast<float> (0.5 * std::sin (2.0 * kPi * 1000.0 * static_cast<double> (i) / 48000.0)
                                       * std::sin (kPi * static_cast<double> (i) / 4800.0));
    const std::vector<float> shot = audio::resampleShot (click, 48000.0, 44100.0);
    REQUIRE (shot.size() == 4410u);
    double worst = 0.0;
    for (std::size_t i = 0; i < shot.size(); ++i)
    {
        const double t = static_cast<double> (i) / 44100.0;
        worst = std::max (worst, std::fabs (shot[i] - 0.5 * std::sin (2.0 * kPi * 1000.0 * t) * std::sin (kPi * t / 0.1)));
    }
    INFO ("shot worst " << worst);
    REQUIRE (worst < 0.01);
    REQUIRE (audio::resampleShot (click, 48000.0, 48000.0) == click);
    REQUIRE (audio::resampleShot ({}, 48000.0, 44100.0).empty());
}

TEST_CASE ("tempo watch: the first tempo at once, a new one when it rests, a moving one now and then", "[plugin][sync]")
{
    using audio::TempoWatch;
    TempoWatch w;
    REQUIRE_FALSE (w.tick (TempoWatch::kNotYet).has_value());       // no block yet

    auto first = w.tick (120.0);
    REQUIRE (first.has_value());
    REQUIRE (first->has_value());
    REQUIRE (**first == 120.0);
    for (int i = 0; i < 20; ++i) REQUIRE_FALSE (w.tick (120.0).has_value());
    REQUIRE_FALSE (w.tick (120.0 + 1.0e-9).has_value());            // noise is no change

    // A new tempo rests for kRestTicks ticks; a look back at the old one starts the count again.
    REQUIRE_FALSE (w.tick (100.0).has_value());
    REQUIRE_FALSE (w.tick (100.0).has_value());
    REQUIRE_FALSE (w.tick (120.0).has_value());
    for (int i = 0; i < TempoWatch::kRestTicks - 1; ++i) REQUIRE_FALSE (w.tick (100.0).has_value());
    auto second = w.tick (100.0);
    REQUIRE (second.has_value());
    REQUIRE (**second == 100.0);

    // A ramp never rests: it is sent every kMaxTicks ticks.
    int sent = 0;
    double last = 0.0;
    for (int i = 1; i <= 3 * TempoWatch::kMaxTicks; ++i)
        if (const auto s = w.tick (100.0 + i))
        {
            ++sent;
            last = **s;
        }
    REQUIRE (sent == 3);
    REQUIRE (last == 100.0 + 3 * TempoWatch::kMaxTicks);

    // No host tempo any more: said once, after the rest.
    for (int i = 0; i < TempoWatch::kRestTicks - 1; ++i) REQUIRE_FALSE (w.tick (TempoWatch::kNoHost).has_value());
    auto none = w.tick (TempoWatch::kNoHost);
    REQUIRE (none.has_value());
    REQUIRE_FALSE (none->has_value());
    REQUIRE_FALSE (w.tick (TempoWatch::kNoHost).has_value());

    // A processor without a host says "no host" first.
    TempoWatch alone;
    auto start = alone.tick (TempoWatch::kNoHost);
    REQUIRE (start.has_value());
    REQUIRE_FALSE (start->has_value());
}

TEST_CASE ("resample: a mix within full scale stays within it at any rate", "[plugin][sync]")
{
    // Samples of +1 and -1 in turn with a step: between them the smooth curve swings well over 1.
    std::vector<float> in (4800);
    for (std::size_t i = 0; i < in.size(); ++i)
        in[i] = (i / 3) % 2 == 0 ? 1.0f : -1.0f;
    const auto peakOf = [] (const std::vector<float>& v)
    {
        float p = 0.0f;
        for (const float x : v) p = std::max (p, std::fabs (x));
        return p;
    };
    const auto loop96 = tt::plugin::audio::resampleLoop (in, in.size() * 2);
    const auto loop44 = tt::plugin::audio::resampleLoop (in, in.size() * 441 / 480);
    const auto shot96 = tt::plugin::audio::resampleShot (in, 48000.0, 96000.0);
    REQUIRE (peakOf (loop96) <= 1.0f);
    REQUIRE (peakOf (loop96) > 0.9f);
    REQUIRE (peakOf (loop44) <= 1.0f);
    REQUIRE (peakOf (shot96) <= 1.0f);
    REQUIRE (peakOf (shot96) > 0.9f);
}

TEST_CASE_METHOD (PluginTestFixture, "processor sync: sync off, the host is not heard; saved with the project", "[plugin][sync]")
{
    auto proc = makeProcessor (48000.0, kBlock, 2);
    Host host (*proc, 48000.0);
    loadAtTempo (*proc, host, 120.0);

    proc->engine().post (cmd::SetSync { false });
    settle (*proc);
    REQUIRE_FALSE (proc->engine().snapshot()->hostSync);
    REQUIRE_FALSE (proc->engine().snapshot()->hostTempo);
    REQUIRE_FALSE (proc->engine().playView().hostSync.load());

    // The host plays at 140: no sound (the play button is off) and its tempo is not taken.
    host.locate (140.0, 0.0);
    host.head.playing = true;
    host.run (100, true);
    settle (*proc);
    REQUIRE (allZero (host.out));
    REQUIRE (proc->engine().snapshot()->S.bpm == 120.0);

    // The own tempo and the own play button.
    proc->engine().post (cmd::SetParam { Param::bpm, 100.0 });
    proc->engine().post (cmd::Play { true });
    settle (*proc);
    host.out.clear();
    host.run (200, true);
    settle (*proc);
    REQUIRE_FALSE (allZero (host.out));
    REQUIRE (proc->engine().snapshot()->playWanted);      // the playing host does not take the button away
    REQUIRE (proc->engine().snapshot()->S.bpm == 100.0);

    // Saved off, loads off.
    juce::MemoryBlock saved;
    proc->getStateInformation (saved);
    auto other = makeProcessor (48000.0, kBlock, 2);
    other->setStateInformation (saved.getData(), static_cast<int> (saved.getSize()));
    settle (*other);
    REQUIRE_FALSE (other->engine().snapshot()->hostSync);
    REQUIRE_FALSE (other->engine().playView().hostSync.load());

    // On again: the host leads.
    proc->engine().post (cmd::Play { false });
    proc->engine().post (cmd::SetSync { true });
    settle (*proc);
    host.run (2, true);
    host.run (2, true);
    settle (*proc);
    REQUIRE (proc->engine().snapshot()->hostSync);
    REQUIRE (proc->engine().snapshot()->hostTempo);
    REQUIRE (proc->engine().snapshot()->S.bpm == 140.0);

    // Saved on: loads on (and the project has no mark of it).
    proc->getStateInformation (saved);
    auto third = makeProcessor (48000.0, kBlock, 2);
    third->setStateInformation (saved.getData(), static_cast<int> (saved.getSize()));
    settle (*third);
    REQUIRE (third->engine().snapshot()->hostSync);
}
