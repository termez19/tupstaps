// The editor frame: the layout of the page, the context that carries the snapshots and the signals, the panel host,
// the drop of a file, the playhead and the keys. The engine is an Inline one with the demo, so every command is done
// before post() returns and the listeners are called in this thread.
#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <juce_gui_basics/juce_gui_basics.h>

#include "plugin/engine/Engine.h"
#include "plugin/ui/CurveLayer.h"
#include "plugin/ui/DropOverlay.h"
#include "plugin/ui/Editor.h"
#include "plugin/ui/ExportPopover.h"
#include "plugin/ui/FamilyPanel.h"
#include "plugin/ui/FxLayer.h"
#include "plugin/ui/HelpOverlay.h"
#include "plugin/ui/IconRow.h"
#include "plugin/ui/Legend.h"
#include "plugin/ui/Logo.h"
#include "plugin/ui/MixPanel.h"
#include "plugin/ui/MotionPrefs.h"
#include "plugin/ui/PanelHost.h"
#include "plugin/ui/Playhead.h"
#include "plugin/ui/Readout.h"
#include "plugin/ui/StageGeom.h"
#include "plugin/ui/StageView.h"
#include "plugin/ui/StepLayer.h"
#include "plugin/ui/Theme.h"
#include "plugin/ui/TopBar.h"
#include "tests/plugin/PluginTestSupport.h"

using namespace tt::plugin;
using namespace tt::plugin::ui;
using Catch::Approx;
using tt::test::plugin_support::makeProcessor;
using tt::test::plugin_support::PluginTestFixture;

namespace
{
// An Inline engine with the demo, a processor and the editor on the engine, the clock by hand.
struct Rig
{
    explicit Rig (bool demo = true) : engine (Engine::Mode::Inline, 7)
    {
        setMotionReducedForTest (false);
        if (demo)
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
    void tick (double ms, int times = 1)
    {
        for (int i = 0; i < times; ++i)
            editor->animator().tickForTest (ms);
    }

    Engine engine;
    std::unique_ptr<Processor> proc;
    std::unique_ptr<Editor> editor;
};

// Bounds of a component in the px of the logical frame.
juce::Rectangle<int> inFrame (Editor& ed, juce::Component& c)
{
    return ed.frame().getLocalArea (&c, c.getLocalBounds());
}
} // namespace

TEST_CASE_METHOD (PluginTestFixture, "editor: opens on an inline engine with the demo", "[plugin][editor]")
{
    Rig rig;
    REQUIRE (rig.ctx().snap().hasSource);
    REQUIRE (rig.ctx().snap().main != nullptr);
    REQUIRE (&rig.ctx().engine == &rig.engine);
    REQUIRE (rig.editor->getWidth() == Editor::kDefaultW);
    REQUIRE (rig.editor->getHeight() == Editor::kDefaultH);
    REQUIRE (rig.ctx().ui().panel == PanelId::groove);
    REQUIRE (rig.ctx().ui().curve == CurveId::density);
    REQUIRE (rig.ctx().ui().snap == "beat");
    REQUIRE (rig.ctx().ui().soundLane == 0);
    REQUIRE (rig.ctx().tipLayer() != nullptr);
    REQUIRE_FALSE (rig.editor->animator().running());   // an idle editor asks for no frames
}

TEST_CASE_METHOD (PluginTestFixture, "editor: opens without a source too", "[plugin][editor]")
{
    Rig rig (false);
    REQUIRE_FALSE (rig.ctx().snap().hasSource);
    rig.editor->setSize (1280, 800);
    const auto img = rig.editor->createComponentSnapshot (rig.editor->getLocalBounds(), true, 1.0f);
    REQUIRE (img.getWidth() == 1280);
    REQUIRE (rig.editor->panelHost().valueText().empty() == false);   // groove: the style
    rig.ctx().setPanel (PanelId::source);
    REQUIRE (rig.editor->panelHost().valueText().empty());            // no source: nothing
}

TEST_CASE_METHOD (PluginTestFixture, "editor: the layout is the page's", "[plugin][editor]")
{
    Rig rig;
    Editor& ed = *rig.editor;
    ed.setSize (frame::w, frame::h);
    REQUIRE (ed.scale() == Approx (1.0f));

    REQUIRE (inFrame (ed, ed.topBar()) == juce::Rectangle<int> (20, 0, 1240, 44));
    REQUIRE (inFrame (ed, ed.logo()) == juce::Rectangle<int> (20, 9, 120, 26));
    const juce::Rectangle<int> stage (20, 48, 1240, 392);
    REQUIRE (inFrame (ed, ed.stageBox()) == stage.expanded (1));
    REQUIRE (inFrame (ed, ed.stageView()) == stage);
    REQUIRE (inFrame (ed, ed.curveLayer()) == stage);
    REQUIRE (inFrame (ed, ed.stepLayer()) == stage);
    REQUIRE (inFrame (ed, ed.playhead()) == stage);
    REQUIRE (inFrame (ed, ed.fxLayer()) == stage);
    // the editor hands out 800 px; the line of the legend ends further right, so Legend widens itself (Legend::kWidth)
    REQUIRE (inFrame (ed, ed.legend()) == juce::Rectangle<int> (20, 48, Legend::kWidth, 36));
    REQUIRE (inFrame (ed, ed.readout()) == juce::Rectangle<int> (640, 48, 620, 36));
    REQUIRE (inFrame (ed, ed.iconRow()) == juce::Rectangle<int> (20, 452, 420, 152));
    REQUIRE (inFrame (ed, ed.familyPanel()) == juce::Rectangle<int> (20, 604, 420, 184));
    REQUIRE (inFrame (ed, ed.panelHost()) == juce::Rectangle<int> (454, 452, 420, 336));
    REQUIRE (inFrame (ed, ed.mixPanel()) == juce::Rectangle<int> (888, 452, 372, 336));
    REQUIRE (inFrame (ed, ed.helpOverlay()) == frame::bounds());
    REQUIRE (inFrame (ed, ed.exportPopover()) == frame::bounds());
    REQUIRE (inFrame (ed, ed.dropOverlay()) == frame::bounds());
    REQUIRE (inFrame (ed, ed.panelHost().panel (PanelId::dirt)) == juce::Rectangle<int> (472, 492, 384, 284));

    // The zones of the two layers that share the stage are those of StageGeom.h.
    const auto cz = ed.curveLayer().zone();
    REQUIRE (cz.getX() == static_cast<int> (stage::TL));
    REQUIRE (cz.getRight() == static_cast<int> (stage::TR));
    REQUIRE (cz.getY() == static_cast<int> (stage::WY0 - stage::CURVE_PAD));
    REQUIRE (cz.getBottom() == static_cast<int> (stage::WY1 + stage::CURVE_PAD));
    const auto sz = ed.stepLayer().zone();
    REQUIRE (sz.getY() == static_cast<int> (stage::LY0));
    REQUIRE (sz.getBottom() == static_cast<int> (stage::LAST));
    REQUIRE (sz.getRight() == static_cast<int> (stage::TR));
    REQUIRE_FALSE (cz.intersects (sz));

    // The layers without a mouse let it through; the curve zone belongs to CurveLayer, a lane to StepLayer.
    REQUIRE (ed.stageBox().getComponentAt (1 + 600, 1 + 140) == &ed.curveLayer());
    REQUIRE (ed.stageBox().getComponentAt (1 + 600, 1 + 300) == &ed.stepLayer());
    REQUIRE (ed.stageBox().getComponentAt (1 + 600, 1 + 380) == &ed.stageView());

    // The help and the export are hidden until the state opens them.
    REQUIRE_FALSE (ed.helpOverlay().isVisible());
    REQUIRE_FALSE (ed.exportPopover().isVisible());
    rig.ctx().setHelpOpen (true);
    rig.ctx().openExport();
    REQUIRE (ed.helpOverlay().isVisible());
    REQUIRE (ed.exportPopover().isVisible());
    rig.ctx().setHelpOpen (false);
    rig.ctx().setExportOpen (false);
    REQUIRE_FALSE (ed.helpOverlay().isVisible());
    REQUIRE_FALSE (ed.exportPopover().isVisible());
}

TEST_CASE_METHOD (PluginTestFixture, "editor: lives through resizes and 50 new snapshots", "[plugin][editor]")
{
    Rig rig;
    Editor& ed = *rig.editor;
    int snapshots = 0;
    std::vector<float> scales;
    Connections subs;
    subs += rig.ctx().onSnapshot.connect ([&] { ++snapshots; });
    subs += rig.ctx().onScale.connect ([&] (float s) { scales.push_back (s); });

    for (const auto& size : { juce::Point<int> (960, 600), juce::Point<int> (2560, 1600), juce::Point<int> (1280, 800),
                              juce::Point<int> (1000, 800), juce::Point<int> (1120, 700) })
    {
        ed.setSize (size.x, size.y);
        REQUIRE (ed.scale() == Approx (std::min (static_cast<float> (size.x) / 1280.0f, static_cast<float> (size.y) / 800.0f)));
        REQUIRE (rig.ctx().scale() == ed.scale());
        const auto img = ed.createComponentSnapshot (ed.getLocalBounds(), true, 1.0f);
        REQUIRE (img.getWidth() == size.x);
    }
    REQUIRE (scales.size() == 5);

    const uint64_t before = rig.ctx().snap().generation;
    for (int i = 0; i < 50; ++i)
    {
        if (i % 10 == 0)
            rig.ctx().post (cmd::SetParam { Param::swing, 0.1 + 0.01 * i });   // a real change now and then
        else
            rig.ctx().edit (Recalc::none, false, [] (tt::Session&) {});
        if (i % 7 == 0)
            ed.setSize (1000 + i * 4, 625 + i * 2);
    }
    REQUIRE (snapshots >= 50);
    REQUIRE (rig.ctx().snap().generation >= before + 50);
    REQUIRE (rig.ctx().snapPtr() == rig.engine.snapshot());
    const auto img = ed.createComponentSnapshot (ed.getLocalBounds(), true, 1.0f);
    REQUIRE (img.isValid());

    // After the editor is gone the engine has no listener left: a command must not reach a dead editor.
    rig.editor.reset();
    rig.engine.post (cmd::SetParam { Param::swing, 0.3 });
    REQUIRE (snapshots >= 50);
}

TEST_CASE_METHOD (PluginTestFixture, "editor: a drop of a file", "[plugin][editor][drop]")
{
    Rig rig;
    Editor& ed = *rig.editor;
    std::vector<juce::String> said;
    Connections subs;
    subs += rig.ctx().onMessage.connect ([&] (const juce::String& t) { said.push_back (t); });

    REQUIRE (ed.isInterestedInFileDrag (juce::StringArray (juce::String ("/tmp/zz_w6b_notes.txt"))));
    REQUIRE_FALSE (ed.isInterestedInFileDrag ({}));

    // The overlay follows the drag and asks for frames only while it is shown.
    REQUIRE_FALSE (ed.dropOverlay().shown());
    ed.fileDragEnter ({}, 10, 10);
    REQUIRE (ed.dropOverlay().shown());
    REQUIRE (ed.animator().running());
    rig.tick (300.0);
    ed.fileDragMove ({}, 20, 20);
    REQUIRE (ed.dropOverlay().shown());
    ed.fileDragExit ({});
    REQUIRE_FALSE (ed.dropOverlay().shown());
    REQUIRE_FALSE (ed.animator().running());

    // Not a sound: a message, the source stays.
    const uint64_t gen = rig.ctx().snap().generation;
    const std::string name = rig.ctx().snap().sourceName;
    ed.fileDragEnter ({}, 10, 10);
    ed.filesDropped (juce::StringArray (juce::String ("/tmp/zz_w6b_notes.txt")), 10, 10);
    REQUIRE_FALSE (ed.dropOverlay().shown());
    REQUIRE (said.size() == 1);
    REQUIRE (said.back() == DropOverlay::refusedText ("zz_w6b_notes.txt"));
    REQUIRE (rig.ctx().snap().generation == gen);

    // Nothing in the drop: the page's text.
    ed.filesDropped ({}, 10, 10);
    REQUIRE (said.size() == 2);
    REQUIRE (said.back() == DropOverlay::emptyDropText());

    // A folder is not a sound either.
    ed.filesDropped (juce::StringArray (juce::File::getSpecialLocation (juce::File::tempDirectory).getFullPathName()), 10, 10);
    REQUIRE (said.size() == 3);
    REQUIRE (rig.ctx().snap().generation == gen);

    // A sound by its name that is not on the disk: the command goes to the engine, the engine says why it failed.
    ed.filesDropped (juce::StringArray (juce::String ("/tmp/zz_w6b_no_such_file.wav")), 10, 10);
    REQUIRE (said.size() == 4);
    REQUIRE (rig.ctx().snap().generation > gen);
    REQUIRE (rig.ctx().snap().hasSource);
    REQUIRE (rig.ctx().snap().sourceName == name);

    // With reduced motion the overlay shows without frames (the line of the top bar has faded by then).
    for (int i = 0; i < 40; ++i)
        ed.animator().tickForTest (100.0);
    setMotionReducedForTest (true);
    ed.fileDragEnter ({}, 10, 10);
    REQUIRE (ed.dropOverlay().shown());
    REQUIRE_FALSE (ed.animator().running());
    ed.fileDragExit ({});

    REQUIRE (DropOverlay::isAudioFile (juce::File ("/tmp/a.WAV")));
    REQUIRE (DropOverlay::isAudioFile (juce::File ("/tmp/memo.m4a")));
    REQUIRE (DropOverlay::isAudioFile (juce::File ("/tmp/a.aiff")));
    REQUIRE (DropOverlay::isAudioFile (juce::File ("/tmp/a.mp3")));
    REQUIRE_FALSE (DropOverlay::isAudioFile (juce::File ("/tmp/a.json")));
    REQUIRE_FALSE (DropOverlay::isAudioFile (juce::File ("/tmp/wav")));
}

TEST_CASE_METHOD (PluginTestFixture, "editor: a key nobody takes is not taken", "[plugin][editor][keys]")
{
    Rig rig;
    Editor& ed = *rig.editor;
    REQUIRE_FALSE (ed.keyPressed (juce::KeyPress (juce::KeyPress::F11Key)));
    REQUIRE_FALSE (ed.keyPressed (juce::KeyPress ('q', juce::ModifierKeys::noModifiers, 'q')));
    REQUIRE_FALSE (ed.keyPressed (juce::KeyPress ('w', juce::ModifierKeys::commandModifier, 0)));
    // The stubs take nothing yet, Escape included (it is offered to every component).
    REQUIRE_FALSE (ed.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)));
    REQUIRE_FALSE (ed.panelHost().handleKey (juce::KeyPress ('q', juce::ModifierKeys::noModifiers, 'q')));
}

TEST_CASE_METHOD (PluginTestFixture, "editor: in the Standalone window space plays with nothing focused", "[plugin][editor][keys]")
{
    Rig rig;
    Editor& ed = *rig.editor;
    juce::Component window;   // the window of the Standalone app: the editor lies inside, nothing has the focus

    // A plugin in a host: the host's window keeps its keys.
    window.addAndMakeVisible (ed);
    REQUIRE (ed.keyWindow() == nullptr);
    window.removeChildComponent (&ed);

    ed.setHearsWindowKeys (true);
    window.addAndMakeVisible (ed);
    REQUIRE (ed.keyWindow() == &window);

    const juce::KeyPress space (juce::KeyPress::spaceKey, juce::ModifierKeys::noModifiers, ' ');
    REQUIRE_FALSE (rig.ctx().snap().playWanted);
    REQUIRE (ed.windowKeys().keyPressed (space, &window));
    REQUIRE (rig.ctx().snap().playWanted);
    REQUIRE (ed.windowKeys().keyPressed (space, &window));
    REQUIRE_FALSE (rig.ctx().snap().playWanted);
    REQUIRE_FALSE (ed.windowKeys().keyPressed (juce::KeyPress (juce::KeyPress::F11Key), &window));

    window.removeChildComponent (&ed);
    REQUIRE (ed.keyWindow() == nullptr);
}

TEST_CASE_METHOD (PluginTestFixture, "editor: the panel host shows the panel of the context", "[plugin][editor][panels]")
{
    Rig rig;
    PanelHost& host = rig.editor->panelHost();
    const auto visible = [&]
    {
        int n = 0;
        for (int i = 0; i < kPanelCount; ++i)
            n += host.panel (static_cast<PanelId> (i)).isVisible() ? 1 : 0;
        return n;
    };
    REQUIRE (host.shown() == PanelId::groove);
    REQUIRE (host.panel (PanelId::groove).isVisible());
    REQUIRE (visible() == 1);
    REQUIRE_FALSE (host.animating());

    // A swap fades in over 170 ms and asks for frames only that long.
    rig.ctx().setPanel (PanelId::sound);
    UiPart& sound = host.panel (PanelId::sound);
    REQUIRE (host.shown() == PanelId::sound);
    REQUIRE (visible() == 1);
    REQUIRE (sound.isVisible());
    REQUIRE (host.animating());
    REQUIRE (rig.editor->animator().running());
    REQUIRE (sound.getAlpha() == Approx (0.0f).margin (0.01));
    rig.tick (85.0);
    REQUIRE (sound.getAlpha() > 0.3f);
    REQUIRE (sound.getAlpha() < 1.0f);
    REQUIRE_FALSE (sound.getTransform().isIdentity());
    rig.tick (85.0);
    rig.tick (16.0);
    REQUIRE_FALSE (host.animating());
    REQUIRE (sound.getAlpha() == Approx (1.0f));
    REQUIRE (sound.getTransform().isIdentity());
    REQUIRE_FALSE (rig.editor->animator().running());

    // The same panel again changes nothing.
    rig.ctx().setPanel (PanelId::sound);
    REQUIRE_FALSE (host.animating());

    // A swap in the middle of a swap leaves one panel in place.
    rig.ctx().setPanel (PanelId::kit);
    rig.tick (40.0);
    rig.ctx().setPanel (PanelId::dirt);
    rig.tick (100.0, 3);
    REQUIRE (visible() == 1);
    REQUIRE (host.panel (PanelId::dirt).getAlpha() == Approx (1.0f));
    REQUIRE_FALSE (rig.editor->animator().running());

    // With reduced motion the panel is there at once (index.html:1281).
    setMotionReducedForTest (true);
    rig.ctx().setPanel (PanelId::feel);
    REQUIRE_FALSE (host.animating());
    REQUIRE (host.panel (PanelId::feel).getAlpha() == Approx (1.0f));
    REQUIRE_FALSE (rig.editor->animator().running());

    // The value next to the title (PANELS[].val()).
    const auto text = [&]
    {
        juce::String s;
        for (const auto& run : host.valueText())
            s << run.text;
        return s;
    };
    const auto& S = rig.ctx().snap().S;
    REQUIRE (text().startsWith ("tight "));
    rig.ctx().setPanel (PanelId::groove);
    REQUIRE (text() == juce::String (S.style));
    rig.ctx().setPanel (PanelId::source);
    REQUIRE (text() == juce::String (static_cast<int> (rig.ctx().snap().slices->size())) + " hits");
    rig.ctx().setPanel (PanelId::kit);
    REQUIRE (text().endsWith (" of " + juce::String (S.kitSize) + " hits"));
    rig.ctx().setPanel (PanelId::sound);
    REQUIRE (text() == "tups");
    rig.ctx().setSoundLane (3);
    REQUIRE (text() == "tones");
    rig.ctx().setPanel (PanelId::dirt);
    REQUIRE (text() == juce::String (static_cast<int> (std::floor (S.dirt.amt * 100.0 + 0.5))) + "% " + juce::String (S.dirt.ch));

    // The layer of the effects lets the mouse through.
    REQUIRE_FALSE (rig.editor->fxLayer().hitTest (100, 100));
}

TEST_CASE_METHOD (PluginTestFixture, "editor: the playhead follows the play view", "[plugin][editor][playhead]")
{
    Rig rig;
    Playhead& ph = rig.editor->playhead();
    auto& view = rig.engine.playView();
    std::vector<bool> heard;
    Connections subs;
    subs += rig.ctx().onPlaying.connect ([&] (bool on) { heard.push_back (on); });

    REQUIRE (ph.lineX() < 0.0f);
    REQUIRE_FALSE (rig.ctx().playing());
    REQUIRE_FALSE (rig.editor->animator().running());

    view.phase.store (0.5f);
    view.playing.store (true);
    rig.ctx().pollPlaying();
    REQUIRE (rig.ctx().playing());
    REQUIRE (heard == std::vector<bool> { true });
    REQUIRE (rig.editor->animator().running());
    REQUIRE (ph.lineX() == Approx (stage::TL + 0.5 * stage::TW));

    view.phase.store (0.25f);
    rig.tick (16.0);
    REQUIRE (ph.lineX() == Approx (stage::TL + 0.25 * stage::TW));

    // The sound is late by the lag: the line stands where the ear is (index.html:897), wrapping over the start.
    const double dur = rig.ctx().snap().current()->pat.dur;
    REQUIRE (dur > 0.0);
    view.phase.store (0.0f);
    view.lagSeconds.store (static_cast<float> (dur * 0.1));
    rig.tick (16.0);
    REQUIRE (ph.lineX() == Approx (stage::TL + 0.9 * stage::TW).margin (0.01));
    const auto img = rig.editor->createComponentSnapshot (rig.editor->getLocalBounds(), true, 1.0f);
    REQUIRE (img.isValid());

    // A snapshot polls too: the stop is seen without the timer.
    view.playing.store (false);
    rig.ctx().edit (Recalc::none, false, [] (tt::Session&) {});
    REQUIRE_FALSE (rig.ctx().playing());
    REQUIRE (heard == std::vector<bool> { true, false });
    REQUIRE (ph.lineX() < 0.0f);
    for (int i = 0; i < 40; ++i)   // the flashes of the hits the playhead passed live a third of a second more (FxLayer)
        rig.tick (16.0);
    REQUIRE_FALSE (rig.editor->animator().running());

    REQUIRE (Playhead::xFor (0.0f, 0.0f, 0.0) == Approx (stage::TL));
    REQUIRE (Playhead::xFor (0.75f, 1.0f, 0.0) == Approx (stage::TL + 0.75 * stage::TW));
}

TEST_CASE_METHOD (PluginTestFixture, "editor: the context carries the local state and the signals", "[plugin][editor][context]")
{
    Rig rig;
    UiContext& ctx = rig.ctx();

    // A setter tells once, and only when something changed.
    std::vector<UiChange> changes;
    Connections subs;
    subs += ctx.onUiChange.connect ([&] (UiChange c) { changes.push_back (c); });
    ctx.setCurve (CurveId::density);
    ctx.setCurve (CurveId::repeat);
    ctx.setSnap ("beat");
    ctx.setSnap ("16th");
    ctx.setSoundLane (9);
    REQUIRE (changes == std::vector<UiChange> { UiChange::curve, UiChange::snap, UiChange::soundLane });
    REQUIRE (ctx.ui().curve == CurveId::repeat);
    REQUIRE (ctx.ui().snap == "16th");
    REQUIRE (ctx.ui().soundLane == 4);

    // A connection ends with its owner; a callback may end itself or another one while the signal runs.
    int a = 0, b = 0;
    const int others = ctx.onHit.sizeForTest();   // the components that listen to a hit (the logo, the mix panel)
    {
        Connection ca = ctx.onHit.connect ([&] (int, float) { ++a; });
        Connection cb;
        Connection killer = ctx.onHit.connect ([&] (int, float) { cb.disconnect(); });
        cb = ctx.onHit.connect ([&] (int, float) { ++b; });
        REQUIRE (ctx.onHit.sizeForTest() == others + 3);
        ctx.emitHit (0, 1.0f);
        REQUIRE (a == 1);
        REQUIRE (b == 0);
        REQUIRE (ctx.onHit.sizeForTest() == others + 2);
    }
    REQUIRE (ctx.onHit.sizeForTest() == others);
    ctx.emitHit (1, 0.5f);
    REQUIRE (a == 1);

    // The readout shows what the context was given.
    ctx.setReadout ({ { "bar ", grey::t3 }, { "1.1", grey::t1 } });
    REQUIRE (rig.editor->readout().text() == "bar 1.1");
    ctx.setReadout ({});
    REQUIRE (rig.editor->readout().text().isEmpty());

    // The shake moves the stage as a whole and puts it back.
    REQUIRE (rig.editor->stageBox().getTransform().isIdentity());
    ctx.setStageShift ({ 2.0f, -1.2f });
    REQUIRE (rig.editor->stageBox().getTransform().getTranslationX() == Approx (2.0f));
    REQUIRE (rig.editor->stageBox().getTransform().getTranslationY() == Approx (-1.2f));
    ctx.setStageShift ({});
    REQUIRE (rig.editor->stageBox().getTransform().isIdentity());

    // A stroke point reaches whoever listens.
    juce::Point<float> at;
    subs += ctx.onStrokePoint.connect ([&] (juce::Point<float> p, juce::Colour) { at = p; });
    ctx.emitStrokePoint ({ 100.0f, 80.0f }, curveColour (CurveId::density));
    REQUIRE (at.x == Approx (100.0f));

    // A gesture is one undo step: begin twice and end twice are one begin and one end.
    const double swing = ctx.snap().S.swing;
    ctx.beginGesture();
    ctx.beginGesture();
    REQUIRE (ctx.inGesture());
    REQUIRE (ctx.snap().inGesture);
    ctx.post (cmd::SetParam { Param::swing, 0.61 });
    ctx.post (cmd::SetParam { Param::swing, 0.62 });
    ctx.endGesture();
    ctx.endGesture();
    REQUIRE_FALSE (ctx.inGesture());
    REQUIRE_FALSE (ctx.snap().inGesture);
    REQUIRE (ctx.snap().S.swing == Approx (0.62));
    ctx.post (cmd::Undo {});
    REQUIRE (ctx.snap().S.swing == Approx (swing));

    // A message of the engine comes out of the same signal as the UI's own.
    std::vector<juce::String> said;
    subs += ctx.onMessage.connect ([&] (const juce::String& t) { said.push_back (t); });
    ctx.say ("hello");
    REQUIRE (said == std::vector<juce::String> { "hello" });
    ctx.post (cmd::LoadFile { "/tmp/zz_w6b_no_such_file.wav" });
    REQUIRE (said.size() == 2);
    REQUIRE (said.back().isNotEmpty());

    // The easings of the page.
    REQUIRE (easeOut (0.0f) == 0.0f);
    REQUIRE (easeOut (1.0f) == 1.0f);
    REQUIRE (easeOut (0.5f) > 0.5f);
    REQUIRE (easeInOut (0.5f) == Approx (0.5f).margin (1.0e-4));
    REQUIRE (easeInOut (0.25f) < 0.25f);
}

TEST_CASE_METHOD (PluginTestFixture, "editor: the processor still makes the editor on its own engine", "[plugin][editor]")
{
    auto proc = makeProcessor();
    std::unique_ptr<juce::AudioProcessorEditor> ed (proc->createEditor());
    auto* editor = dynamic_cast<Editor*> (ed.get());
    REQUIRE (editor != nullptr);
    REQUIRE (&editor->context().engine == &proc->engine());
    proc->editorBeingDeleted (ed.get());
    ed.reset();
}
