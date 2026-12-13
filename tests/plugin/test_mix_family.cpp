// The right panel (mix) and the family block: mute and level are commands of the mix alone, the level drag is one undo
// step and Shift makes it finer, a double click on a slot takes the child, hold and release hear it and go back.
// The engine is an Inline one with the demo, so every command is done before post() returns.
#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <string>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <juce_gui_basics/juce_gui_basics.h>

#include "plugin/engine/Engine.h"
#include "plugin/ui/Editor.h"
#include "plugin/ui/FamilyPanel.h"
#include "plugin/ui/MixPanel.h"
#include "plugin/ui/MotionPrefs.h"
#include "tests/plugin/PluginTestSupport.h"

using namespace tt::plugin;
using namespace tt::plugin::ui;
using Catch::Approx;
using tt::test::plugin_support::makeProcessor;
using tt::test::plugin_support::PluginTestFixture;
using tt::test::plugin_support::Pointer;

namespace
{
struct Rig
{
    explicit Rig (bool demo = true, bool reduced = false) : engine (Engine::Mode::Inline, 7)
    {
        setMotionReducedForTest (reduced);
        if (demo)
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
    MixPanel& mix() { return editor->mixPanel(); }
    FamilyPanel& fam() { return editor->familyPanel(); }
    const UiSnapshot& snap() { return ctx().snap(); }
    void tick (double ms, int times = 1)
    {
        for (int i = 0; i < times; ++i)
            editor->animator().tickForTest (ms);
    }

    Engine engine;
    std::unique_ptr<Processor> proc;
    std::unique_ptr<Editor> editor;
};

// What the pattern is, in a number: the steps and the times of every hit.
double patternKey (const tt::Pattern& p)
{
    double sum = 0.0;
    for (const auto& lane : p.lanes)
    {
        for (std::size_t i = 0; i < lane.on.size(); ++i)
            sum = sum * 1.0000001 + lane.on[i] * static_cast<double> (i + 1);
        for (const auto& h : lane.hits)
            sum = sum * 1.0000001 + h.s + h.t + h.gain + h.slice;
    }
    return sum;
}

bool sameR (const tt::RSet& a, const tt::RSet& b)
{
    for (std::size_t l = 0; l < a.size(); ++l)
        if (a[l].k != b[l].k)
            return false;
    return true;
}

int litterHoles (const UiSnapshot& s)
{
    return static_cast<int> (std::count_if (s.family.begin(), s.family.end(), [] (const FamilySlot& f) { return ! f.present; }));
}

int litBytes (const juce::Image& img, juce::Rectangle<int> area)
{
    int n = 0;
    const juce::Image::BitmapData d (img, juce::Image::BitmapData::readOnly);
    for (int y = area.getY(); y < area.getBottom(); ++y)
        for (int x = area.getX(); x < area.getRight(); ++x)
        {
            const auto c = d.getPixelColour (x, y);
            n += (c.getRed() > 40 || c.getGreen() > 40 || c.getBlue() > 40) ? 1 : 0;
        }
    return n;
}
} // namespace

// ---- the maths and the texts of the page --------------------------------------------------------------------------------

TEST_CASE ("mix: the drag of a level is (dx - dy) * 0.1 dB, Shift 0.02, -36..+6 in steps of 0.1", "[plugin][mix]")
{
    REQUIRE (MixPanel::dragDb (0.0, 20.0, 0.0, false) == Approx (2.0));
    REQUIRE (MixPanel::dragDb (0.0, 0.0, 20.0, false) == Approx (-2.0));           // down lowers
    REQUIRE (MixPanel::dragDb (0.0, 10.0, -10.0, false) == Approx (2.0));          // dx - dy
    REQUIRE (MixPanel::dragDb (0.0, 20.0, 0.0, true) == Approx (0.4));             // Shift: 5 times finer
    REQUIRE (MixPanel::dragDb (0.0, 7.0, 0.0, true) == Approx (0.1));              // 0.14 rounds to 0.1
    REQUIRE (MixPanel::dragDb (0.0, 2.0, 0.0, true) == Approx (0.0));              // 0.04 rounds to 0
    REQUIRE (MixPanel::dragDb (0.0, 500.0, 0.0, false) == Approx (6.0));           // the top
    REQUIRE (MixPanel::dragDb (0.0, -900.0, 0.0, false) == Approx (-36.0));        // the bottom
    REQUIRE (MixPanel::dragDb (-2.0, 3.0, 0.0, false) == Approx (-1.7));
}

TEST_CASE ("mix: the texts are those of the page", "[plugin][mix]")
{
    REQUIRE (MixPanel::dbText (0.0) == "0.0 dB");
    REQUIRE (MixPanel::dbText (-0.0) == "0.0 dB");
    REQUIRE (MixPanel::dbText (1.5) == "+1.5 dB");
    REQUIRE (MixPanel::dbText (-6.0) == "-6.0 dB");
    REQUIRE (MixPanel::dbText (-36.0) == "-36.0 dB");

    tt::Snd sn;
    REQUIRE (MixPanel::paramsText (sn).isEmpty());                    // neutral: no line
    sn.pitch = 3;
    REQUIRE (MixPanel::paramsText (sn) == "+3 st");
    sn.pitch = -2;
    sn.decay = 0.5;
    sn.tone = -0.4;
    sn.space = 0.25;
    REQUIRE (MixPanel::paramsText (sn) == juce::String::fromUTF8 ("-2 st \xC2\xB7 decay 50% \xC2\xB7 dark \xC2\xB7 space 25%"));
    sn = {};
    sn.decay = 0.98;                                                  // not under 0.98
    sn.tone = 0.05;                                                   // not over 0.05
    REQUIRE (MixPanel::paramsText (sn).isEmpty());
    sn.tone = 0.3;
    REQUIRE (MixPanel::paramsText (sn) == "bright");
}

TEST_CASE ("mix: the geometry is the grid of the page", "[plugin][mix]")
{
    REQUIRE (MixPanel::rowRect (0).getY() == 40.0f);
    REQUIRE (MixPanel::rowRect (4).getBottom() == 320.0f);
    REQUIRE (MixPanel::stemRect (2).getWidth() == 200.0f);
    REQUIRE (MixPanel::stemRect (2).getHeight() == 40.0f);
    REQUIRE (MixPanel::spotAt (MixPanel::glyphRect (3).getCentre()) == MixPanel::Spot { 3, MixPanel::Part::glyph });
    REQUIRE (MixPanel::spotAt (MixPanel::dbRect (1).getCentre()) == MixPanel::Spot { 1, MixPanel::Part::db });
    REQUIRE (MixPanel::spotAt (MixPanel::lockRect (4).getCentre()) == MixPanel::Spot { 4, MixPanel::Part::lock });
    REQUIRE (MixPanel::spotAt (MixPanel::stemRect (0).getCentre()) == MixPanel::Spot { 0, MixPanel::Part::stem });   // the wave is a control
    REQUIRE (MixPanel::spotAt ({ 20.0f, 10.0f }).lane == -1);
}

// ---- mute and level are the mix alone ------------------------------------------------------------------------------------

TEST_CASE_METHOD (PluginTestFixture, "mix: a click on the glyph mutes the lane, the pattern stays and the mix is made again", "[plugin][mix]")
{
    Rig rig;
    const auto before = rig.ctx().snapPtr();
    REQUIRE (before->main != nullptr);
    REQUIRE_FALSE (before->S.lanes[1].mute);
    const double key = patternKey (before->main->pat);

    Pointer m (rig.mix());
    m.click (MixPanel::glyphRect (1).getCentre());

    const auto after = rig.ctx().snapPtr();
    REQUIRE (after->S.lanes[1].mute);
    REQUIRE (after->canUndo);
    REQUIRE (patternKey (after->main->pat) == key);                   // the same pattern
    REQUIRE (sameR (*after->R, *before->R));                           // the same hits to pick from
    REQUIRE (after->main->stems == before->main->stems);               // the stems are not made again
    REQUIRE (after->main->mix != before->main->mix);                   // the mix is another one
    REQUIRE (after->main->mix != nullptr);

    m.click (MixPanel::glyphRect (1).getCentre());                     // a second click switches it on again
    REQUIRE_FALSE (rig.snap().S.lanes[1].mute);
    REQUIRE (patternKey (rig.snap().main->pat) == key);
}

TEST_CASE_METHOD (PluginTestFixture, "mix: the click on a lock toggles it, says so and makes an undo step", "[plugin][mix]")
{
    Rig rig;
    juce::String said;
    auto c = rig.ctx().onMessage.connect ([&said] (const juce::String& t) { said = t; });
    Pointer m (rig.mix());
    m.click (MixPanel::lockRect (2).getCentre());
    REQUIRE (rig.snap().S.lanes[2].lock);
    REQUIRE (said == "percs: locked");
    REQUIRE (rig.snap().canUndo);
    m.click (MixPanel::lockRect (2).getCentre());
    REQUIRE_FALSE (rig.snap().S.lanes[2].lock);
    REQUIRE (said == "percs: free");
}

TEST_CASE_METHOD (PluginTestFixture, "mix: a drag on the level is one undo step, Shift makes it finer, a double click gives 0 dB", "[plugin][mix]")
{
    Rig rig;
    REQUIRE (rig.snap().S.lanes[0].db == Approx (0.0));
    const double key = patternKey (rig.snap().main->pat);

    Pointer m (rig.mix());
    m.down (MixPanel::dbRect (0).getCentre());
    m.dragBy (20.0f, 0.0f);
    REQUIRE (rig.mix().dragging());
    REQUIRE (rig.mix().shownDb (0) == Approx (2.0));
    m.up (MixPanel::dbRect (0).getCentre() + juce::Point<float> (20.0f, 0.0f), true);
    REQUIRE_FALSE (rig.mix().dragging());
    REQUIRE (rig.snap().S.lanes[0].db == Approx (2.0));
    REQUIRE (patternKey (rig.snap().main->pat) == key);                // the level is the mix alone
    REQUIRE (MixPanel::dbText (rig.snap().S.lanes[0].db) == "+2.0 dB");

    rig.ctx().post (cmd::Undo {});                                     // the whole drag was one step
    REQUIRE (rig.snap().S.lanes[0].db == Approx (0.0));

    m.down (MixPanel::dbRect (0).getCentre());                         // the same 20 px with Shift
    m.dragBy (20.0f, 0.0f, true);
    m.up (MixPanel::dbRect (0).getCentre() + juce::Point<float> (20.0f, 0.0f), true);
    REQUIRE (rig.snap().S.lanes[0].db == Approx (0.4));

    m.doubleClick (MixPanel::dbRect (0).getCentre());
    REQUIRE (rig.snap().S.lanes[0].db == Approx (0.0));
    REQUIRE (rig.snap().canUndo);
    rig.ctx().post (cmd::Undo {});                                     // the double click is a step too
    REQUIRE (rig.snap().S.lanes[0].db == Approx (0.4));
}

TEST_CASE_METHOD (PluginTestFixture, "mix: the wave is the level: drag up or down, the handle, Escape, double click", "[plugin][mix]")
{
    Rig rig;
    const auto at = MixPanel::stemRect (1).getCentre();
    const double key = patternKey (rig.snap().main->pat);
    Pointer m (rig.mix());

    // Under the mouse the handle shows, at the top of a full scale wave of that level.
    rig.mix().mouseMove (m.ev (at, false, 0, false));
    REQUIRE (rig.mix().showsHandle (1));
    REQUIRE_FALSE (rig.mix().showsHandle (0));
    REQUIRE (MixPanel::handleY (0.0) == Approx (20.0 - 0.8 * 17.0));
    REQUIRE (MixPanel::handleY (6.0) == Approx (3.0));
    REQUIRE (MixPanel::handleY (-12.0) > MixPanel::handleY (0.0));
    REQUIRE (MixPanel::handleY (0.0, 0.5f) == Approx (20.0 - 0.4 * 17.0));   // on the top of a wave that peaks at 0.5

    // A click and a 2 px wobble move nothing.
    m.down (at);
    m.drag (at + juce::Point<float> (0.0f, 2.0f));
    m.up (at, true);
    REQUIRE_FALSE (rig.snap().canUndo);

    // 10 px up: +3 dB; one undo step; the beat is the same.
    m.down (at);
    m.dragBy (4.0f, -10.0f);
    REQUIRE (rig.mix().dragging());
    REQUIRE (rig.mix().showsHandle (1));
    REQUIRE (rig.mix().shownDb (1) == Approx (3.0));
    m.up (at + juce::Point<float> (4.0f, -10.0f), true);
    REQUIRE (rig.snap().S.lanes[1].db == Approx (3.0));
    REQUIRE (patternKey (rig.snap().main->pat) == key);
    rig.ctx().post (cmd::Undo {});
    REQUIRE (rig.snap().S.lanes[1].db == Approx (0.0));

    // Down with Shift: finer. Far down: never under -36.
    m.down (at);
    m.dragBy (0.0f, 10.0f, true);
    m.up (at, true);
    REQUIRE (rig.snap().S.lanes[1].db == Approx (-0.6));
    m.down (at);
    m.dragBy (0.0f, 400.0f);
    m.up (at, true);
    REQUIRE (rig.snap().S.lanes[1].db == Approx (MixPanel::kDbMin));

    // Escape during a drag puts the level back and leaves no step.
    m.doubleClick (at);
    REQUIRE (rig.snap().S.lanes[1].db == Approx (0.0));
    const auto undoDepth = rig.snap().canUndo;
    m.down (at);
    m.dragBy (0.0f, -10.0f);
    REQUIRE (rig.snap().S.lanes[1].db == Approx (3.0));
    REQUIRE (rig.mix().handleKey (juce::KeyPress (juce::KeyPress::escapeKey)));
    REQUIRE_FALSE (rig.mix().dragging());
    REQUIRE (rig.snap().S.lanes[1].db == Approx (0.0));
    m.drag (at + juce::Point<float> (0.0f, -30.0f));   // the rest of that drag does nothing
    m.up (at, true);
    REQUIRE (rig.snap().S.lanes[1].db == Approx (0.0));
    REQUIRE (rig.snap().canUndo == undoDepth);
    REQUIRE_FALSE (rig.mix().handleKey (juce::KeyPress (juce::KeyPress::escapeKey)));   // no drag: not taken
}

TEST_CASE_METHOD (PluginTestFixture, "mix: a press that does not move the level makes no undo step", "[plugin][mix]")
{
    Rig rig;
    REQUIRE_FALSE (rig.snap().canUndo);
    Pointer m (rig.mix());
    m.down (MixPanel::dbRect (3).getCentre());
    m.drag (MixPanel::dbRect (3).getCentre() + juce::Point<float> (1.0f, 0.0f), true);   // Shift: 0.02 dB rounds to 0
    m.up (MixPanel::dbRect (3).getCentre(), true);
    REQUIRE_FALSE (rig.snap().canUndo);
    REQUIRE (rig.snap().S.lanes[3].db == Approx (0.0));
}

TEST_CASE_METHOD (PluginTestFixture, "mix: the title shows the peak of the main beat", "[plugin][mix]")
{
    Rig rig;
    const auto& s = rig.snap();
    const juce::String t = MixPanel::peakText (s);
    REQUIRE (t.endsWith (" dB"));
    REQUIRE (t.getFloatValue() == Approx (20.0 * std::log10 (std::max (1e-6, s.main->peak))).margin (0.06));

    Rig none (false);
    REQUIRE (MixPanel::peakText (none.snap()).isEmpty());
}

// ---- the glyph grows on a hit -------------------------------------------------------------------------------------------------

TEST_CASE_METHOD (PluginTestFixture, "mix: a hit makes the glyph grow to 1 + 0.4 * gain and fall back in 200 ms", "[plugin][mix]")
{
    Rig rig;
    REQUIRE (rig.mix().glyphScale (0) == Approx (1.0));
    rig.ctx().emitHit (0, 0.5f);
    REQUIRE (rig.mix().glyphScale (0) == Approx (1.2));
    REQUIRE (rig.mix().glyphScale (1) == Approx (1.0));
    REQUIRE (rig.editor->animator().running());
    rig.tick (50.0);
    const double mid = rig.mix().glyphScale (0);
    REQUIRE (mid < 1.2);
    REQUIRE (mid > 1.0);
    rig.tick (100.0, 2);                                               // 250 ms
    REQUIRE (rig.mix().glyphScale (0) == Approx (1.0));
    rig.tick (16.0);
    REQUIRE_FALSE (rig.editor->animator().running());                  // nothing asks for frames when it is over
}

TEST_CASE_METHOD (PluginTestFixture, "mix: with reduced motion a hit changes nothing", "[plugin][mix]")
{
    Rig rig (true, true);
    rig.ctx().emitHit (0, 1.0f);
    REQUIRE (rig.mix().glyphScale (0) == Approx (1.0));
    rig.tick (16.0);
    REQUIRE (rig.mix().glyphScale (0) == Approx (1.0));
}

// ---- the family ------------------------------------------------------------------------------------------------------------------

TEST_CASE_METHOD (PluginTestFixture, "family: the slots are 90 x 50 in two rows of four", "[plugin][family]")
{
    REQUIRE (FamilyPanel::slotRect (0) == juce::Rectangle<float> (18.0f, 28.0f, 90.0f, 50.0f));
    REQUIRE (FamilyPanel::slotRect (3) == juce::Rectangle<float> (312.0f, 28.0f, 90.0f, 50.0f));
    REQUIRE (FamilyPanel::slotRect (4) == juce::Rectangle<float> (18.0f, 86.0f, 90.0f, 50.0f));
    REQUIRE (FamilyPanel::slotAt (FamilyPanel::slotRect (6).getCentre()) == 6);
    REQUIRE (FamilyPanel::slotAt ({ 110.0f, 40.0f }) == -1);           // the gap
}

TEST_CASE_METHOD (PluginTestFixture, "family: a double click on a slot takes the child: R changes, one undo step, the slot says taken", "[plugin][family]")
{
    Rig rig;
    REQUIRE (rig.snap().family[2].present);
    REQUIRE (litterHoles (rig.snap()) == 0);
    const auto before = rig.ctx().snapPtr();
    REQUIRE_FALSE (before->canUndo);

    juce::String said;
    auto c = rig.ctx().onMessage.connect ([&said] (const juce::String& t) { said = t; });
    Pointer m (rig.fam());
    m.doubleClick (FamilyPanel::slotRect (2).getCentre());

    const auto after = rig.ctx().snapPtr();
    REQUIRE_FALSE (sameR (*after->R, *before->R));                                 // R is the child now
    REQUIRE (after->canUndo);
    REQUIRE_FALSE (after->family[2].present);
    REQUIRE (rig.fam().isTaken (2));
    REQUIRE_FALSE (rig.fam().isTaken (3));
    REQUIRE (said == "took child 3");
    REQUIRE (after->heldChild == -1);                                  // the double click ends with the release

    rig.ctx().post (cmd::Undo {});                                     // one step takes it back
    REQUIRE (sameR (*rig.snap().R, *before->R));
    REQUIRE_FALSE (rig.snap().canUndo);
}

TEST_CASE_METHOD (PluginTestFixture, "family: hold hears the child, release goes back to the main beat", "[plugin][family]")
{
    Rig rig;
    const auto main = rig.snap().main;
    REQUIRE (rig.snap().heldChild == -1);
    REQUIRE (rig.snap().current() == main.get());

    Pointer m (rig.fam());
    const auto at = FamilyPanel::slotRect (4).getCentre();
    m.down (at);
    REQUIRE (rig.fam().heldSlot() == 4);
    REQUIRE (rig.snap().heldChild == 4);
    REQUIRE (rig.snap().audition != nullptr);
    REQUIRE (rig.snap().current() == rig.snap().audition.get());
    REQUIRE (rig.snap().current() != main.get());
    REQUIRE (rig.engine.playView().wantPlay.load());                   // the loop plays while it is held
    REQUIRE (rig.snap().main == main);                                 // the main beat is not touched
    REQUIRE_FALSE (rig.snap().canUndo);                                // hearing is no undo step

    m.up (at);
    REQUIRE (rig.fam().heldSlot() == -1);
    REQUIRE (rig.snap().heldChild == -1);
    REQUIRE (rig.snap().audition == nullptr);
    REQUIRE (rig.snap().current() == main.get());                      // the main loop again
}

TEST_CASE_METHOD (PluginTestFixture, "family: a press between the slots or on a taken slot hears nothing", "[plugin][family]")
{
    Rig rig;
    Pointer m (rig.fam());
    m.click ({ 110.0f, 40.0f });
    REQUIRE (rig.snap().heldChild == -1);
    m.doubleClick (FamilyPanel::slotRect (1).getCentre());
    REQUIRE_FALSE (rig.snap().family[1].present);
    const auto generation = rig.snap().generation;
    m.down (FamilyPanel::slotRect (1).getCentre());                    // taken: nothing to hold
    REQUIRE (rig.fam().heldSlot() == -1);
    m.up (FamilyPanel::slotRect (1).getCentre());
    REQUIRE (rig.snap().generation == generation);
}

TEST_CASE_METHOD (PluginTestFixture, "family: new litter makes eight children and the slots come one after the other", "[plugin][family]")
{
    Rig rig;
    Pointer m (rig.fam());
    m.doubleClick (FamilyPanel::slotRect (0).getCentre());
    REQUIRE (litterHoles (rig.snap()) == 1);
    rig.tick (16.0, 40);                                               // the first litter's animation, if any, is over
    REQUIRE_FALSE (rig.fam().appearing());

    juce::String said;
    auto c = rig.ctx().onMessage.connect ([&said] (const juce::String& t) { said = t; });
    m.click (FamilyPanel::litterRect().getCentre());
    REQUIRE (litterHoles (rig.snap()) == 0);
    REQUIRE (said == "eight new children");
    REQUIRE_FALSE (rig.fam().isTaken (0));
    REQUIRE (rig.fam().appearing());
    REQUIRE (rig.fam().appearProgress (0) == Approx (0.0));            // fill backwards: hidden until its turn
    rig.tick (35.0);
    REQUIRE (rig.fam().appearProgress (0) > 0.0f);
    REQUIRE (rig.fam().appearProgress (1) == Approx (0.0));            // 35 ms apart
    rig.tick (100.0, 3);                                               // 335 ms: the first is done (280), the last (from 245) is on its way
    REQUIRE (rig.fam().appearProgress (0) == Approx (1.0));
    REQUIRE (rig.fam().appearProgress (7) > 0.0f);
    REQUIRE (rig.fam().appearProgress (7) < 1.0f);
    rig.tick (100.0, 3);                                               // 635 ms > 7 * 35 + 280
    REQUIRE (rig.fam().appearProgress (7) == Approx (1.0));
    rig.tick (16.0);
    REQUIRE_FALSE (rig.fam().appearing());
}

TEST_CASE_METHOD (PluginTestFixture, "family: with reduced motion the slots just appear", "[plugin][family]")
{
    Rig rig (true, true);
    Pointer m (rig.fam());
    m.click (FamilyPanel::litterRect().getCentre());
    REQUIRE_FALSE (rig.fam().appearing());
    REQUIRE (rig.fam().appearProgress (7) == Approx (1.0));
}

// ---- the picture --------------------------------------------------------------------------------------------------------------------

TEST_CASE_METHOD (PluginTestFixture, "mix and family: the stems and the thumbnails are drawn", "[plugin][mix][family]")
{
    Rig rig;
    rig.tick (16.0, 30);
    const auto mixImg = rig.mix().createComponentSnapshot (rig.mix().getLocalBounds(), false, 1.0f);
    for (int l = 0; l < 5; ++l)
        if (! rig.snap().main->pools[static_cast<std::size_t> (l)].empty())
            REQUIRE (litBytes (mixImg, MixPanel::stemRect (l).toNearestInt()) > 20);

    const auto famImg = rig.fam().createComponentSnapshot (rig.fam().getLocalBounds(), false, 1.0f);
    REQUIRE (litBytes (famImg, FamilyPanel::slotRect (0).toNearestInt()) > 10);
    REQUIRE (litBytes (famImg, FamilyPanel::slotRect (7).toNearestInt()) > 10);

    rig.mix().glyphScale (0);
    Pointer m (rig.mix());
    m.click (MixPanel::glyphRect (0).getCentre());                     // switched off: the stem is grey, still drawn
    const auto off = rig.mix().createComponentSnapshot (rig.mix().getLocalBounds(), false, 1.0f);
    REQUIRE (litBytes (off, MixPanel::stemRect (0).toNearestInt()) > 20);
}
