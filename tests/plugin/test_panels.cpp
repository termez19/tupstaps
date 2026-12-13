// The four settings panels (src/plugin/ui/PanelGroove.*, PanelFeel.*, PanelSound.*, PanelDirt.*): the chips and the sliders
// change the session through the commands, a slider drag is one undo step, the tempo row only shows the host's tempo.
// The mouse events are sent straight into the components' handlers (no window). The engine is an Inline one with the demo.
#include <algorithm>
#include <cmath>
#include <memory>
#include <string>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <juce_gui_basics/juce_gui_basics.h>

#include "core/styles.h"
#include "plugin/engine/Engine.h"
#include "plugin/ui/Editor.h"
#include "plugin/ui/MotionPrefs.h"
#include "plugin/ui/PanelDirt.h"
#include "plugin/ui/PanelFeel.h"
#include "plugin/ui/PanelGroove.h"
#include "plugin/ui/PanelHost.h"
#include "plugin/ui/PanelSound.h"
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
    PanelGroove& groove() { return static_cast<PanelGroove&> (editor->panelHost().panel (PanelId::groove)); }
    PanelFeel& feel() { return static_cast<PanelFeel&> (editor->panelHost().panel (PanelId::feel)); }
    PanelSound& sound() { return static_cast<PanelSound&> (editor->panelHost().panel (PanelId::sound)); }
    PanelDirt& dirt() { return static_cast<PanelDirt&> (editor->panelHost().panel (PanelId::dirt)); }
    std::shared_ptr<const UiSnapshot> snapPtr() { return engine.snapshot(); }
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

    juce::MouseEvent ev (juce::Point<float> p, bool dragged) const
    {
        return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), p,
                                 juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, t,
                                 downPos, t, 1, dragged);
    }
    void down (juce::Point<float> p) { downPos = p; c.mouseDown (ev (p, false)); }
    void drag (juce::Point<float> p) { c.mouseDrag (ev (p, true)); }
    void up (juce::Point<float> p, bool dragged) { c.mouseUp (ev (p, dragged)); }
    void click (juce::Point<float> p) { down (p); up (p, false); }
};

// press in the middle of the track, pull by dx px in two steps, release
void dragSlider (SliderRow& s, float dx)
{
    Pointer m (s);
    const auto track = SliderRow::trackRect (static_cast<float> (s.getWidth()));
    const juce::Point<float> start (track.getCentreX(), 11.0f);
    m.down (start);
    m.drag (start + juce::Point<float> (dx * 0.5f, 0.0f));
    m.drag (start + juce::Point<float> (dx, 0.0f));
    m.up (start + juce::Point<float> (dx, 0.0f), true);
}

bool sameCurve (const std::vector<tt::CurvePt>& a, const std::vector<tt::CurvePt>& b)
{
    if (a.size() != b.size())
        return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (a[i].x != b[i].x || a[i].y != b[i].y)
            return false;
    return true;
}

bool samePattern (const tt::Pattern& a, const tt::Pattern& b)
{
    if (a.steps != b.steps)
        return false;
    for (std::size_t l = 0; l < a.lanes.size(); ++l)
    {
        if (a.lanes[l].on != b.lanes[l].on || a.lanes[l].rep != b.lanes[l].rep || a.lanes[l].hits.size() != b.lanes[l].hits.size())
            return false;
        for (std::size_t i = 0; i < a.lanes[l].hits.size(); ++i)
            if (a.lanes[l].hits[i].t != b.lanes[l].hits[i].t || a.lanes[l].hits[i].slice != b.lanes[l].hits[i].slice)
                return false;
    }
    return true;
}
} // namespace

// ---- groove ----------------------------------------------------------------------------------------------------------

TEST_CASE_METHOD (PluginTestFixture, "groove panel: a style in the list changes the style and the curves, the genre chip the genre", "[plugin][panels]")
{
    Rig r;
    PanelGroove& p = r.groove();
    r.ctx().post (cmd::SetStyle { "boom bap" });   // the demo comes with a style of its own
    REQUIRE (r.snap().S.style == "boom bap");
    REQUIRE (p.genre().isOn ("boom bap"));
    REQUIRE (p.style().current() == "boom bap");
    REQUIRE (p.styleList().current() == "boom bap");

    p.genre().onClick ("trap");
    REQUIRE (r.snap().S.style == "trap");   // the first style of the genre
    REQUIRE (p.genre().isOn ("trap"));
    REQUIRE (p.style().current() == "trap");
    REQUIRE (p.style().count() == 8);       // trap, trap bounce, drill, phonk, memphis, rage, plugg, detroit
    REQUIRE (p.styleList().count() == 8);

    const auto before = r.snap().S.curves.density;
    REQUIRE (p.styleList().take ("drill"));
    const auto& S = r.snap().S;
    REQUIRE (S.style == "drill");
    REQUIRE (p.style().current() == "drill");
    REQUIRE_FALSE (sameCurve (S.curves.density, before));
    REQUIRE (sameCurve (S.curves.density, tt::styleCurves ("drill", nullptr).density));
    REQUIRE (sameCurve (S.curves.offbeat, tt::styleCurves ("drill", nullptr).offbeat));
}

// Every ChipRow under a component (the lit chips must be visible: an opaque colour).
static void collectChipRows (juce::Component& c, std::vector<ChipRow*>& out)
{
    if (auto* row = dynamic_cast<ChipRow*> (&c))
        out.push_back (row);
    for (auto* child : c.getChildren())
        collectChipRows (*child, out);
}

// How many pixels of a row are clearly its lit colour (bright, saturated, of that hue). Only the lit chip and its glow are
// in that colour: the other chips and the label are grey.
static int litPixels (juce::Component& row, juce::Colour c, float scale)
{
    const auto img = row.createComponentSnapshot (row.getLocalBounds(), true, scale);
    int n = 0;
    for (int y = 0; y < img.getHeight(); ++y)
        for (int x = 0; x < img.getWidth(); ++x)
        {
            const auto px = img.getPixelAt (x, y);
            if (px.getBrightness() > 0.5f && px.getSaturation() > 0.5f && std::abs (px.getHue() - c.getHue()) < 0.06f)
                ++n;
        }
    return n;
}

TEST_CASE_METHOD (PluginTestFixture, "chips: every lit chip of the editor has a visible colour", "[plugin][panels]")
{
    Rig r;
    std::vector<ChipRow*> rows;
    collectChipRows (*r.editor, rows);
    REQUIRE (rows.size() >= 3);   // at least genre, style, hats
    for (auto* row : rows)
    {
        INFO ("chip row " << row->getName() << " colour " << row->colour().toDisplayString (true));
        CHECK (row->colour().getAlpha() == 255);
        CHECK (row->colour().getBrightness() > 0.5f);
    }
}

TEST_CASE_METHOD (PluginTestFixture, "groove panel: the lit genre and style chips are drawn in green for every genre", "[plugin][panels]")
{
    Rig r;
    PanelGroove& p = r.groove();
    r.editor->setSize (1280, 800);
    REQUIRE (p.genre().colour() == accent::main);
    REQUIRE (p.style().colour() == accent::main);
    REQUIRE (p.style().colour().getAlpha() == 255);
    for (const auto& g : tt::genres())
    {
        const juce::String genre = juce::String::fromUTF8 (std::string (g).c_str());
        p.genre().onClick (genre);
        const juce::String style = juce::String::fromUTF8 (r.snap().S.style.c_str());
        INFO ("genre " << genre << ", style " << style);
        REQUIRE (p.genre().isOn (genre));
        REQUIRE (p.style().current() == style);
        for (const float scale : { 1.0f, 2.0f })   // 2 = a Retina screen, where the glows are baked again
        {
            INFO ("scale " << scale);
            CHECK (litPixels (p.genre(), p.genre().colour(), scale) > 10);
            CHECK (litPixels (p.style(), p.style().colour(), scale) > 10);
        }
    }
}

TEST_CASE_METHOD (PluginTestFixture, "groove panel: the source itself is off without a rhythm", "[plugin][panels]")
{
    Rig r;
    PanelGroove& p = r.groove();
    p.genre().onClick ("free");
    REQUIRE (p.style().count() == 2);   // loose and the source itself
    const auto source = juce::String::fromUTF8 (std::string (tt::kSource).c_str());
    REQUIRE (p.styleList().isDisabled (source) == (! r.snap().rhythm.has_value()));
    REQUIRE_FALSE (p.styleList().isDisabled ("loose"));
}

// The tempo text the page shows for a style: "130-150", one number when the range is a point.
static juce::String expectedBpm (const tt::StyleDef& st)
{
    const auto one = [] (double v) { return juce::String (static_cast<int> (v)); };
    return st.bpm[0] == st.bpm[1] ? one (st.bpm[0]) : one (st.bpm[0]) + "-" + one (st.bpm[1]);
}

TEST_CASE_METHOD (PluginTestFixture, "groove panel: the style row opens the list, Esc, a press elsewhere and a pick close it", "[plugin][panels]")
{
    Rig r;
    PanelGroove& p = r.groove();
    r.editor->setSize (1280, 800);
    p.genre().onClick ("trap");
    REQUIRE_FALSE (p.stylesOpen());
    REQUIRE_FALSE (p.styleList().isVisible());

    // the row says "7 styles" and "1 style" for one
    REQUIRE (StylePicker::countText (7) == "7 styles");
    REQUIRE (StylePicker::countText (1) == "1 style");

    // a click on the name opens the list; a click outside the name (the label) does nothing
    Pointer row (p.style());
    row.click ({ 5.0f, 12.0f });
    REQUIRE_FALSE (p.stylesOpen());
    const auto hit = p.style().hitRect();
    row.click (hit.getCentre());
    REQUIRE (p.stylesOpen());
    REQUIRE (p.styleList().isVisible());
    // under the row, inside the panel, over the rows below
    const auto bounds = p.styleList().getBounds();
    REQUIRE (p.getLocalBounds().contains (bounds));
    REQUIRE (bounds.getY() < p.style().getBottom());
    REQUIRE (p.getChildren().getLast() == &p.styleList());

    // a second click on the row closes it
    row.click (hit.getCentre());
    REQUIRE_FALSE (p.stylesOpen());

    // Esc closes it and is taken; with nothing open it is not taken
    row.click (hit.getCentre());
    REQUIRE (p.stylesOpen());
    REQUIRE (p.handleKey (juce::KeyPress (juce::KeyPress::escapeKey)));
    REQUIRE_FALSE (p.stylesOpen());
    REQUIRE_FALSE (p.handleKey (juce::KeyPress (juce::KeyPress::escapeKey)));

    // a press anywhere else closes it, a press on the list or on the row does not
    p.setStylesOpen (true);
    p.pressOutside (&p.styleList());
    p.pressOutside (&p.style());
    REQUIRE (p.stylesOpen());
    p.pressOutside (&p.genre());
    REQUIRE_FALSE (p.stylesOpen());

    // a click on an item takes the style and closes
    p.setStylesOpen (true);
    Pointer list (p.styleList());
    list.click (p.styleList().itemRect (2).getCentre().toFloat());   // trap, trap bounce, drill
    REQUIRE (r.snap().S.style == "drill");
    REQUIRE_FALSE (p.stylesOpen());
    REQUIRE (p.style().current() == "drill");

    // the same style again closes without a command; a click on the hint line takes nothing
    p.setStylesOpen (true);
    p.styleList().take ("drill");
    REQUIRE (r.snap().S.style == "drill");
    REQUIRE_FALSE (p.stylesOpen());
    p.setStylesOpen (true);
    Pointer list2 (p.styleList());
    list2.click ({ 100.0f, static_cast<float> (p.styleList().getHeight() - 8) });
    REQUIRE (p.stylesOpen());
    p.setStylesOpen (false);

    // the list is shut when the panel goes away
    p.setStylesOpen (true);
    p.setVisible (false);
    REQUIRE_FALSE (p.stylesOpen());
    p.setVisible (true);
}

TEST_CASE_METHOD (PluginTestFixture, "groove panel: the list has the tempo of every style of the genre", "[plugin][panels]")
{
    Rig r;
    PanelGroove& p = r.groove();
    p.genre().onClick ("trap");
    int n = 0;
    for (const auto& st : tt::styles())
    {
        if (st.genre != "trap")
            continue;
        ++n;
        const auto name = juce::String::fromUTF8 (st.name.c_str());
        INFO ("style " << st.name);
        REQUIRE (p.styleList().bpmText (name) == expectedBpm (st));
    }
    REQUIRE (n == 8);
    REQUIRE (p.styleList().bpmText ("trap") == "130-150");   // the page's range for trap
    // every genre fits in the panel under the row
    for (const auto& g : tt::genres())
    {
        p.genre().onClick (juce::String::fromUTF8 (std::string (g).c_str()));
        p.setStylesOpen (true);
        INFO ("genre " << std::string (g));
        CHECK (p.getLocalBounds().contains (p.styleList().getBounds()));
        p.setStylesOpen (false);
    }
}

TEST_CASE_METHOD (PluginTestFixture, "groove panel: the source itself in the list cannot be taken without a rhythm", "[plugin][panels]")
{
    Rig r;
    PanelGroove& p = r.groove();
    p.genre().onClick ("free");
    const auto source = juce::String::fromUTF8 (std::string (tt::kSource).c_str());
    const bool has = r.snap().rhythm.has_value();
    const std::string before = r.snap().S.style;
    p.setStylesOpen (true);
    Pointer list (p.styleList());
    list.click (p.styleList().itemRect (1).getCentre().toFloat());   // loose, the source itself
    if (! has)
    {
        REQUIRE (p.styleList().isDisabled (source));
        REQUIRE_FALSE (p.styleList().take (source));
        REQUIRE (r.snap().S.style == before);
        REQUIRE (p.stylesOpen());   // a click on a dim line leaves the list open
    }
    else
    {
        REQUIRE (r.snap().S.style == std::string (tt::kSource));
    }
}

TEST_CASE_METHOD (PluginTestFixture, "groove panel: hats, free steps, rolls and busy", "[plugin][panels]")
{
    Rig r;
    PanelGroove& p = r.groove();

    const std::string hat = r.snap().S.hat;
    p.hats().onClick ("next");
    const std::string next = r.snap().S.hat;
    REQUIRE (next != hat);
    REQUIRE (p.hats().isOn ("cur"));
    p.hats().onClick ("prev");
    REQUIRE (r.snap().S.hat == hat);

    p.freeSteps().onClick();   // no forced step is left (all free): a no-op on a fresh session, but the message comes
    REQUIRE (p.shapeRow (CurveId::density).shapeAt ({ 70.0f, 10.0f }) == 0);   // flat

    const double rolls0 = r.snap().S.rolls;
    REQUIRE (p.rolls().value() == Approx (rolls0));
    dragSlider (p.rolls(), rolls0 < 0.5 ? 80.0f : -80.0f);
    REQUIRE (r.snap().S.rolls != Approx (rolls0));
    r.ctx().post (cmd::Undo {});
    REQUIRE (r.snap().S.rolls == Approx (rolls0));   // one drag, one undo step

    SliderRow& busy = p.busy (3);
    REQUIRE (busy.spec().label == "tones busy");
    const double busy2 = r.snap().S.lanes[2].busy;
    dragSlider (busy, 60.0f);
    REQUIRE (r.snap().S.lanes[3].busy > 1.0);
    REQUIRE (r.snap().S.lanes[2].busy == Approx (busy2));
}

TEST_CASE_METHOD (PluginTestFixture, "groove panel: a shape button draws the curve and picks it", "[plugin][panels]")
{
    Rig r;
    PanelGroove& p = r.groove();
    auto& row = p.shapeRow (CurveId::offbeat);
    row.onPick ("arc");
    const auto& c = r.snap().S.curves.offbeat;
    REQUIRE (c.size() == 3);
    REQUIRE (c[1].x == Approx (0.5));
    REQUIRE (c[1].y == Approx (0.85));
    REQUIRE (r.ctx().ui().curve == CurveId::offbeat);

    // the mouse: the button "break" (5th) of the repeat row
    auto& rep = p.shapeRow (CurveId::repeat);
    Pointer m (rep);
    const auto rects = PanelGroove::ShapeRow::buttonRects();
    REQUIRE (rects.size() == 6);
    m.click (rects[4].getCentre());
    REQUIRE (r.snap().S.curves.repeat.size() == 6);
    REQUIRE (r.ctx().ui().curve == CurveId::repeat);
}

// ---- feel ------------------------------------------------------------------------------------------------------------

TEST_CASE_METHOD (PluginTestFixture, "feel panel: the bars chip changes the number of steps of the pattern", "[plugin][panels]")
{
    Rig r;
    PanelFeel& p = r.feel();
    REQUIRE (r.snap().S.bars == 4);
    REQUIRE (p.bars().isOn ("4"));
    REQUIRE (r.snap().main->pat.steps == 64);

    p.bars().onClick ("2");
    REQUIRE (r.snap().S.bars == 2);
    REQUIRE (p.bars().isOn ("2"));
    REQUIRE_FALSE (p.bars().isOn ("4"));
    REQUIRE (r.snap().main->pat.steps == 32);

    p.bars().onClick ("1");
    REQUIRE (r.snap().main->pat.steps == 16);
}

TEST_CASE_METHOD (PluginTestFixture, "feel panel: sliders, swing grid, tempo lock, the labels of the page", "[plugin][panels]")
{
    Rig r;
    PanelFeel& p = r.feel();

    REQUIRE (p.tempo().valueText() == juce::String (static_cast<int> (r.snap().S.bpm)) + " bpm");
    REQUIRE (p.tight().valueText() == "on grid");
    dragSlider (p.tight(), -400.0f);
    REQUIRE (r.snap().S.tight == Approx (0.0));
    REQUIRE (p.tight().valueText() == "loose");
    r.ctx().post (cmd::Undo {});
    REQUIRE (r.snap().S.tight == Approx (1.0));

    p.swingOn().onClick ("8");
    REQUIRE (r.snap().S.swingGrid == 8);
    REQUIRE (p.swingOn().isOn ("8"));
    p.swingOn().onClick ("16");
    REQUIRE (r.snap().S.swingGrid == 16);

    p.tempoMode().onClick ("locked");
    REQUIRE (r.snap().S.tempoLock);
    REQUIRE (p.tempoMode().isOn ("locked"));
    p.tempoMode().onClick ("follow");
    REQUIRE_FALSE (r.snap().S.tempoLock);

    // the tempo slider moves the tempo by whole beats; a double click is the default 92
    dragSlider (p.tempo(), 60.0f);
    REQUIRE (r.snap().S.bpm > 92.0);
    REQUIRE (r.snap().S.bpm == std::floor (r.snap().S.bpm));
    p.tempo().mouseDoubleClick (juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), { 100.0f, 11.0f },
                                                  juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                                  &p.tempo(), &p.tempo(), juce::Time::getCurrentTime(), { 100.0f, 11.0f },
                                                  juce::Time::getCurrentTime(), 2, false));
    REQUIRE (r.snap().S.bpm == Approx (92.0));
}

TEST_CASE_METHOD (PluginTestFixture, "feel panel: the host leads the tempo, the row only shows it", "[plugin][panels]")
{
    Rig r;
    PanelFeel& p = r.feel();
    REQUIRE_FALSE (p.tempo().isDisplayOnly());

    r.ctx().post (cmd::SetHostTempo { 200.0 });
    REQUIRE (r.snap().hostTempo);
    REQUIRE (p.tempo().isDisplayOnly());
    REQUIRE (p.tempo().valueText() == "200 bpm");
    REQUIRE (p.tempo().value() == Approx (200.0));
    REQUIRE (p.tempo().fraction() == Approx (1.0));   // the fill stands at the end
    REQUIRE (p.tempoMode().isDisabled ("follow"));
    REQUIRE (p.tempoMode().isDisabled ("locked"));

    // no command, whatever is done with the row
    const auto generation = r.snap().generation;
    dragSlider (p.tempo(), -200.0f);
    REQUIRE (p.tempo().onChange != nullptr);
    p.tempo().onChange (100.0);
    p.tempoMode().mouseUp (juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), { 80.0f, 12.0f },
                                             juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                             &p.tempoMode(), &p.tempoMode(), juce::Time::getCurrentTime(), { 80.0f, 12.0f },
                                             juce::Time::getCurrentTime(), 1, false));
    REQUIRE (r.snap().generation == generation);
    REQUIRE (r.snap().S.bpm == Approx (200.0));
    REQUIRE (p.tempo().value() == Approx (200.0));
    REQUIRE_FALSE (r.ctx().inGesture());

    // below the range: the number as it is, the fill at the start; a fraction is shown without the unit when it does not fit
    r.ctx().post (cmd::SetHostTempo { 20.0 });
    REQUIRE (p.tempo().valueText() == "20 bpm");
    REQUIRE (p.tempo().fraction() == Approx (0.0));
    REQUIRE (PanelFeel::hostTempoText (99.5) == "99.5");
    REQUIRE (PanelFeel::hostTempoText (120.0) == "120 bpm");
    REQUIRE (PanelFeel::hostTempoText (400.0) == "400 bpm");

    // the host lets go: the row is a slider again and the chips work
    r.ctx().post (cmd::SetHostTempo { std::nullopt });
    REQUIRE_FALSE (p.tempo().isDisplayOnly());
    REQUIRE_FALSE (p.tempoMode().isDisabled ("locked"));
}

// ---- sound -----------------------------------------------------------------------------------------------------------

TEST_CASE_METHOD (PluginTestFixture, "sound panel: the lane chip picks the lane, the sliders shape it", "[plugin][panels]")
{
    Rig r;
    PanelSound& p = r.sound();
    REQUIRE (r.ctx().ui().soundLane == 0);
    REQUIRE (p.lane().isOn ("0"));

    p.lane().onClick ("2");   // percs
    REQUIRE (r.ctx().ui().soundLane == 2);
    REQUIRE (p.lane().isOn ("2"));
    REQUIRE_FALSE (p.lane().isOn ("0"));

    r.ctx().post (cmd::SetSnd { 2, SndParam::pitch, 0.0 });
    const double pitch0 = r.snap().S.snd[0].pitch, decay2 = r.snap().S.snd[2].decay;
    dragSlider (p.pitch(), 70.0f);
    REQUIRE (r.snap().S.snd[2].pitch > 0.0);
    REQUIRE (r.snap().S.snd[0].pitch == Approx (pitch0));
    REQUIRE (p.pitch().valueText().startsWith ("+"));
    r.ctx().post (cmd::Undo {});
    REQUIRE (r.snap().S.snd[2].pitch == Approx (0.0));

    // the sliders of another lane are the ones the panel shows
    p.lane().onClick ("4");
    r.ctx().post (cmd::SetSnd { 4, SndParam::decay, 1.0 });
    dragSlider (p.decay(), -100.0f);
    REQUIRE (r.snap().S.snd[4].decay < 1.0);
    REQUIRE (r.snap().S.snd[2].decay == Approx (decay2));
}

TEST_CASE_METHOD (PluginTestFixture, "sound panel: space does not change the pattern", "[plugin][panels]")
{
    Rig r;
    PanelSound& p = r.sound();
    REQUIRE (r.snapPtr()->main != nullptr);

    r.ctx().post (cmd::SetSnd { 0, SndParam::space, 0.0 });
    const auto before = r.snapPtr();
    dragSlider (p.space(), 120.0f);
    const auto after = r.snapPtr();
    REQUIRE (after->S.snd[0].space > 0.0);
    REQUIRE (after->main != nullptr);
    REQUIRE (samePattern (before->main->pat, after->main->pat));
    REQUIRE (after->main->pat.steps == before->main->pat.steps);

    REQUIRE (p.space().valueText().endsWith ("%"));
}

TEST_CASE_METHOD (PluginTestFixture, "sound panel: tape sliders, tape on chips, the labels of the page", "[plugin][panels]")
{
    Rig r;
    PanelSound& p = r.sound();

    REQUIRE (p.tape().valueText() == "60%");
    dragSlider (p.tape(), 100.0f);
    REQUIRE (r.snap().S.tape.amt > 0.6);
    dragSlider (p.pitchSpread(), 80.0f);
    REQUIRE (r.snap().S.tape.pitch > 0.0);
    REQUIRE (p.pitchSpread().valueText().startsWith (juce::String::fromUTF8 ("\xC2\xB1")));

    const bool was = r.snap().S.tape.lanes[0];
    p.tapeOn().onClick ("0");
    REQUIRE (r.snap().S.tape.lanes[0] == ! was);
    REQUIRE (p.tapeOn().isOn ("0") == ! was);
    p.tapeOn().onClick ("0");
    REQUIRE (r.snap().S.tape.lanes[0] == was);

    REQUIRE (PanelSound::toneText (0.0) == "flat");
    REQUIRE (PanelSound::toneText (-0.5) == "dark 50%");
    REQUIRE (PanelSound::toneText (0.5) == "bright 50%");
    REQUIRE (PanelSound::pitchText (3.0) == "+3 st");
    REQUIRE (PanelSound::pitchText (-3.0) == "-3 st");
    REQUIRE (PanelSound::pitchText (0.0) == "0 st");
}

// ---- dirt ------------------------------------------------------------------------------------------------------------

TEST_CASE_METHOD (PluginTestFixture, "dirt panel: amount and the three characters", "[plugin][panels]")
{
    Rig r;
    PanelDirt& p = r.dirt();
    REQUIRE (p.character().count() == 3);
    REQUIRE (p.character().isOn ("soft"));

    p.character().onClick ("fold");
    REQUIRE (r.snap().S.dirt.ch == "fold");
    REQUIRE (p.character().isOn ("fold"));
    REQUIRE_FALSE (p.character().isOn ("soft"));

    r.ctx().post (cmd::SetParam { Param::dirtAmt, 0.0 });
    dragSlider (p.amount(), 100.0f);
    REQUIRE (r.snap().S.dirt.amt > 0.0);
    REQUIRE (p.amount().valueText().endsWith ("%"));
    r.ctx().post (cmd::Undo {});
    REQUIRE (r.snap().S.dirt.amt == Approx (0.0));

    // the page's remark about the badoom characters is not carried over
    REQUIRE_FALSE (PanelDirt::blurb().containsIgnoreCase ("badoom"));
}
