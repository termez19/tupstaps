// FxLayer and FxLogic (proto/index.html:804-946): which hits fired between two phases (a step, the wrap of the loop, a
// step back), what one hit draws by lane, the shake rules, the morph, and the layer itself on a real editor with a manual
// clock: the effect stands in the column of the hit and in the row of its lane, reduced motion keeps only flashes and
// beams, never more than 450 particles.
#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <juce_gui_basics/juce_gui_basics.h>

#include "core/pattern.h"
#include "core/tables.h"
#include "plugin/engine/Engine.h"
#include "plugin/ui/Editor.h"
#include "plugin/ui/FxLayer.h"
#include "plugin/ui/FxLogic.h"
#include "plugin/ui/MotionPrefs.h"
#include "plugin/ui/StageGeom.h"
#include "plugin/ui/Theme.h"
#include "tests/plugin/PluginTestSupport.h"

using namespace tt::plugin;
using namespace tt::plugin::ui;
using Catch::Approx;
using tt::test::plugin_support::makeProcessor;
using tt::test::plugin_support::PluginTestFixture;
namespace fl = tt::plugin::ui::fxlogic;
namespace sg = tt::plugin::ui::stage;

namespace
{
constexpr std::array<bool, tt::kLanes> kAllPlay { true, true, true, true, true };

tt::Hit hitAt (double t, int slice = 0)
{
    tt::Hit h;
    h.t = t;
    h.slice = slice;
    h.gain = 0.8;
    return h;
}

// A pattern of 2 s: lane 0 has hits at 0.5, 1.0, 1.9 (and 2.5, which is 0.5 in the next lap), lane 1 one at 0.0.
tt::Pattern makePattern()
{
    tt::Pattern p;
    p.steps = 16;
    p.sd = 0.125;
    p.dur = 2.0;
    p.lanes[0].hits = { hitAt (0.5), hitAt (1.0), hitAt (1.9), hitAt (2.5) };
    p.lanes[1].hits = { hitAt (0.0) };
    return p;
}

std::vector<fl::HitRef> fired (const tt::Pattern& p, double prev, double t, std::array<bool, tt::kLanes> playing = kAllPlay)
{
    return fl::firedHits (p, playing, prev, t);
}
} // namespace

// ---- FxLogic ---------------------------------------------------------------------------------------------------

TEST_CASE ("fx logic: a step forward fires the hits after the old phase up to and with the new one", "[plugin][fx]")
{
    const auto p = makePattern();
    REQUIRE (fired (p, 0.4, 0.6) == std::vector<fl::HitRef> { { 0, 0 }, { 0, 3 } });   // 0.5 and 2.5 (= 0.5 in the next lap)
    REQUIRE (fired (p, 0.5, 1.0) == std::vector<fl::HitRef> { { 0, 1 } });             // the old phase is out, the new one is in
    REQUIRE (fired (p, 0.1, 0.4).empty());
    REQUIRE (fired (p, -1.0, 0.6).empty());                                            // the first frame: nothing passed
}

TEST_CASE ("fx logic: over the wrap of the loop the hits at the end and at the start fire", "[plugin][fx]")
{
    const auto p = makePattern();
    // 1.8 -> 2.0|0.0 -> 0.1: the hit at 1.9, and the hit at 0.0 of lane 1
    REQUIRE (fired (p, 1.8, 0.1) == std::vector<fl::HitRef> { { 0, 2 }, { 1, 0 } });
    REQUIRE_FALSE (fl::isBackStep (1.8, 0.1, p.dur));   // a wrap is not a step back
}

TEST_CASE ("fx logic: a small step back fires nothing and keeps the old phase", "[plugin][fx]")
{
    const auto p = makePattern();
    REQUIRE (fl::isBackStep (1.0, 0.9, p.dur));
    REQUIRE (fired (p, 1.0, 0.9).empty());
    REQUIRE (fl::nextPrev (1.0, 0.9, true) == Approx (1.0));
    REQUIRE (fl::nextPrev (1.0, 1.1, false) == Approx (1.1));
    REQUIRE_FALSE (fl::isBackStep (-1.0, 0.9, p.dur));
    // The wrap is a "back" of nearly the whole loop: it is not a step back
    REQUIRE_FALSE (fl::isBackStep (1.95, 0.05, p.dur));
}

TEST_CASE ("fx logic: muted lanes and hits without a slice do not fire", "[plugin][fx]")
{
    auto p = makePattern();
    p.lanes[0].hits[0].slice = -1;
    auto playing = kAllPlay;
    playing[1] = false;
    REQUIRE (fl::firedHits (p, playing, 0.4, 0.6) == std::vector<fl::HitRef> { { 0, 3 } });
    REQUIRE (fl::firedHits (p, playing, 1.8, 0.1) == std::vector<fl::HitRef> { { 0, 2 } });
}

TEST_CASE ("fx logic: the effect of a hit by lane", "[plugin][fx]")
{
    fl::Rng rng (1);
    const auto fx = [&] (int lane, int roll = 0, int sub = 0, bool reduced = false)
    {
        fl::HitIn in;
        in.lane = lane;
        in.x = 400.0;
        in.gain = 0.9;
        in.roll = roll;
        in.sub = sub;
        return fl::hitFx (in, reduced, rng);
    };
    const int expected[] { 6, 5, 3, 0, 2 };   // tups dust, taps sparks, percs sparks, tones a tick, texture hazes
    for (int lane = 0; lane < tt::kLanes; ++lane)
    {
        const auto f = fx (lane);
        INFO ("lane " << lane);
        REQUIRE_FALSE (f.late);
        REQUIRE (f.nParts == expected[lane]);
        REQUIRE (f.hasTick == (lane == 3));
        REQUIRE (f.flash.life == Approx (0.24f));      // the flash lives 0.24 s, the beam 0.32 s
        REQUIRE (f.hasBeam);
        REQUIRE (f.beam.life == Approx (0.32f));
        REQUIRE (f.beam.alpha == Approx (0.2f + 0.35f * 0.9f));
        // born in the column of the hit and inside the row of its lane, and it does not travel far
        const float top = static_cast<float> (sg::laneY (lane)), bottom = top + static_cast<float> (sg::LH);
        REQUIRE (f.flash.x == Approx (400.0f));
        REQUIRE (f.flash.y == Approx (static_cast<float> (sg::laneMidY (lane))));
        for (int i = 0; i < f.nParts; ++i)
        {
            const auto& p = f.parts[static_cast<std::size_t> (i)];
            REQUIRE (std::abs (p.x - 400.0f) <= 4.5f);
            REQUIRE (p.y >= top);
            REQUIRE (p.y <= bottom);
            REQUIRE (p.life >= 0.12f);
            REQUIRE (p.life <= 0.34f);
            REQUIRE (p.soft == (lane == 4));
        }
        if (f.hasTick)
        {
            REQUIRE (f.tick.y >= top);
            REQUIRE (f.tick.y <= bottom);
            REQUIRE (f.tick.life == Approx (0.26f));
        }
    }
}

TEST_CASE ("fx logic: the tick of a tone stands higher for a higher note", "[plugin][fx]")
{
    REQUIRE (fl::tickLevel (110.0, 1.0, 0.0) == Approx (0.0));
    REQUIRE (fl::tickLevel (1760.0, 1.0, 0.0) == Approx (1.0));
    REQUIRE (fl::tickLevel (440.0, 1.0, 0.0) == Approx (0.5));
    REQUIRE (fl::tickLevel (0.0, 1.0, 0.0) == Approx (0.5));        // no pitch known: 440 Hz
    REQUIRE (fl::tickLevel (440.0, 2.0, 0.0) == Approx (0.75));     // the rate counts
    REQUIRE (fl::tickLevel (440.0, 1.0, 12.0) == Approx (0.75));    // and the pitch of the lane
    REQUIRE (fl::tickLevel (20.0, 1.0, 0.0) == Approx (0.0));       // clamped
    REQUIRE (fl::tickLevel (9000.0, 1.0, 0.0) == Approx (1.0));

    fl::Rng rng (2);
    fl::HitIn lo, hi;
    lo.lane = hi.lane = 3;
    lo.f0 = 150;
    hi.f0 = 1200;
    REQUIRE (fl::hitFx (hi, false, rng).tick.y < fl::hitFx (lo, false, rng).tick.y);
}

TEST_CASE ("fx logic: the late notes of a roll and a triplet get a small flash and one spark at most", "[plugin][fx]")
{
    fl::Rng rng (3);
    const auto fx = [&] (int roll, int sub, bool reduced = false)
    {
        fl::HitIn in;
        in.lane = 1;
        in.x = 300;
        in.gain = 1.0;
        in.roll = roll;
        in.sub = sub;
        return fl::hitFx (in, reduced, rng);
    };
    REQUIRE_FALSE (fl::isLateNote (0, 0));
    REQUIRE_FALSE (fl::isLateNote (1, 0));   // the first note of a roll is a hit like any other
    REQUIRE_FALSE (fl::isLateNote (0, 1));   // a note on a 16th line is too
    REQUIRE (fl::isLateNote (2, 0));
    REQUIRE (fl::isLateNote (0, 2));

    const auto even = fx (2, 0), odd = fx (3, 0), tri = fx (0, 2);
    REQUIRE (even.late);
    REQUIRE_FALSE (even.hasBeam);
    REQUIRE (even.nParts == 0);
    REQUIRE (even.flash.life == Approx (0.14f));
    REQUIRE (odd.nParts == 1);
    REQUIRE (tri.nParts == 1);
    REQUIRE (tri.flash.life == Approx (0.18f));
    REQUIRE (tri.flash.gain == Approx (0.85f));
    // reduced: the flash stays, the spark goes
    REQUIRE (fx (3, 0, true).nParts == 0);
    REQUIRE (fx (0, 2, true).flash.life == Approx (0.18f));
}

TEST_CASE ("fx logic: reduced motion keeps the flash and the beam and nothing else", "[plugin][fx]")
{
    fl::Rng rng (4);
    for (int lane = 0; lane < tt::kLanes; ++lane)
    {
        fl::HitIn in;
        in.lane = lane;
        in.x = 500;
        in.gain = 1.0;
        const auto f = fl::hitFx (in, true, rng);
        REQUIRE (f.nParts == 0);
        REQUIRE_FALSE (f.hasTick);
        REQUIRE (f.flash.life == Approx (0.24f));
        REQUIRE (f.hasBeam);
    }
}

TEST_CASE ("fx logic: the shake threshold, size, length and the repeat rule", "[plugin][fx]")
{
    fl::ShakeState st;
    REQUIRE_FALSE (fl::shakeDecide (st, 0.29, 0.1, 1000.0).has_value());       // under 0.3
    REQUIRE_FALSE (fl::shakeDecide (st, 0.0, 0.1, 1000.0).has_value());

    const auto first = fl::shakeDecide (st, 0.5, 0.2, 1000.0);                 // exactly the page's numbers
    REQUIRE (first.has_value());
    REQUIRE (first->amp == Approx (0.8 + 2.8 * 0.5));
    REQUIRE (first->durMs == Approx (85.0 + 45.0 * 0.5));
    REQUIRE (fl::shakeDecide (st, 0.3, 0.2, 1000.0 + 299.0).has_value() == false);   // sd 0.2 s: 300 ms of quiet (1.5 steps)
    REQUIRE (fl::shakeDecide (st, 0.6, 0.2, 1000.0 + 100.0).has_value() == false);   // 0.6 < 0.5 * 1.3
    REQUIRE (fl::shakeDecide (st, 0.66, 0.2, 1000.0 + 100.0).has_value());           // a clearly stronger hit shakes at once
    REQUIRE (fl::shakeDecide (st, 0.4, 0.2, 1100.0 + 300.0).has_value());            // after the quiet time any hit over 0.3 shakes

    // A fast pattern: the quiet time is at least 160 ms
    fl::ShakeState fast;
    REQUIRE (fl::shakeDecide (fast, 0.5, 0.05, 0.0).has_value());
    REQUIRE_FALSE (fl::shakeDecide (fast, 0.5, 0.05, 159.0).has_value());
    REQUIRE (fl::shakeDecide (fast, 0.5, 0.05, 160.0).has_value());
}

TEST_CASE ("fx logic: the three keyframes of the shake", "[plugin][fx]")
{
    const auto a = fl::shakeOffsetAt (2.0, 0.0), b = fl::shakeOffsetAt (2.0, 0.5), c = fl::shakeOffsetAt (2.0, 1.0);
    REQUIRE (a.x == Approx (2.0));
    REQUIRE (a.y == Approx (-1.2));
    REQUIRE (b.x == Approx (-1.4));
    REQUIRE (b.y == Approx (0.8));
    REQUIRE (c.x == Approx (0.0));
    REQUIRE (c.y == Approx (0.0));
}

TEST_CASE ("fx logic: the ghost fades, the blur stays out of reduced motion, the scan sweeps", "[plugin][fx]")
{
    const auto g0 = fl::ghostAt (0.0, 0.0, false);
    REQUIRE (g0.alpha == Approx (1.0f));
    REQUIRE (g0.blur == Approx (0.0f));
    const auto g1 = fl::ghostAt (200.0, 0.6, false);
    REQUIRE (g1.alpha == Approx (0.4f));
    REQUIRE (g1.blur == Approx (0.6f));
    REQUIRE (fl::ghostAt (200.0, 0.6, true).blur == Approx (0.0f));    // a plain fade
    REQUIRE (fl::ghostAt (200.0, 0.6, true).alpha == Approx (0.4f));
    REQUIRE (fl::ghostAt (420.0, 1.0, false).alpha == Approx (0.0f));

    REQUIRE (fl::scanAt (0.0).x == Approx (sg::TL));
    REQUIRE (fl::scanAt (1.0).x == Approx (sg::TR));
    REQUIRE (fl::scanAt (0.5).x > sg::TL + 0.5 * sg::TW);   // quick first
    REQUIRE (fl::scanAt (0.0).alpha == Approx (0.5f));
    REQUIRE (fl::scanAt (1.0).alpha == Approx (0.0f));

    REQUIRE (fl::rainX (false, 1.0, 2.0) == Approx (sg::TL));               // stopped: the left edge
    REQUIRE (fl::rainX (true, 1.0, 2.0) == Approx (sg::TL + 0.5 * sg::TW));
    REQUIRE (fl::rainDelay (3) == Approx (-0.12));
}

TEST_CASE ("fx logic: the random numbers repeat for the same seed", "[plugin][fx]")
{
    fl::Rng a (42), b (42), c (43);
    bool differs = false;
    for (int i = 0; i < 50; ++i)
    {
        const float x = a.next();
        REQUIRE (x >= 0.0f);
        REQUIRE (x < 1.0f);
        REQUIRE (x == b.next());
        differs = differs || x != c.next();
    }
    REQUIRE (differs);
}

// ---- the layer on a real editor ------------------------------------------------------------------------------------

namespace
{
struct Rig
{
    Rig() : engine (Engine::Mode::Inline, 7)
    {
        setMotionReducedForTest (false);
        engine.post (cmd::Demo { "kitchen" });
        proc = makeProcessor();
        editor = std::make_unique<Editor> (*proc, engine);
        editor->animator().setManualClock (true);
        editor->setSize (frame::w, frame::h);
    }
    ~Rig()
    {
        editor.reset();
        setMotionReducedForTest (std::nullopt);
    }

    UiContext& ctx() { return editor->context(); }
    FxLayer& fx() { return editor->fxLayer(); }
    const tt::Products& products() { return *ctx().snap().current(); }
    void tick (double ms) { editor->animator().tickForTest (ms); }
    // Frames of 16 ms for `ms` (a frame older than 50 ms counts as 50: the page's dt limit).
    void run (double ms)
    {
        for (double t = 0.0; t < ms; t += 16.0)
            tick (16.0);
    }

    void paintFx()
    {
        juce::Image img (juce::Image::ARGB, 1240, 392, true);
        juce::Graphics g (img);
        fx().paintEntireComponent (g, false);
    }

    // The loop plays and the playhead stands at `seconds` into the loop (no lag).
    void playhead (double seconds)
    {
        auto& view = engine.playView();
        view.lagSeconds.store (0.0f);
        view.phase.store (static_cast<float> (seconds / products().pat.dur));
        if (! view.playing.load())
        {
            view.playing.store (true);
            ctx().pollPlaying();
        }
    }
    void stop()
    {
        engine.playView().playing.store (false);
        ctx().pollPlaying();
    }

    // A normal hit (no roll, no triplet note) of the lane inside the loop: its lane, index and time.
    struct Pick
    {
        int lane = -1, index = -1;
        double t = 0;
    };
    Pick pickAny (int wantLane)
    {
        const auto& pat = products().pat;
        const auto& hits = pat.lanes[static_cast<std::size_t> (wantLane)].hits;
        for (int i = 0; i < static_cast<int> (hits.size()); ++i)
        {
            const auto& h = hits[static_cast<std::size_t> (i)];
            const double ht = fl::hitTime (h.t, pat.dur);
            if (h.slice >= 0 && h.roll == 0 && h.sub == 0 && ht >= 0.1 && ht <= pat.dur - 0.1)
                return { wantLane, i, ht };
        }
        return {};
    }

    // The hits the playhead passes in playOver (the other lanes may play at the same moment).
    std::vector<fl::HitRef> passed (const Pick& p)
    {
        return fl::firedHits (products().pat, fl::lanesPlaying (ctx().snap().S, products().pools), p.t - 0.01, p.t + 0.005);
    }

    // The playhead runs over the hit: one frame just before it, one just after.
    void playOver (const Pick& p)
    {
        playhead (p.t - 0.01);
        tick (16.0);
        playhead (p.t + 0.005);
        tick (16.0);
    }

    Engine engine;
    std::unique_ptr<Processor> proc;
    std::unique_ptr<Editor> editor;
};
} // namespace

TEST_CASE_METHOD (PluginTestFixture, "fx layer: every hit lights up in its own column and its own lane row", "[plugin][fx]")
{
    Rig rig;
    const int expectedParts[] { 6, 5, 3, 0, 2 };
    int tested = 0;
    for (int lane = 0; lane < tt::kLanes; ++lane)
    {
        const auto pick = rig.pickAny (lane);
        if (pick.lane < 0)
            continue;   // the demo beat has no plain hit in this lane
        ++tested;
        INFO ("lane " << lane);
        std::vector<int> heard;
        Connections subs;
        subs += rig.ctx().onHit.connect ([&] (int l, float) { heard.push_back (l); });

        const auto& pat = rig.products().pat;
        const auto refs = rig.passed (pick);
        REQUIRE_FALSE (refs.empty());
        int plain = 0, late = 0, plainParts = 0, ticks = 0;
        std::vector<int> plainLanes;
        for (const auto& r : refs)
        {
            const auto& h = pat.lanes[static_cast<std::size_t> (r.lane)].hits[static_cast<std::size_t> (r.index)];
            if (fl::isLateNote (h.roll, h.sub))
                ++late;
            else
            {
                ++plain;
                plainParts += expectedParts[r.lane];
                ticks += r.lane == 3 ? 1 : 0;
                plainLanes.push_back (r.lane);
            }
        }

        rig.stop();
        rig.run (700.0);   // whatever the earlier lane left is over
        rig.playOver (pick);

        const auto st = rig.fx().statsForTest();
        REQUIRE (st.flashes == static_cast<int> (refs.size()));   // a flash for every hit, a beam for every plain one
        REQUIRE (st.beams == plain);
        REQUIRE (st.particles >= plainParts);
        REQUIRE (st.particles <= plainParts + late);
        REQUIRE (st.ticks == ticks);
        REQUIRE (heard == plainLanes);   // MixPanel and Logo hear the plain hits
        for (const auto& p : rig.fx().particlesForTest())
        {
            bool inAnyRow = false, nearAnyColumn = false;
            for (const auto& r : refs)
            {
                const auto& h = pat.lanes[static_cast<std::size_t> (r.lane)].hits[static_cast<std::size_t> (r.index)];
                inAnyRow = inAnyRow || (p.y >= sg::laneY (r.lane) - 8.0 && p.y <= sg::laneY (r.lane) + sg::LH + 3.0);
                nearAnyColumn = nearAnyColumn || std::abs (p.x - sg::hitMid (h, pat)) < 6.0;
            }
            REQUIRE (inAnyRow);
            REQUIRE (nearAnyColumn);
        }
        REQUIRE (rig.fx().firedForTest() >= tested);
    }
    REQUIRE (tested >= 3);
}

TEST_CASE_METHOD (PluginTestFixture, "fx layer: a hit is heard once, the effects die after a third of a second, the clock stops", "[plugin][fx]")
{
    Rig rig;
    REQUIRE_FALSE (rig.editor->animator().running());
    const auto pick = rig.pickAny (0).lane >= 0 ? rig.pickAny (0) : rig.pickAny (1);
    REQUIRE (pick.lane >= 0);
    rig.playOver (pick);
    REQUIRE (rig.fx().statsForTest().flashes >= 1);
    REQUIRE (rig.editor->animator().running());   // the loop plays

    rig.stop();   // the playhead stops: the frames go on only for what is alive
    REQUIRE (rig.editor->animator().running());
    rig.run (480.0);
    const auto st = rig.fx().statsForTest();
    REQUIRE (st.flashes == 0);
    REQUIRE (st.beams == 0);
    REQUIRE (st.particles == 0);
    REQUIRE (st.ticks == 0);
    REQUIRE_FALSE (st.shaking);
    REQUIRE_FALSE (rig.editor->animator().running());   // 0 frames when nothing moves
}

TEST_CASE_METHOD (PluginTestFixture, "fx layer: a step back and the wrap do not make the whole loop fire", "[plugin][fx]")
{
    Rig rig;
    const auto& pat = rig.products().pat;
    // the playhead runs through the whole loop with a step back in the middle
    rig.playhead (0.2);
    rig.tick (16.0);
    rig.playhead (pat.dur * 0.6);
    rig.tick (16.0);
    const int before = rig.fx().firedForTest();
    rig.playhead (pat.dur * 0.6 - 0.02);   // a small step back
    rig.tick (16.0);
    REQUIRE (rig.fx().firedForTest() == before);
    rig.playhead (pat.dur * 0.6 + 0.001);   // forward again: only what lies after the OLD phase
    rig.tick (16.0);
    REQUIRE (rig.fx().firedForTest() - before <= 2);
}

TEST_CASE_METHOD (PluginTestFixture, "fx layer: reduced motion keeps the flashes and the beams and nothing else", "[plugin][fx]")
{
    Rig rig;
    setMotionReducedForTest (true);
    std::vector<int> heard;
    std::vector<juce::Point<float>> shifts;
    Connections subs;
    subs += rig.ctx().onHit.connect ([&] (int l, float) { heard.push_back (l); });
    subs += rig.ctx().onStageShift.connect ([&] (juce::Point<float> p) { shifts.push_back (p); });

    int hits = 0;
    for (int lane = 0; lane < tt::kLanes; ++lane)
    {
        const auto pick = rig.pickAny (lane);
        if (pick.lane < 0)
            continue;
        ++hits;
        rig.stop();
        rig.run (700.0);
        rig.playOver (pick);
        const auto st = rig.fx().statsForTest();
        INFO ("lane " << lane);
        REQUIRE (st.flashes >= 1);
        REQUIRE (st.beams >= 1);
        REQUIRE (st.particles == 0);
        REQUIRE (st.ticks == 0);
        REQUIRE_FALSE (st.shaking);
    }
    REQUIRE (hits >= 3);
    REQUIRE (shifts.empty());   // no shake
    REQUIRE (heard.empty());    // the rows do not pop and the logo does not flash

    // the stroke does not sparkle either
    rig.ctx().emitStrokePoint ({ 300.0f, 100.0f }, juce::Colours::red);
    REQUIRE (rig.fx().statsForTest().particles == 0);
}

TEST_CASE_METHOD (PluginTestFixture, "fx layer: there are never more than 450 particles", "[plugin][fx]")
{
    Rig rig;
    for (int i = 0; i < 400; ++i)   // 800 sparks asked for
        rig.ctx().emitStrokePoint ({ 100.0f + static_cast<float> (i), 100.0f }, juce::Colours::lime);
    REQUIRE (rig.fx().statsForTest().particles == fl::kMaxParticles);
    REQUIRE (rig.editor->animator().running());
    rig.tick (16.0);
    REQUIRE (rig.fx().statsForTest().particles <= fl::kMaxParticles);
    rig.run (700.0);
    REQUIRE (rig.fx().statsForTest().particles == 0);   // they live 0.35-0.55 s
    REQUIRE_FALSE (rig.editor->animator().running());
}

TEST_CASE_METHOD (PluginTestFixture, "fx layer: a hit that thumps shakes the stage and the stage comes back", "[plugin][fx]")
{
    Rig rig;
    // a hit that thumps: the demo beat in some style has one (tt::thump >= 0.3)
    std::optional<Rig::Pick> pick;
    for (const auto& def : tt::styles())
    {
        rig.ctx().post (cmd::SetStyle { def.name });
        const auto& snap = rig.ctx().snap();
        const auto playing = fl::lanesPlaying (snap.S, rig.products().pools);
        for (int lane = 0; lane < tt::kLanes && ! pick; ++lane)
        {
            const auto& hits = rig.products().pat.lanes[static_cast<std::size_t> (lane)].hits;
            for (int i = 0; i < static_cast<int> (hits.size()) && ! pick; ++i)
            {
                const auto& h = hits[static_cast<std::size_t> (i)];
                const double ht = fl::hitTime (h.t, rig.products().pat.dur);
                if (playing[static_cast<std::size_t> (lane)] && ht > 0.1 && tt::thump (h, lane, snap.S, *snap.slices) >= fl::kShakeMin)
                    pick = Rig::Pick { lane, i, ht };
            }
        }
        if (pick)
            break;
    }
    REQUIRE (pick.has_value());

    std::vector<juce::Point<float>> shifts;
    Connections subs;
    subs += rig.ctx().onStageShift.connect ([&] (juce::Point<float> p) { shifts.push_back (p); });
    rig.run (700.0);
    rig.playOver (*pick);
    REQUIRE (rig.fx().statsForTest().shaking);
    REQUIRE_FALSE (shifts.empty());
    REQUIRE ((std::abs (shifts.front().x) > 0.0f || std::abs (shifts.front().y) > 0.0f));
    REQUIRE (std::abs (shifts.front().x) <= 0.8f + 2.8f + 0.01f);   // the biggest shake of the page: 3.6 px

    rig.stop();
    rig.run (320.0);   // 85 + 45 v ms is at most 130 ms
    REQUIRE_FALSE (rig.fx().statsForTest().shaking);
    REQUIRE (shifts.back().isOrigin());
    REQUIRE (rig.ctx().stageShift().isOrigin());
}

TEST_CASE_METHOD (PluginTestFixture, "fx layer: a new beat fades the old picture out with a light sweep", "[plugin][fx]")
{
    Rig rig;
    rig.paintFx();   // the layer takes the picture of the stage as it is
    REQUIRE (rig.fx().hasPictureForTest());
    rig.tick (300.0);
    REQUIRE_FALSE (rig.fx().statsForTest().ghost);

    rig.ctx().post (cmd::Dice { DiceKind::groove });   // a new beat: morph()
    auto st = rig.fx().statsForTest();
    REQUIRE (st.ghost);
    REQUIRE (st.scan);
    REQUIRE (rig.fx().ghostAlphaForTest() == Approx (1.0f));
    rig.tick (16.0);
    rig.paintFx();   // the ghost and the sweep are drawn without a failure
    rig.run (200.0);
    const float mid = rig.fx().ghostAlphaForTest();
    REQUIRE (mid > 0.0f);
    REQUIRE (mid < 1.0f);
    rig.run (200.0);
    REQUIRE (rig.fx().statsForTest().scan == false);   // 0.38 s
    rig.run (100.0);
    st = rig.fx().statsForTest();
    REQUIRE_FALSE (st.ghost);   // 420 ms
    REQUIRE (rig.fx().ghostAlphaForTest() == Approx (0.0f));
}

TEST_CASE_METHOD (PluginTestFixture, "fx layer: reduced motion turns the morph into a plain fade", "[plugin][fx]")
{
    Rig rig;
    setMotionReducedForTest (true);
    rig.paintFx();
    rig.tick (300.0);
    rig.ctx().post (cmd::Dice { DiceKind::groove });
    const auto st = rig.fx().statsForTest();
    REQUIRE (st.ghost);          // the old picture still fades
    REQUIRE_FALSE (st.scan);     // no light sweep
    rig.tick (16.0);
    rig.paintFx();
    rig.run (500.0);
    REQUIRE_FALSE (rig.fx().statsForTest().ghost);
}

TEST_CASE_METHOD (PluginTestFixture, "fx layer: a drag of a slider is not a morph, a new source blinks the lanes", "[plugin][fx]")
{
    Rig rig;
    rig.paintFx();
    rig.tick (300.0);
    rig.ctx().beginGesture();
    rig.ctx().post (cmd::SetParam { Param::swing, 0.5 });
    rig.ctx().endGesture();
    REQUIRE_FALSE (rig.fx().statsForTest().ghost);
    REQUIRE (rig.fx().statsForTest().flashes == 0);

    rig.ctx().post (cmd::Demo { "junk drawer" });   // a new source: the old picture fades and the lanes blink (rain)
    const auto st = rig.fx().statsForTest();
    REQUIRE (st.ghost);
    REQUIRE (st.flashes >= 1);
    REQUIRE (st.flashes <= tt::kLanes);

    // reduced motion: no blink
    rig.run (700.0);
    setMotionReducedForTest (true);
    rig.ctx().post (cmd::Demo { "kitchen" });
    REQUIRE (rig.fx().statsForTest().flashes == 0);
}

TEST_CASE_METHOD (PluginTestFixture, "fx layer: the layer takes no mouse", "[plugin][fx]")
{
    Rig rig;
    REQUIRE_FALSE (rig.fx().hitTest (100, 100));
    REQUIRE (rig.fx().zone() == rig.fx().getLocalBounds());
}
