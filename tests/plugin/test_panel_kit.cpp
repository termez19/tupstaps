// PanelKit: the minis of the best slices per lane, the four clicks and the slider "kit size". The mouse is played with the events
// JUCE would send; the engine is an Inline one with the demo.
#include <algorithm>
#include <memory>
#include <optional>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <juce_gui_basics/juce_gui_basics.h>

#include "plugin/engine/Engine.h"
#include "plugin/ui/Editor.h"
#include "plugin/ui/MotionPrefs.h"
#include "plugin/ui/Theme.h"
#include "plugin/ui/PanelHost.h"
#include "plugin/ui/PanelKit.h"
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
        ctx().setPanel (PanelId::kit);
    }
    ~Rig()
    {
        editor.reset();
        setMotionReducedForTest (std::nullopt);
    }

    UiContext& ctx() { return editor->context(); }
    PanelKit& kit() { return static_cast<PanelKit&> (editor->panelHost().panel (PanelId::kit)); }
    const UiSnapshot& snap() { return ctx().snap(); }
    const SliceInfo& info (int slice) { return snap().sliceInfo[static_cast<std::size_t> (slice)]; }

    bool inKit (int lane, int slice)
    {
        const auto& p = snap().main->pools[static_cast<std::size_t> (lane)];
        return std::find (p.begin(), p.end(), slice) != p.end();
    }
    int kitTotal()
    {
        int n = 0;
        for (const auto& p : snap().main->pools)
            n += static_cast<int> (p.size());
        return n;
    }
    int classOf (int slice)
    {
        return info (slice).cls >= 0 ? info (slice).cls : (*snap().slices)[static_cast<std::size_t> (slice)].autoLane;
    }
    // A mini that is not in the kit (lane, place, slice); the first lane with one.
    std::optional<PanelKit::MiniRef> outsider()
    {
        for (int l = 0; l < 5; ++l)
        {
            const auto row = kit().bestOfLane (l);
            for (int k = 0; k < static_cast<int> (row.size()); ++k)
                if (! inKit (l, row[static_cast<std::size_t> (k)]) && ! info (row[static_cast<std::size_t> (k)]).off)
                    return PanelKit::MiniRef { l, k, row[static_cast<std::size_t> (k)] };
        }
        return std::nullopt;
    }
    std::optional<PanelKit::MiniRef> insider()
    {
        for (int l = 0; l < 5; ++l)
        {
            const auto row = kit().bestOfLane (l);
            for (int k = 0; k < static_cast<int> (row.size()); ++k)
                if (inKit (l, row[static_cast<std::size_t> (k)]))
                    return PanelKit::MiniRef { l, k, row[static_cast<std::size_t> (k)] };
        }
        return std::nullopt;
    }
    juce::Point<float> centre (const PanelKit::MiniRef& m)
    {
        return kit().miniRect (m.lane, m.k).toFloat().getCentre();
    }

    Engine engine;
    std::unique_ptr<Processor> proc;
    std::unique_ptr<Editor> editor;
};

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
    void doubleClick (juce::Point<float> p)
    {
        click (p);
        c.mouseDown (ev (p, 0, 2));
        c.mouseDoubleClick (ev (p, 0, 2));   // JUCE calls it from the second press
        c.mouseUp (ev (p, 0, 2));
    }
};
} // namespace

TEST_CASE_METHOD (PluginTestFixture, "kit panel: a row per lane with up to six slices, best score first", "[plugin][kit]")
{
    Rig r;
    int listed = 0;
    for (int l = 0; l < 5; ++l)
    {
        int total = 0;
        const auto row = r.kit().bestOfLane (l, &total);
        CHECK (static_cast<int> (row.size()) == std::min (total, 6));
        for (std::size_t k = 0; k < row.size(); ++k)
        {
            CHECK (r.classOf (row[k]) == l);
            if (k > 0)
                CHECK (r.info (row[k - 1]).score >= r.info (row[k]).score);
        }
        listed += static_cast<int> (row.size());
        CHECK (r.kit().countText (l) == juce::String (r.kit().pooled (l)) + " of " + (total > 0 ? juce::String (total) : juce::String ("none")));
    }
    CHECK (listed > 0);
    CHECK (r.kitTotal() > 0);
    CHECK (r.kit().getWidth() == 384);
    CHECK (r.kit().getHeight() >= r.kit().contentHeight());   // the page's flow is taller than the body: the panel grows to it
}

TEST_CASE_METHOD (PluginTestFixture, "kit panel: a double click makes a favourite and the slice is in the kit", "[plugin][kit]")
{
    Rig r;
    const auto m = r.outsider();
    REQUIRE (m.has_value());
    REQUIRE_FALSE (r.info (m->slice).fav);

    Pointer p (r.kit());
    p.doubleClick (r.centre (*m));
    CHECK (r.info (m->slice).fav);
    CHECK_FALSE (r.info (m->slice).off);
    CHECK (r.inKit (m->lane, m->slice));

    r.ctx().post (cmd::Undo {});   // the double click is one undo step
    CHECK_FALSE (r.info (m->slice).fav);
}

TEST_CASE_METHOD (PluginTestFixture, "kit panel: a second double click takes the favourite back", "[plugin][kit]")
{
    Rig r;
    const auto m = r.outsider();
    REQUIRE (m.has_value());
    juce::String said;
    auto c = r.ctx().onMessage.connect ([&] (const juce::String& t) { said = t; });
    Pointer p (r.kit());
    p.doubleClick (r.centre (*m));
    CHECK (said == "favourite: always in the kit");
    p.doubleClick (r.centre (*m));
    CHECK (said == "no longer a favourite");
    CHECK_FALSE (r.info (m->slice).fav);
}

TEST_CASE_METHOD (PluginTestFixture, "kit panel: Shift-click skips a slice and it leaves the kit", "[plugin][kit]")
{
    Rig r;
    const auto m = r.insider();
    REQUIRE (m.has_value());
    REQUIRE (r.inKit (m->lane, m->slice));

    juce::String said;
    auto c = r.ctx().onMessage.connect ([&] (const juce::String& t) { said = t; });
    Pointer p (r.kit());
    p.click (r.centre (*m), juce::ModifierKeys::shiftModifier);
    CHECK (r.info (m->slice).off);
    CHECK_FALSE (r.info (m->slice).fav);
    CHECK_FALSE (r.inKit (m->lane, m->slice));
    CHECK (said == "skipped: never in the kit");

    r.ctx().post (cmd::Undo {});   // one undo step
    CHECK_FALSE (r.info (m->slice).off);
    CHECK (r.inKit (m->lane, m->slice));
}

TEST_CASE_METHOD (PluginTestFixture, "kit panel: a click hears the slice and changes nothing", "[plugin][kit]")
{
    Rig r;
    int shots = 0;
    r.engine.setShotSink ([&] (ShotData d)
                          {
                              CHECK ((d.data != nullptr && ! d.data->empty()));
                              ++shots;
                          });
    const auto m = r.insider();
    REQUIRE (m.has_value());
    const bool undoBefore = r.snap().canUndo;

    Pointer p (r.kit());
    p.click (r.centre (*m));
    CHECK (shots == 1);
    CHECK (r.snap().canUndo == undoBefore);
    CHECK_FALSE (r.info (m->slice).off);
    CHECK_FALSE (r.info (m->slice).fav);
}

TEST_CASE_METHOD (PluginTestFixture, "kit panel: Alt-click changes the kind of the slice", "[plugin][kit]")
{
    Rig r;
    const auto m = r.insider();
    REQUIRE (m.has_value());
    const int before = r.classOf (m->slice);
    REQUIRE (before == m->lane);

    Pointer p (r.kit());
    p.click (r.centre (*m), juce::ModifierKeys::altModifier);
    CHECK (r.classOf (m->slice) == (before + 1) % 5);

    r.ctx().post (cmd::Undo {});   // one undo step
    CHECK (r.classOf (m->slice) == before);
}

TEST_CASE_METHOD (PluginTestFixture, "kit panel: the slider kit size changes the number of hits in the kit, one undo step", "[plugin][kit]")
{
    Rig r;
    REQUIRE (r.snap().S.kitSize == 8);
    const int big = r.kitTotal();
    REQUIRE (big > 3);

    SliderRow& row = r.kit().kitSize();
    row.onBegin();
    row.onChange (3.0);
    row.onEnd();
    CHECK (r.snap().S.kitSize == 3);
    CHECK (r.kitTotal() <= 3);
    CHECK (r.kitTotal() < big);
    CHECK (row.value() == 3.0);   // the row follows the snapshot
    CHECK (row.valueText() == "3 hits");

    r.ctx().post (cmd::Undo {});   // the whole drag is one step
    CHECK (r.snap().S.kitSize == 8);
    CHECK (r.kitTotal() == big);
}

TEST_CASE_METHOD (PluginTestFixture, "kit panel: the hover mini and what is under a point", "[plugin][kit]")
{
    Rig r;
    const auto m = r.insider();
    REQUIRE (m.has_value());
    Pointer p (r.kit());
    CHECK_FALSE (r.kit().hover().has_value());
    p.move (r.centre (*m));
    REQUIRE (r.kit().hover().has_value());
    CHECK (*r.kit().hover() == *m);
    p.move ({ 2.0f, 2.0f });
    CHECK_FALSE (r.kit().hover().has_value());
    CHECK_FALSE (r.kit().miniAt ({ 30.0f, r.kit().miniRect (0, 0).toFloat().getCentreY() }).has_value());   // the name column
    // a press on one mini and a release on another is no click
    const auto o = r.outsider();
    REQUIRE (o.has_value());
    r.kit().mouseDown (p.ev (r.centre (*m), 0));
    r.kit().mouseUp (p.ev (r.centre (*o), 0));
    CHECK_FALSE (r.info (m->slice).off);
}
