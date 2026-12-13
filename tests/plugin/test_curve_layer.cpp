// The three curves and the legend: the mouse of the curve zone is played with the events JUCE would send. The engine is
// an Inline one (every command is done before post() returns), the demo is loaded, the curves are set to flat lines so
// that the places of the hand are known.
#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <juce_gui_basics/juce_gui_basics.h>

#include "plugin/engine/Engine.h"
#include "plugin/ui/CurveLayer.h"
#include "plugin/ui/Editor.h"
#include "plugin/ui/Legend.h"
#include "plugin/ui/MotionPrefs.h"
#include "plugin/ui/StageGeom.h"
#include "tests/plugin/PluginTestSupport.h"

using namespace tt::plugin;
using namespace tt::plugin::ui;
using Catch::Approx;
using tt::test::plugin_support::makeProcessor;
using tt::test::plugin_support::PluginTestFixture;

namespace
{
using Pts = std::vector<tt::CurvePt>;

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
        // flat lines: density in the middle (with two inner dots), offbeat high, repeat low
        ctx().post (cmd::SetParam { Param::bars, 4 });
        ctx().post (cmd::SetCurve { CurveId::density, { { 0, 0.5 }, { 0.3, 0.5 }, { 0.7, 0.5 }, { 1, 0.5 } } });
        ctx().post (cmd::SetCurve { CurveId::offbeat, { { 0, 0.9 }, { 1, 0.9 } } });
        ctx().post (cmd::SetCurve { CurveId::repeat, { { 0, 0.1 }, { 1, 0.1 } } });
        ctx().setCurve (CurveId::density);
        ctx().setSnap ("beat");
    }
    ~Rig()
    {
        editor.reset();
        setMotionReducedForTest (std::nullopt);
    }

    UiContext& ctx() { return editor->context(); }
    CurveLayer& layer() { return editor->curveLayer(); }
    Legend& legend() { return editor->legend(); }
    const UiSnapshot& snap() { return ctx().snap(); }
    const Pts& curve (CurveId id)
    {
        const auto& c = snap().S.curves;
        return id == CurveId::density ? c.density : id == CurveId::offbeat ? c.offbeat : c.repeat;
    }

    Engine engine;
    std::unique_ptr<Processor> proc;
    std::unique_ptr<Editor> editor;
};

// A pointer on one component.
struct Pointer
{
    explicit Pointer (juce::Component& comp) : c (comp) {}
    juce::Component& c;
    juce::Point<float> downPos;
    juce::Time t = juce::Time::getCurrentTime();

    juce::MouseEvent ev (juce::Point<float> p, bool shift, int clicks, bool dragged) const
    {
        int flags = juce::ModifierKeys::leftButtonModifier;
        if (shift)
            flags |= juce::ModifierKeys::shiftModifier;
        return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), p, juce::ModifierKeys (flags), 1.0f, 0.0f, 0.0f,
                                 0.0f, 0.0f, &c, &c, t, downPos, t, clicks, dragged);
    }
    void move (juce::Point<float> p) { c.mouseMove (ev (p, false, 1, false)); }
    void down (juce::Point<float> p, bool shift = false) { downPos = p; c.mouseDown (ev (p, shift, 1, false)); }
    void drag (juce::Point<float> p, bool shift = false) { c.mouseDrag (ev (p, shift, 1, true)); }
    void up (juce::Point<float> p, bool dragged = false) { c.mouseUp (ev (p, false, 1, dragged)); }
    void click (juce::Point<float> p)
    {
        down (p);
        up (p);
    }
    void doubleClick (juce::Point<float> p)
    {
        click (p);
        down (p);
        up (p);
        c.mouseDoubleClick (ev (p, false, 2, false));
    }
    // From the press by (dx, dy) in steps of at most 10 px.
    void dragBy (float dx, float dy, bool shift = false)
    {
        const juce::Point<float> start = downPos;
        const int n = std::max (1, static_cast<int> (std::ceil (std::max (std::abs (dx), std::abs (dy)) / 10.0f)));
        for (int i = 1; i <= n; ++i)
            drag (start + juce::Point<float> (dx * static_cast<float> (i) / static_cast<float> (n), dy * static_cast<float> (i) / static_cast<float> (n)), shift);
    }
};

juce::Point<float> at (double loop, double value)
{
    return { static_cast<float> (stage::loopToX (loop)), static_cast<float> (stage::valueToY (value)) };
}

bool sameCurve (const Pts& a, const Pts& b)
{
    if (a.size() != b.size())
        return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (a[i].x != Approx (b[i].x).margin (1e-12) || a[i].y != Approx (b[i].y).margin (1e-12))
            return false;
    return true;
}

// x on one of the beat lines of 4 bars (16 beats)
bool onBeatLine (double x)
{
    const double u = x * 16.0;
    return std::abs (u - std::round (u)) < 1e-9;
}
}

TEST_CASE_METHOD (PluginTestFixture, "curves: dragging a dot changes the curve and is one undo step", "[plugin][curves]")
{
    Rig r;
    const Pts before = r.curve (CurveId::density);
    REQUIRE (before.size() == 4);
    const juce::Point<float> from = at (0.3, 0.5);

    Pointer m (r.layer());
    m.down (from);
    REQUIRE (r.ctx().ui().curve == CurveId::density);
    m.dragBy (31.0f, -20.0f);
    CHECK (r.layer().dragging());
    m.up (from + juce::Point<float> (31.0f, -20.0f), true);
    CHECK_FALSE (r.layer().dragging());
    CHECK_FALSE (r.ctx().inGesture());

    const Pts& after = r.curve (CurveId::density);
    REQUIRE (after.size() == 4);
    CHECK_FALSE (sameCurve (before, after));
    CHECK (after[1].y == Approx (0.5 + 20.0 / (stage::WY1 - stage::WY0)).margin (1e-3));   // up 20 px
    CHECK (onBeatLine (after[1].x));                                                       // snap beat
    CHECK (after[1].x > 0.3);
    CHECK (after[0].x == 0.0);
    CHECK (after[3].x == 1.0);

    r.ctx().post (cmd::Undo {});                       // one step takes the whole drag back
    CHECK (sameCurve (before, r.curve (CurveId::density)));
}

TEST_CASE_METHOD (PluginTestFixture, "curves: Shift drags free and five times finer", "[plugin][curves]")
{
    Rig r;
    Pointer m (r.layer());
    const auto from = at (0.3, 0.5);
    m.down (from);
    m.dragBy (0.0f, -40.0f, true);
    m.up (from, true);
    const auto& p = r.curve (CurveId::density)[1];
    CHECK (p.y == Approx (0.5 + 0.2 * 40.0 / (stage::WY1 - stage::WY0)).margin (1e-3));
    CHECK (p.x == Approx (0.3).margin (1e-9));         // no snap, no move in x
}

TEST_CASE_METHOD (PluginTestFixture, "curves: the end dots only move up and down", "[plugin][curves]")
{
    Rig r;
    Pointer m (r.layer());
    const auto first = at (0.0, 0.5);
    m.down (first);
    m.dragBy (80.0f, -30.0f);
    m.up (first + juce::Point<float> (80.0f, -30.0f), true);
    CHECK (r.curve (CurveId::density).front().x == 0.0);
    CHECK (r.curve (CurveId::density).front().y == Approx (0.5 + 30.0 / (stage::WY1 - stage::WY0)).margin (1e-3));

    const auto last = at (1.0, 0.5);
    m.down (last);
    m.dragBy (-90.0f, 30.0f);
    m.up (last + juce::Point<float> (-90.0f, 30.0f), true);
    CHECK (r.curve (CurveId::density).back().x == 1.0);
    CHECK (r.curve (CurveId::density).back().y < 0.5);
}

TEST_CASE_METHOD (PluginTestFixture, "curves: a click on a dot chooses its curve and leaves no undo step", "[plugin][curves]")
{
    Rig r;
    r.ctx().setCurve (CurveId::offbeat);
    const Pts density = r.curve (CurveId::density);
    Pointer m (r.layer());
    m.click (at (0.3, 0.5));
    CHECK (r.ctx().ui().curve == CurveId::density);
    CHECK (sameCurve (density, r.curve (CurveId::density)));
    CHECK_FALSE (r.ctx().inGesture());
    // the next undo goes to the setup of the repeat curve, no empty step of the click is in the way
    r.ctx().post (cmd::Undo {});
    CHECK_FALSE (sameCurve (r.curve (CurveId::repeat), Pts { { 0, 0.1 }, { 1, 0.1 } }));
}

TEST_CASE_METHOD (PluginTestFixture, "curves: a press near another curve chooses it and draws nothing", "[plugin][curves]")
{
    Rig r;
    const Pts offbeat = r.curve (CurveId::offbeat);
    Pointer m (r.layer());
    m.down (at (0.6, 0.9) + juce::Point<float> (0.0f, 3.0f));
    CHECK_FALSE (r.layer().sketching());
    m.up (at (0.6, 0.9));
    CHECK (r.ctx().ui().curve == CurveId::offbeat);
    CHECK (sameCurve (offbeat, r.curve (CurveId::offbeat)));
}

TEST_CASE_METHOD (PluginTestFixture, "curves: a double click adds a dot on the field and removes one on a dot", "[plugin][curves]")
{
    Rig r;
    const Pts before = r.curve (CurveId::density);
    Pointer m (r.layer());
    const auto spot = at (0.5, 0.75);
    m.doubleClick (spot);
    const Pts& added = r.curve (CurveId::density);
    REQUIRE (added.size() == before.size() + 1);
    CHECK (added[2].x == Approx (0.5).margin (1e-9));              // snap beat: the line at 8 of 16
    CHECK (added[2].y == Approx (0.75).margin (1e-3));

    r.ctx().post (cmd::Undo {});                                   // adding is one step
    CHECK (sameCurve (before, r.curve (CurveId::density)));
    r.ctx().post (cmd::Redo {});
    REQUIRE (r.curve (CurveId::density).size() == before.size() + 1);

    m.doubleClick (CurveLayer::dotPos (r.curve (CurveId::density)[2]));
    CHECK (sameCurve (before, r.curve (CurveId::density)));        // removing it brings the curve back

    // the end dots stay
    m.doubleClick (at (0.0, 0.5));
    CHECK (r.curve (CurveId::density).size() == before.size());
}

TEST_CASE_METHOD (PluginTestFixture, "curves: a double click does not go past 8 dots", "[plugin][curves]")
{
    Rig r;
    r.ctx().post (cmd::SetCurve { CurveId::density, { { 0, 0.5 }, { 0.1, 0.5 }, { 0.2, 0.5 }, { 0.3, 0.5 }, { 0.5, 0.5 }, { 0.7, 0.5 }, { 0.8, 0.5 }, { 1, 0.5 } } });
    juce::String said;
    auto c = r.ctx().onMessage.connect ([&] (const juce::String& s) { said = s; });
    Pointer m (r.layer());
    m.doubleClick (at (0.6, 0.8));
    CHECK (r.curve (CurveId::density).size() == 8);
    CHECK (said == "8 dots at most");
}

TEST_CASE_METHOD (PluginTestFixture, "curves: a short stroke changes nothing", "[plugin][curves]")
{
    Rig r;
    const Pts before = r.curve (CurveId::density);
    const bool undo = r.snap().canUndo;
    Pointer m (r.layer());
    const auto from = at (0.5, 0.75);
    m.down (from);
    CHECK (r.layer().sketching());
    m.drag (from + juce::Point<float> (14.0f, 0.0f));         // two points: the press and one move
    m.up (from + juce::Point<float> (14.0f, 0.0f), true);
    CHECK_FALSE (r.layer().sketching());
    CHECK (sameCurve (before, r.curve (CurveId::density)));
    CHECK (r.snap().canUndo == undo);
    CHECK_FALSE (r.snap().canRedo);
    CHECK_FALSE (r.ctx().inGesture());
}

TEST_CASE_METHOD (PluginTestFixture, "curves: a stroke makes the curve with the core and is one undo step", "[plugin][curves]")
{
    Rig r;
    const Pts before = r.curve (CurveId::density);
    int sparks = 0;
    auto c = r.ctx().onStrokePoint.connect ([&] (juce::Point<float>, juce::Colour) { ++sparks; });

    Pointer m (r.layer());
    const auto from = at (0.2, 0.75);
    m.down (from);
    juce::Point<float> p = from;
    constexpr int kMoves = 12;
    for (int i = 1; i <= kMoves; ++i)
    {
        p = from + juce::Point<float> (static_cast<float> (i) * 40.0f, 25.0f * std::sin (static_cast<float> (i) * 0.9f));
        m.drag (p);
    }
    CHECK (sparks == kMoves);                                  // a spark for every point
    CHECK (r.ctx().inGesture());
    m.up (p, true);
    CHECK_FALSE (r.ctx().inGesture());

    const Pts& after = r.curve (CurveId::density);
    CHECK_FALSE (sameCurve (before, after));
    CHECK (after.size() >= 2);
    CHECK (after.size() <= tt::kMaxCurvePoints);
    CHECK (after.front().x == 0.0);
    CHECK (after.back().x == 1.0);

    r.ctx().post (cmd::Undo {});
    CHECK (sameCurve (before, r.curve (CurveId::density)));
}

TEST_CASE_METHOD (PluginTestFixture, "curves: Escape drops a stroke in the making", "[plugin][curves]")
{
    Rig r;
    const Pts before = r.curve (CurveId::density);
    Pointer m (r.layer());
    const auto from = at (0.2, 0.75);
    m.down (from);
    for (int i = 1; i <= 6; ++i)
        m.drag (from + juce::Point<float> (static_cast<float> (i) * 40.0f, -static_cast<float> (i) * 5.0f));
    CHECK_FALSE (sameCurve (before, r.curve (CurveId::density)));
    CHECK_FALSE (r.layer().handleKey (juce::KeyPress (juce::KeyPress::escapeKey)));   // the key goes on to the others
    CHECK_FALSE (r.layer().sketching());
    CHECK_FALSE (r.ctx().inGesture());
    CHECK (sameCurve (before, r.curve (CurveId::density)));
}

TEST_CASE_METHOD (PluginTestFixture, "curves: the readout names the curves and their values under the hand", "[plugin][curves]")
{
    Rig r;
    Pointer m (r.layer());
    m.move (at (0.4, 0.75));
    juce::String text;
    for (const auto& run : r.ctx().readout())
        text << run.text;
    CHECK (text.contains ("density 50%"));
    CHECK (text.contains ("offbeat 90%"));
    CHECK (text.contains ("repeat 10%"));
    CHECK (text.startsWith ("bar "));

    r.layer().mouseExit (m.ev (at (0.4, 0.75), false, 1, false));
    CHECK (r.ctx().readout().empty());
}

TEST_CASE_METHOD (PluginTestFixture, "curves: hover over a dot lights it, the hit radius is 9 px", "[plugin][curves]")
{
    Rig r;
    Pointer m (r.layer());
    const auto dot = at (0.3, 0.5);
    m.move (dot + juce::Point<float> (8.0f, 0.0f));
    REQUIRE (r.layer().hoverDot().has_value());
    CHECK (r.layer().hoverDot()->index == 1);
    m.move (dot + juce::Point<float> (9.5f, 0.0f));
    CHECK_FALSE (r.layer().hoverDot().has_value());
}

TEST_CASE_METHOD (PluginTestFixture, "curves: the mouse takes only the curve zone", "[plugin][curves]")
{
    Rig r;
    auto& l = r.layer();
    CHECK (l.hitTest (static_cast<int> (stage::TL), static_cast<int> (stage::WY0)));
    CHECK (l.hitTest (600, static_cast<int> (stage::WY1 + stage::CURVE_PAD)));
    CHECK_FALSE (l.hitTest (600, static_cast<int> (stage::LY0 + 4)));      // the lanes are StepLayer's
    CHECK_FALSE (l.hitTest (static_cast<int> (stage::TL) - 2, 100));
}

TEST_CASE_METHOD (PluginTestFixture, "legend: a click on a name chooses the curve, a click on a chip the snap mode", "[plugin][curves][legend]")
{
    Rig r;
    auto& lg = r.legend();
    CHECK (r.ctx().ui().snap == "beat");
    Pointer m (lg);
    m.click (lg.curveRect (CurveId::offbeat).getCentre());
    CHECK (r.ctx().ui().curve == CurveId::offbeat);
    m.click (lg.curveRect (CurveId::repeat).getCentre());
    CHECK (r.ctx().ui().curve == CurveId::repeat);

    juce::String said;
    auto c = r.ctx().onMessage.connect ([&] (const juce::String& s) { said = s; });
    m.click (lg.snapRect (3).getCentre());
    CHECK (r.ctx().ui().snap == "16th");
    CHECK (said == "snap: dots land on 16ths");
    m.click (lg.snapRect (0).getCentre());
    CHECK (r.ctx().ui().snap == "off");
    CHECK (said == "snap off: dots go anywhere");
    m.click (lg.snapRect (1).getCentre());
    CHECK (r.ctx().ui().snap == "bar");
    CHECK (said == "snap: dots land on bars");

    CHECK_FALSE (lg.hitTest (700, 30));                         // between the line and the curves nothing is taken
}

TEST_CASE_METHOD (PluginTestFixture, "legend: the whole line fits into the component", "[plugin][curves][legend]")
{
    Rig r;
    auto& lg = r.legend();
    CHECK (lg.getWidth() >= lg.snapRect (3).getRight());
    CHECK (lg.snapRect (3).getRight() > 800.0f);                // wider than the 800 px the editor hands out
}
