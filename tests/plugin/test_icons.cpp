// The icons of the left panel and the source panel (src/plugin/ui/IconRow.*, PanelSource.*): the drag of an icon, its one
// undo step, the double click, the keys 1..6; the wave of the source, the hover, the click, the alt-click, the sensitivity.
// The mouse events are sent straight into the components' handlers (no window). The engine is an Inline one with the demo.
#include <algorithm>
#include <cmath>
#include <memory>
#include <string>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <juce_gui_basics/juce_gui_basics.h>

#include "plugin/engine/Engine.h"
#include "plugin/ui/Editor.h"
#include "plugin/ui/IconRow.h"
#include "plugin/ui/MotionPrefs.h"
#include "plugin/ui/PanelHost.h"
#include "plugin/ui/PanelSource.h"
#include "tests/plugin/PluginTestSupport.h"

using namespace tt::plugin;
using namespace tt::plugin::ui;
using Catch::Approx;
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
    }
    ~Rig()
    {
        editor.reset();
        setMotionReducedForTest (std::nullopt);
    }

    UiContext& ctx() { return editor->context(); }
    IconRow& icons() { return editor->iconRow(); }
    PanelSource& source() { return static_cast<PanelSource&> (editor->panelHost().panel (PanelId::source)); }
    const UiSnapshot& snap() { return *engine.snapshot(); }

    Engine engine;
    std::unique_ptr<Processor> proc;
    std::unique_ptr<Editor> editor;
};

// A pointer on one component: builds the MouseEvents JUCE would send.
struct Pointer
{
    explicit Pointer (juce::Component& comp) : c (comp) {}
    juce::Component& c;
    juce::Point<float> downPos;
    juce::Time t = juce::Time::getCurrentTime();

    juce::MouseEvent ev (juce::Point<float> p, bool shift, bool alt, int clicks, bool dragged) const
    {
        int flags = juce::ModifierKeys::leftButtonModifier;
        if (shift)
            flags |= juce::ModifierKeys::shiftModifier;
        if (alt)
            flags |= juce::ModifierKeys::altModifier;
        return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), p, juce::ModifierKeys (flags), 1.0f, 0.0f, 0.0f,
                                 0.0f, 0.0f, &c, &c, t, downPos, t, clicks, dragged);
    }
    void move (juce::Point<float> p) { c.mouseMove (ev (p, false, false, 1, false)); }
    void down (juce::Point<float> p, bool alt = false) { downPos = p; c.mouseDown (ev (p, false, alt, 1, false)); }
    void drag (juce::Point<float> p, bool shift = false) { c.mouseDrag (ev (p, shift, false, 1, true)); }
    void up (juce::Point<float> p, bool alt = false, bool dragged = false) { c.mouseUp (ev (p, false, alt, 1, dragged)); }
    void click (juce::Point<float> p, bool alt = false) { down (p, alt); up (p, alt); }
    void doubleClick (juce::Point<float> p)
    {
        click (p);
        down (p);
        up (p);
        c.mouseDoubleClick (ev (p, false, false, 2, false));
    }
    // In steps of at most 10 px.
    void dragBy (float dx, float dy, bool shift = false)
    {
        const juce::Point<float> start = downPos;
        const int n = std::max (1, static_cast<int> (std::ceil (std::max (std::abs (dx), std::abs (dy)) / 10.0f)));
        for (int i = 1; i <= n; ++i)
            drag (start + juce::Point<float> (dx * static_cast<float> (i) / static_cast<float> (n), dy * static_cast<float> (i) / static_cast<float> (n)), shift);
    }
};

juce::Point<float> centreOfIcon (int i) { return IconRow::cellRect (i).getCentre(); }

// press on an icon, move by (dx, dy), release
void dragIcon (Rig& r, int icon, float dx, float dy, bool shift = false)
{
    Pointer m (r.icons());
    m.down (centreOfIcon (icon));
    m.dragBy (dx, dy, shift);
    m.up (centreOfIcon (icon) + juce::Point<float> (dx, dy), false, true);
}

double valueOf (Rig& r, PanelId id) { return IconRow::valueOf (id, r.snap()); }

constexpr PanelId kOrder[] = { PanelId::source, PanelId::kit, PanelId::groove, PanelId::feel, PanelId::sound, PanelId::dirt };
} // namespace

TEST_CASE ("icons: values, drag maths and texts of the page", "[plugin][icons]")
{
    // d / 160 of the range, Shift 5 times finer, clamped (:1091-1092)
    REQUIRE (IconRow::dragValue (PanelId::feel, 0.18, 40.0, false) == Approx (0.18 + 0.25));
    REQUIRE (IconRow::dragValue (PanelId::feel, 0.18, 40.0, true) == Approx (0.18 + 0.05));
    REQUIRE (IconRow::dragValue (PanelId::feel, 0.18, -400.0, false) == 0.0);
    REQUIRE (IconRow::dragValue (PanelId::groove, 1.0, 40.0, false) == Approx (1.5));   // the range is 0..2
    REQUIRE (IconRow::dragValue (PanelId::kit, 5.0, 32.0, false) == 6.0);                // 5 + 1 of 5, stepped
    REQUIRE (IconRow::dragValue (PanelId::kit, 5.0, 1000.0, false) == 8.0);
    REQUIRE (IconRow::dragValue (PanelId::kit, 5.0, -1000.0, false) == 3.0);

    REQUIRE (IconRow::valueText (PanelId::source, 0.55) == "sensitivity 55%");
    REQUIRE (IconRow::valueText (PanelId::kit, 6.0) == "kit of 6");
    REQUIRE (IconRow::valueText (PanelId::groove, 1.0) == "push 100%");
    REQUIRE (IconRow::valueText (PanelId::feel, 0.18) == "swing 18%");
    REQUIRE (IconRow::valueText (PanelId::sound, 0.6) == "tape 60%");
    REQUIRE (IconRow::valueText (PanelId::dirt, 0.0) == "dirt 0%");

    REQUIRE (std::string (IconRow::iconName (PanelId::kit)) == "slice");   // ic.id of the page
    REQUIRE (IconRow::mainOf (PanelId::feel).def == 0.18);
    REQUIRE (IconRow::mainOf (PanelId::sound).def == 0.6);
    REQUIRE (IconRow::mainOf (PanelId::kit).def == 8.0);

    // the grid: 3 columns of 400 / 3 px, rows of 68 px, at x10 y8
    REQUIRE (IconRow::cellRect (0).getX() == 10.0f);
    REQUIRE (IconRow::cellRect (0).getY() == 8.0f);
    REQUIRE (IconRow::cellRect (2).getX() == Approx (10.0f + 2.0f * 400.0f / 3.0f));
    REQUIRE (IconRow::cellRect (3).getY() == 76.0f);
    REQUIRE (IconRow::cellAt ({ 11.0f, 9.0f }) == 0);
    REQUIRE (IconRow::cellAt ({ 200.0f, 100.0f }) == 4);
    REQUIRE (IconRow::cellAt ({ 5.0f, 9.0f }) == -1);
}

TEST_CASE_METHOD (PluginTestFixture, "icons: a drag up or right raises the value, down or left lowers it, one undo step", "[plugin][icons]")
{
    for (int i = 0; i < kPanelCount; ++i)
    {
        const PanelId id = kOrder[i];
        Rig r;
        const auto& m = IconRow::mainOf (id);
        // start in the middle of the range so that both ways have room
        const double mid = i == 1 ? 5.0 : (m.min + m.max) / 2.0;
        r.ctx().post (cmd::SetParam { i == 0 ? Param::sens : i == 1 ? Param::kitSize : i == 2 ? Param::push : i == 3 ? Param::swing : i == 4 ? Param::tapeAmt : Param::dirtAmt, mid });
        const double before = valueOf (r, id);
        REQUIRE (before == Approx (mid));

        dragIcon (r, i, 40.0f, 0.0f);   // right
        const double right = valueOf (r, id);
        REQUIRE (right > before);
        REQUIRE (r.ctx().inGesture() == false);

        // exactly one undo step for the whole drag: one Undo brings the value of the press back
        r.ctx().post (cmd::Undo {});
        REQUIRE (valueOf (r, id) == Approx (before));
        r.ctx().post (cmd::Redo {});
        REQUIRE (valueOf (r, id) == Approx (right));
        r.ctx().post (cmd::Undo {});

        dragIcon (r, i, 0.0f, -40.0f);   // up
        REQUIRE (valueOf (r, id) > before);
        r.ctx().post (cmd::Undo {});
        REQUIRE (valueOf (r, id) == Approx (before));

        dragIcon (r, i, -40.0f, 0.0f);   // left
        REQUIRE (valueOf (r, id) < before);
        r.ctx().post (cmd::Undo {});
        dragIcon (r, i, 0.0f, 40.0f);    // down
        REQUIRE (valueOf (r, id) < before);
    }
}

TEST_CASE_METHOD (PluginTestFixture, "icons: the drag follows d = (dx - dy) / 160 of the range, Shift is 5 times finer", "[plugin][icons]")
{
    Rig r;
    r.ctx().post (cmd::SetParam { Param::swing, 0.2 });
    dragIcon (r, 3, 30.0f, -10.0f);   // d = 30 + 10 = 40: a quarter of the range
    REQUIRE (valueOf (r, PanelId::feel) == Approx (0.2 + 0.25));
    r.ctx().post (cmd::SetParam { Param::swing, 0.2 });
    dragIcon (r, 3, 40.0f, 0.0f, true);   // Shift
    REQUIRE (valueOf (r, PanelId::feel) == Approx (0.2 + 0.05));
    r.ctx().post (cmd::SetParam { Param::swing, 0.2 });
    dragIcon (r, 3, 400.0f, 0.0f);   // clamped
    REQUIRE (valueOf (r, PanelId::feel) == 1.0);

    // the kit is a whole number
    r.ctx().post (cmd::SetParam { Param::kitSize, 8.0 });
    dragIcon (r, 1, -70.0f, 0.0f);   // 8 - 2.19 -> 6
    REQUIRE (valueOf (r, PanelId::kit) == 6.0);
}

TEST_CASE_METHOD (PluginTestFixture, "icons: a move under 4 px is a tap and opens the panel, a drag does not", "[plugin][icons]")
{
    Rig r;
    r.ctx().setPanel (PanelId::dirt);
    r.ctx().post (cmd::SetParam { Param::swing, 0.3 });

    dragIcon (r, 3, 3.0f, 0.0f);   // under the threshold
    REQUIRE (valueOf (r, PanelId::feel) == 0.3);
    REQUIRE (r.ctx().ui().panel == PanelId::feel);

    r.ctx().setPanel (PanelId::dirt);
    dragIcon (r, 3, 40.0f, 0.0f);
    REQUIRE (valueOf (r, PanelId::feel) > 0.3);
    REQUIRE (r.ctx().ui().panel == PanelId::dirt);   // the drag did not open it

    for (int i = 0; i < kPanelCount; ++i)
    {
        Pointer m (r.icons());
        m.click (centreOfIcon (i));
        REQUIRE (r.ctx().ui().panel == kOrder[i]);
    }
}

TEST_CASE_METHOD (PluginTestFixture, "icons: the tip shows the value while dragging and goes away", "[plugin][icons]")
{
    Rig r;
    r.ctx().post (cmd::SetParam { Param::swing, 0.2 });
    Pointer m (r.icons());
    m.down (centreOfIcon (3));
    REQUIRE (r.icons().tipText().isEmpty());
    m.drag (centreOfIcon (3) + juce::Point<float> (40.0f, 0.0f));
    REQUIRE (r.icons().dragging());
    REQUIRE (r.icons().tipText() == "swing 45%");
    REQUIRE (r.ctx().inGesture());
    m.up (centreOfIcon (3) + juce::Point<float> (40.0f, 0.0f), false, true);
    REQUIRE (r.icons().tipText().isEmpty());
    REQUIRE_FALSE (r.ctx().inGesture());
}

TEST_CASE_METHOD (PluginTestFixture, "icons: a double click puts the main value back to its default", "[plugin][icons]")
{
    Rig r;
    juce::String said;
    auto c = r.ctx().onMessage.connect ([&] (const juce::String& s) { said = s; });
    const struct { int icon; Param p; double v, def; } cases[] = {
        { 0, Param::sens, 0.9, 0.55 },   { 1, Param::kitSize, 4.0, 8.0 }, { 2, Param::push, 0.2, 1.0 },
        { 3, Param::swing, 0.9, 0.18 },  { 4, Param::tapeAmt, 0.1, 0.6 },  { 5, Param::dirtAmt, 0.7, 0.0 },
    };
    for (const auto& k : cases)
    {
        r.ctx().post (cmd::SetParam { k.p, k.v });
        REQUIRE (valueOf (r, kOrder[k.icon]) == Approx (k.v));
        Pointer m (r.icons());
        m.doubleClick (centreOfIcon (k.icon));
        REQUIRE (valueOf (r, kOrder[k.icon]) == Approx (k.def));
        REQUIRE (said == juce::String (IconRow::iconName (kOrder[k.icon])) + ": back to default");
        // one undo step
        r.ctx().post (cmd::Undo {});
        REQUIRE (valueOf (r, kOrder[k.icon]) == Approx (k.v));
    }
}

TEST_CASE_METHOD (PluginTestFixture, "icons: the keys 1 to 6 open the panels", "[plugin][icons]")
{
    Rig r;
    for (int i = 0; i < kPanelCount; ++i)
    {
        r.ctx().setPanel (kOrder[(i + 3) % kPanelCount]);
        REQUIRE (r.editor->keyPressed (juce::KeyPress ('1' + i)));
        REQUIRE (r.ctx().ui().panel == kOrder[i]);
    }
    const auto before = r.ctx().ui().panel;
    REQUIRE_FALSE (r.icons().handleKey (juce::KeyPress ('7')));
    REQUIRE_FALSE (r.icons().handleKey (juce::KeyPress ('1', juce::ModifierKeys::commandModifier, 0)));   // Cmd+1 is not ours
    REQUIRE (r.ctx().ui().panel == before);
}

// ---------------------------------------------------------------------------------------------------- the source panel

TEST_CASE ("source panel: the lines of a text wrap like the page", "[plugin][icons]")
{
    const RichText t { { "aaaa bbbb", grey::t1 }, { " cccc", grey::t3 } };
    const auto lines = PanelSource::wrapRuns (t, 9);
    REQUIRE (lines.size() == 2);
    REQUIRE (lines[0].size() == 1);
    REQUIRE (lines[0][0].text == "aaaa bbbb");
    REQUIRE (lines[1][0].text == "cccc");
    REQUIRE (lines[1][0].colour == grey::t3);
    REQUIRE (PanelSource::wrapRuns (t, 20).size() == 1);
    REQUIRE (PanelSource::wrapRuns ({}, 64).size() == 1);   // an empty text is a line (min-height)
}

TEST_CASE_METHOD (PluginTestFixture, "source panel: the wave, the counts and the hover", "[plugin][icons]")
{
    Rig r;
    PanelSource& p = r.source();
    REQUIRE (r.snap().hasSource);
    REQUIRE (p.waveReady());

    // the counts: every kind and the hint
    const auto info = p.infoText();
    juce::String all;
    for (const auto& run : info)
        all += run.text;
    REQUIRE (all.startsWith ("tups "));
    REQUIRE (all.contains ("texture "));
    REQUIRE (all.endsWith ("alt-click: change its kind"));

    // find a slice on the canvas
    float x = -1.0f;
    int hit = -1;
    for (int c = 0; c < PanelSource::kW; ++c)
        if (p.sliceAt (static_cast<float> (c) + 0.5f) >= 0)
        {
            x = static_cast<float> (c) + 0.5f;
            hit = p.sliceAt (x);
            break;
        }
    REQUIRE (hit >= 0);

    Pointer m (p);
    const float y = static_cast<float> (p.waveRect().getCentreY());
    m.move ({ x, y });
    REQUIRE (p.hoverSlice() == hit);
    juce::String text;
    for (const auto& run : p.infoText())
        text += run.text;
    REQUIRE (text.startsWith ("hit " + juce::String (hit + 1) + " "));
    REQUIRE (text.contains (" ms "));
    REQUIRE (text.endsWith ("click: hear \xC2\xB7 alt-click: change kind"));

    m.move ({ x, y - 200.0f });   // off the canvas
    REQUIRE (p.hoverSlice() == -1);
}

TEST_CASE_METHOD (PluginTestFixture, "source panel: a click hears the slice, alt-click changes its kind", "[plugin][icons]")
{
    Rig r;
    PanelSource& p = r.source();
    int shots = 0;
    r.engine.setShotSink ([&] (ShotData) { ++shots; });

    float x = -1.0f;
    int hit = -1;
    for (int c = 0; c < PanelSource::kW; ++c)
        if (p.sliceAt (static_cast<float> (c) + 0.5f) >= 0)
        {
            x = static_cast<float> (c) + 0.5f;
            hit = p.sliceAt (x);
            break;
        }
    REQUIRE (hit >= 0);
    const float y = static_cast<float> (p.waveRect().getCentreY());

    Pointer m (p);
    m.click ({ x, y });
    REQUIRE (shots == 1);

    const int was = r.snap().sliceInfo[static_cast<std::size_t> (hit)].cls >= 0 ? r.snap().sliceInfo[static_cast<std::size_t> (hit)].cls
                                                                                 : (*r.snap().slices)[static_cast<std::size_t> (hit)].autoLane;
    m.click ({ x, y }, true);
    REQUIRE (shots == 1);   // alt: no sound
    const auto& si = r.snap().sliceInfo[static_cast<std::size_t> (hit)];
    REQUIRE (si.cls == (was + 1) % 5);
    juce::String text;
    m.move ({ x, y });
    for (const auto& run : p.infoText())
        text += run.text;
    REQUIRE (text.contains ("(yours)"));

    // a click on the empty canvas outside the slices hears nothing: y above the canvas
    m.click ({ x, y - 300.0f });
    REQUIRE (shots == 1);
}

TEST_CASE_METHOD (PluginTestFixture, "source panel: sensitivity cuts again, one undo step; the demo buttons", "[plugin][icons]")
{
    Rig r;
    PanelSource& p = r.source();
    REQUIRE (p.sensitivity().value() == Approx (r.snap().S.sens));

    const double before = r.snap().S.sens;
    SliderRow& s = p.sensitivity();
    const auto row = s.getBounds();
    REQUIRE (row.getWidth() == 384);
    Pointer m (s);
    const auto track = SliderRow::trackRect (static_cast<float> (s.getWidth()));
    m.down ({ track.getCentreX(), 11.0f });
    m.drag ({ track.getCentreX() + 40.0f, 11.0f });
    m.drag ({ track.getCentreX() + 80.0f, 11.0f });
    REQUIRE (r.ctx().inGesture());
    m.up ({ track.getCentreX() + 80.0f, 11.0f }, false, true);
    REQUIRE_FALSE (r.ctx().inGesture());
    const double after = r.snap().S.sens;
    REQUIRE (after > before);
    r.ctx().post (cmd::Undo {});
    REQUIRE (r.snap().S.sens == Approx (before));

    // the demo buttons load the demos
    auto& b = p.buttons();
    const std::string was = r.snap().sourceName;
    b.onClick ("junk drawer");
    REQUIRE (r.snap().sourceName != was);
    REQUIRE (p.waveReady());   // the wave of the new source
    b.onClick ("kitchen");
    REQUIRE (r.snap().sourceName == was);
    REQUIRE (p.waveReady());
}
