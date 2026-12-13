// StepLayer: the mouse of the lane zone is played with the events JUCE would send. The engine is an Inline one (every command is
// done before post() returns), the demo is loaded. A click on a cell forces the step, Shift gives it back to the style, Alt hears
// it, a click on the name of a lane locks it; every action but the hearing is one undo step.
#include <memory>
#include <optional>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <juce_gui_basics/juce_gui_basics.h>

#include "plugin/engine/Engine.h"
#include "plugin/ui/Editor.h"
#include "plugin/ui/MotionPrefs.h"
#include "plugin/ui/Theme.h"
#include "plugin/ui/StageGeom.h"
#include "plugin/ui/StepLayer.h"
#include "tests/plugin/PluginTestSupport.h"

using namespace tt::plugin;
using namespace tt::plugin::ui;
using tt::test::plugin_support::makeProcessor;
using tt::test::plugin_support::PluginTestFixture;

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
    StepLayer& layer() { return editor->stepLayer(); }
    const UiSnapshot& snap() { return ctx().snap(); }
    int steps() { return snap().main->pat.steps; }
    int forced (int lane, int step) { return snap().S.forced[static_cast<std::size_t> (lane)][static_cast<std::size_t> (step)]; }

    bool on (int lane, int step)
    {
        const auto& ln = snap().main->pat.lanes[static_cast<std::size_t> (lane)];
        if (ln.on[static_cast<std::size_t> (step)] != 0)
            return true;
        for (const auto& h : ln.hits)
            if (h.s == step)
                return true;
        return false;
    }
    bool hasHit (int lane, int step)
    {
        for (const auto& h : snap().main->pat.lanes[static_cast<std::size_t> (lane)].hits)
            if (h.s == step)
                return true;
        return false;
    }
    // the first step of the lane that is off (want = false) or on (true)
    int firstStep (int lane, bool want)
    {
        for (int s = 0; s < steps(); ++s)
            if (on (lane, s) == want)
                return s;
        return -1;
    }
    // the first step with a hit
    int firstHit (int lane)
    {
        for (int s = 0; s < steps(); ++s)
            if (hasHit (lane, s))
                return s;
        return -1;
    }

    Engine engine;
    std::unique_ptr<Processor> proc;
    std::unique_ptr<Editor> editor;
};

juce::Point<float> cellCentre (int lane, int step, int steps)
{
    const double sw = stage::stepWidth (steps);
    return { static_cast<float> (stage::TL + (step + 0.5) * sw), static_cast<float> (stage::laneMidY (lane)) };
}
juce::Point<float> labelPoint (int lane)
{
    return { 30.0f, static_cast<float> (stage::laneMidY (lane)) };
}

struct Pointer
{
    explicit Pointer (juce::Component& comp) : c (comp) {}
    juce::Component& c;
    juce::Time t = juce::Time::getCurrentTime();

    juce::MouseEvent ev (juce::Point<float> p, int extra, int clicks = 1) const
    {
        return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), p,
                                 juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | extra), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c,
                                 t, p, t, clicks, false);
    }
    void move (juce::Point<float> p) { c.mouseMove (ev (p, 0)); }
    void click (juce::Point<float> p, int extra = 0)
    {
        c.mouseDown (ev (p, extra));
        c.mouseUp (ev (p, extra));
    }
    void shiftClick (juce::Point<float> p) { click (p, juce::ModifierKeys::shiftModifier); }
    void altClick (juce::Point<float> p) { click (p, juce::ModifierKeys::altModifier); }
};

juce::String readoutText (UiContext& ctx)
{
    juce::String t;
    for (const auto& run : ctx.readout())
        t << run.text;
    return t;
}
} // namespace

TEST_CASE_METHOD (PluginTestFixture, "steps: a click turns an off step on, the hit appears, a second click turns it off", "[plugin][steps]")
{
    Rig r;
    const int lane = 1;
    const int s = r.firstStep (lane, false);
    REQUIRE (s >= 0);
    REQUIRE (r.forced (lane, s) == -1);

    Pointer m (r.layer());
    m.click (cellCentre (lane, s, r.steps()));
    CHECK (r.forced (lane, s) == 1);
    CHECK (r.on (lane, s));
    CHECK (r.hasHit (lane, s));   // the hit is in the pattern

    m.click (cellCentre (lane, s, r.steps()));
    CHECK (r.forced (lane, s) == 0);
    CHECK_FALSE (r.on (lane, s));
}

TEST_CASE_METHOD (PluginTestFixture, "steps: a click on an on step turns it off and is one undo step", "[plugin][steps]")
{
    Rig r;
    const int lane = 0;
    const int s = r.firstStep (lane, true);
    REQUIRE (s >= 0);

    Pointer m (r.layer());
    m.click (cellCentre (lane, s, r.steps()));
    CHECK (r.forced (lane, s) == 0);
    CHECK_FALSE (r.on (lane, s));

    r.ctx().post (cmd::Undo {});
    CHECK (r.forced (lane, s) == -1);
    CHECK (r.on (lane, s));
}

TEST_CASE_METHOD (PluginTestFixture, "steps: Shift-click gives the step back to the style", "[plugin][steps]")
{
    Rig r;
    const int lane = 4;
    const int s = r.firstStep (lane, false);
    REQUIRE (s >= 0);
    const bool styleSays = r.on (lane, s);

    Pointer m (r.layer());
    m.click (cellCentre (lane, s, r.steps()));
    REQUIRE (r.forced (lane, s) == 1);
    m.shiftClick (cellCentre (lane, s, r.steps()));
    CHECK (r.forced (lane, s) == -1);
    CHECK (r.on (lane, s) == styleSays);

    // a free step: nothing to give back, no undo step, the message says so
    juce::String said;
    auto c = r.ctx().onMessage.connect ([&] (const juce::String& t) { said = t; });
    const auto gen = r.snap().generation;
    m.shiftClick (cellCentre (lane, s, r.steps()));
    CHECK (r.snap().generation == gen);
    CHECK (said.contains ("is free already"));

    // the shift-click that did change the step was its own undo step: one Undo brings the "yours: on" back
    r.ctx().post (cmd::Undo {});
    CHECK (r.forced (lane, s) == 1);
}

TEST_CASE_METHOD (PluginTestFixture, "steps: a click on the name of a lane locks it, another click frees it", "[plugin][steps]")
{
    Rig r;
    Pointer m (r.layer());
    REQUIRE_FALSE (r.snap().S.lanes[3].lock);
    juce::String said;
    auto c = r.ctx().onMessage.connect ([&] (const juce::String& t) { said = t; });

    m.click (labelPoint (3));
    CHECK (r.snap().S.lanes[3].lock);
    CHECK (said == "tones: locked, the dice leave it alone");
    for (int l : { 0, 1, 2, 4 })
        CHECK_FALSE (r.snap().S.lanes[static_cast<std::size_t> (l)].lock);

    r.ctx().post (cmd::Undo {});   // one undo step
    CHECK_FALSE (r.snap().S.lanes[3].lock);

    m.click (labelPoint (3));
    m.click (labelPoint (3));
    CHECK_FALSE (r.snap().S.lanes[3].lock);
    CHECK (said == "tones: free");
}

TEST_CASE_METHOD (PluginTestFixture, "steps: one lane does not touch the others", "[plugin][steps]")
{
    Rig r;
    const int s = r.firstStep (1, false);
    REQUIRE (s >= 0);
    std::vector<std::vector<uint8_t>> before;
    for (int l = 0; l < 5; ++l)
        before.push_back (r.snap().main->pat.lanes[static_cast<std::size_t> (l)].on);

    Pointer m (r.layer());
    m.click (cellCentre (1, s, r.steps()));
    m.click (labelPoint (1));
    REQUIRE (r.forced (1, s) == 1);
    for (int l = 0; l < 5; ++l)
    {
        if (l == 1)
            continue;
        for (int k = 0; k < r.steps(); ++k)
            CHECK (r.forced (l, k) == -1);
        CHECK (r.snap().main->pat.lanes[static_cast<std::size_t> (l)].on == before[static_cast<std::size_t> (l)]);
        CHECK_FALSE (r.snap().S.lanes[static_cast<std::size_t> (l)].lock);
    }
    CHECK (r.snap().S.lanes[1].lock);
}

TEST_CASE_METHOD (PluginTestFixture, "steps: Alt-click hears the hit of the step and changes nothing", "[plugin][steps]")
{
    Rig r;
    int shots = 0;
    r.engine.setShotSink ([&] (ShotData d)
                          {
                              CHECK ((d.data != nullptr && ! d.data->empty()));
                              ++shots;
                          });
    const int lane = 0;
    const int s = r.firstHit (lane);
    REQUIRE (s >= 0);
    const bool undoBefore = r.snap().canUndo;

    Pointer m (r.layer());
    m.altClick (cellCentre (lane, s, r.steps()));
    CHECK (shots == 1);
    CHECK (r.forced (lane, s) == -1);
    CHECK (r.snap().canUndo == undoBefore);   // no undo step

    const int empty = r.firstStep (lane, false);
    REQUIRE (empty >= 0);
    m.altClick (cellCentre (lane, empty, r.steps()));
    CHECK (shots == 1);   // a step with no hit is silent
}

TEST_CASE_METHOD (PluginTestFixture, "steps: the hover cell, the readout and the zone", "[plugin][steps]")
{
    Rig r;
    Pointer m (r.layer());
    const int lane = 1;
    const int s = r.firstStep (lane, false);
    REQUIRE (s >= 0);

    CHECK_FALSE (r.layer().hover().has_value());
    m.move (cellCentre (lane, s, r.steps()));
    REQUIRE (r.layer().hover().has_value());
    CHECK (r.layer().hover()->lane == lane);
    CHECK (r.layer().hover()->step == s);
    const auto text = readoutText (r.ctx());
    CHECK (text.startsWith ("taps "));
    CHECK (text.contains (StepLayer::stepName (s)));
    CHECK (text.contains ("off   click: on"));
    CHECK_FALSE (text.contains ("shift: free"));

    m.click (cellCentre (lane, s, r.steps()));   // the readout follows the new state
    const auto after = readoutText (r.ctx());
    CHECK (after.contains ("yours: on   click: off"));
    CHECK (after.contains ("shift: free"));

    m.move (labelPoint (lane));   // the name: no cell, no readout
    CHECK_FALSE (r.layer().hover().has_value());
    CHECK (readoutText (r.ctx()).isEmpty());

    m.move (cellCentre (lane, s, r.steps()));
    r.layer().mouseExit (m.ev (cellCentre (lane, s, r.steps()), 0));
    CHECK_FALSE (r.layer().hover().has_value());
    CHECK (readoutText (r.ctx()).isEmpty());

    // the zone: x 0..TR, y LY0..LAST
    CHECK (r.layer().hitTest (10, static_cast<int> (stage::LY0)));
    CHECK (r.layer().hitTest (static_cast<int> (stage::TR) - 1, static_cast<int> (stage::LAST) - 1));
    CHECK_FALSE (r.layer().hitTest (100, static_cast<int> (stage::LY0) - 1));
    CHECK_FALSE (r.layer().hitTest (100, static_cast<int> (stage::LAST)));
    CHECK_FALSE (r.layer().hitTest (static_cast<int> (stage::TR) + 1, 300));
}

TEST_CASE_METHOD (PluginTestFixture, "steps: the cell under a point and the step names", "[plugin][steps]")
{
    Rig r;
    const int n = r.steps();
    const auto c = r.layer().cellAt (cellCentre (4, n - 1, n));
    CHECK (c.lane == 4);
    CHECK (c.step == n - 1);
    CHECK_FALSE (c.label);
    CHECK (r.layer().cellAt (labelPoint (2)).label);
    CHECK_FALSE (static_cast<bool> (r.layer().cellAt ({ 300.0f, static_cast<float> (stage::WY0) })));
    CHECK (StepLayer::stepName (0) == "1.1.1");
    CHECK (StepLayer::stepName (21) == "2.2.2");
    CHECK (StepLayer::stepName (63) == "4.4.4");
}
