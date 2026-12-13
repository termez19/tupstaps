// The top line: the buttons and the keys send the commands of the page, the line says what happened, the logo is the
// live wave and flashes on a tups hit, the help box lists the gestures. The engine is an Inline one with the demo, so
// every command is done before post() returns.
#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <juce_gui_basics/juce_gui_basics.h>

#include "plugin/engine/Engine.h"
#include "plugin/ui/Editor.h"
#include "plugin/ui/HelpOverlay.h"
#include "plugin/ui/Logo.h"
#include "plugin/ui/MotionPrefs.h"
#include "plugin/ui/Theme.h"
#include "plugin/ui/TopBar.h"
#include "tests/plugin/PluginTestSupport.h"

using namespace tt::plugin;
using namespace tt::plugin::ui;
using Catch::Approx;
using tt::test::plugin_support::makeProcessor;
using tt::test::plugin_support::PluginTestFixture;
using tt::test::plugin_support::Pointer;
using Btn = TopBar::Btn;

namespace
{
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
        editor->setSize (frame::w, frame::h);
    }
    ~Rig()
    {
        editor.reset();
        setMotionReducedForTest (std::nullopt);
    }

    UiContext& ctx() { return editor->context(); }
    TopBar& bar() { return editor->topBar(); }
    void tick (double ms, int times = 1)
    {
        for (int i = 0; i < times; ++i)
            editor->animator().tickForTest (ms);
    }
    bool key (juce::juce_wchar ch, int mods = 0)
    {
        return editor->keyPressed (juce::KeyPress (static_cast<int> (ch), juce::ModifierKeys (mods), ch));
    }
    bool cmdKey (juce::juce_wchar ch, bool shift = false)
    {
        const int mods = juce::ModifierKeys::commandModifier | (shift ? juce::ModifierKeys::shiftModifier : 0);
        return editor->keyPressed (juce::KeyPress (static_cast<int> (ch), juce::ModifierKeys (mods), 0));
    }

    Engine engine;
    std::unique_ptr<Processor> proc;
    std::unique_ptr<Editor> editor;
};

// What of S the dice change: enough to tell the states of the beat apart.
std::string fingerprint (const tt::State& S)
{
    std::string s = S.style + "|" + std::to_string (S.bpm) + "|" + std::to_string (S.skel) + "|" + S.hat + "|" + std::to_string (S.swing);
    for (const auto& lane : S.kit)
    {
        for (int id : lane)
            s += std::to_string (id) + ",";
        s += ";";
    }
    for (const auto& n : S.snd)
        s += std::to_string (n.pitch) + "," + std::to_string (n.decay) + "," + std::to_string (n.tone) + "," + std::to_string (n.space) + ";";
    return s;
}

// The fingerprint of R (the nudge changes only R, nothing in S).
std::string fingerprintR (const tt::RSet& R)
{
    double sum = 0.0;
    for (const auto& lane : R)
        for (const auto& k : lane.k)
            for (double v : k)
                sum = sum * 1.0000001 + v;
    return std::to_string (sum);
}

juce::MouseEvent click (juce::Component& c, juce::Point<int> p, bool dragged = false)
{
    const auto now = juce::Time::getCurrentTime();
    return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), p.toFloat(), juce::ModifierKeys(), 1.0f, 0.0f, 0.0f,
                             0.0f, 0.0f, &c, &c, now, p.toFloat(), now, 1, dragged);
}

double alphaSum (const juce::Image& img)
{
    double sum = 0.0;
    const juce::Image::BitmapData d (img, juce::Image::BitmapData::readOnly);
    for (int y = 0; y < img.getHeight(); ++y)
        for (int x = 0; x < img.getWidth(); ++x)
            sum += d.getPixelColour (x, y).getAlpha();
    return sum;
}
} // namespace

// ---- the bar ------------------------------------------------------------------------------------------------------------

TEST_CASE_METHOD (PluginTestFixture, "topbar: the buttons stand in the order of the page at the right edge", "[plugin][topbar]")
{
    Rig rig;
    TopBar& bar = rig.bar();
    const Btn order[] = { Btn::dice, Btn::kit, Btn::groove, Btn::sound, Btn::nudge, Btn::undo, Btn::redo, Btn::play, Btn::help };
    for (int i = 0; i < 9; ++i)
    {
        const auto r = bar.buttonBounds (order[i]);
        REQUIRE (r.getY() == 6);
        REQUIRE (r.getHeight() == 32);
        if (i > 0)
            REQUIRE (r.getX() >= bar.buttonBounds (order[i - 1]).getRight());
    }
    REQUIRE (bar.buttonBounds (Btn::help).getRight() == 1240);
    // 6 px between the plain buttons; the group kit / groove / sound is shut (the hairline and 4 px before it, 10 px after)
    REQUIRE (bar.buttonBounds (Btn::help).getX() - bar.buttonBounds (Btn::play).getRight() == 6);
    REQUIRE (bar.buttonBounds (Btn::groove).getX() == bar.buttonBounds (Btn::kit).getRight());
    REQUIRE (bar.buttonBounds (Btn::sound).getX() == bar.buttonBounds (Btn::groove).getRight());
    REQUIRE (bar.buttonBounds (Btn::nudge).getX() - bar.buttonBounds (Btn::sound).getRight() == 10 + 6);
    REQUIRE (bar.buttonBounds (Btn::kit).getX() - bar.buttonBounds (Btn::dice).getRight() == 6 + 1 + 4);
    // the icon buttons are 40 wide at least (.fb min-width)
    REQUIRE (bar.buttonBounds (Btn::undo).getWidth() >= 40);
    // the left end of the buttons leaves room for the logo, the take and the meta
    REQUIRE (bar.buttonBounds (Btn::dice).getX() > TopBar::kTakeX + 100);
}

TEST_CASE_METHOD (PluginTestFixture, "topbar: the tips are the titles of the page", "[plugin][topbar]")
{
    REQUIRE (std::string (TopBar::tip (Btn::dice)) == "dice: a whole new beat from the same sound: kit, groove and sound (D)");
    REQUIRE (std::string (TopBar::tip (Btn::kit)) == "kit dice: other hits, same rhythm (K)");
    REQUIRE (std::string (TopBar::tip (Btn::groove)) == "groove dice: another style and rhythm, same hits (G)");
    REQUIRE (std::string (TopBar::tip (Btn::sound)) == "sound dice: pitch, decay, tone and space per lane (S)");
    REQUIRE (std::string (TopBar::tip (Btn::nudge)) == "nudge: change about one step in eight (N)");
    REQUIRE (std::string (TopBar::tip (Btn::undo)) == "undo (Cmd-Z)");
    REQUIRE (std::string (TopBar::tip (Btn::redo)) == "redo (Shift-Cmd-Z)");
    REQUIRE (std::string (TopBar::tip (Btn::play)) == "play / stop (space)");
    REQUIRE (std::string (TopBar::tip (Btn::help)) == "help");
}

TEST_CASE_METHOD (PluginTestFixture, "topbar: the take and the meta come from the snapshot", "[plugin][topbar]")
{
    Rig rig;
    const auto& s = rig.ctx().snap();
    REQUIRE (rig.bar().takeShown() == juce::String::fromUTF8 (s.takeText.c_str()));
    REQUIRE (rig.bar().metaShown() == juce::String::fromUTF8 (s.metaText.c_str()));
    REQUIRE (rig.bar().metaShown().contains (" bpm "));
    REQUIRE (rig.bar().metaShown().contains (" hits"));

    Rig none (false);   // no beat yet: the page's own words, no meta
    REQUIRE (none.bar().takeShown() == "tupstaps");
    REQUIRE (none.bar().metaShown().isEmpty());
    none.key ('d');     // nothing to dice
    REQUIRE (none.ctx().snap().canUndo == false);
    REQUIRE_FALSE (none.bar().isHot (Btn::dice));
}

// ---- the keys and the buttons send the commands ----------------------------------------------------------------------------

TEST_CASE_METHOD (PluginTestFixture, "topbar: D makes a new beat and Cmd-Z brings the old one back", "[plugin][topbar][keys]")
{
    Rig rig;
    REQUIRE_FALSE (rig.ctx().snap().canUndo);
    REQUIRE (rig.bar().isDisabled (Btn::undo));
    REQUIRE (rig.bar().isDisabled (Btn::redo));
    const auto before = fingerprint (rig.ctx().snap().S);
    const auto gen0 = rig.ctx().snap().generation;

    REQUIRE (rig.key ('d'));
    REQUIRE (rig.ctx().snap().generation > gen0);
    REQUIRE (rig.ctx().snap().canUndo);
    const auto after = fingerprint (rig.ctx().snap().S);
    REQUIRE (after != before);
    REQUIRE_FALSE (rig.bar().isDisabled (Btn::undo));
    REQUIRE (rig.bar().isDisabled (Btn::redo));
    REQUIRE (rig.bar().msgShown().startsWith ("dice: "));
    REQUIRE (rig.bar().msgShown().contains (juce::String::fromUTF8 (rig.ctx().snap().S.style.c_str())));
    REQUIRE (rig.bar().msgShown().endsWith (" bpm"));

    const auto gen1 = rig.ctx().snap().generation;
    REQUIRE (rig.cmdKey ('z'));
    REQUIRE (rig.ctx().snap().generation > gen1);
    REQUIRE (fingerprint (rig.ctx().snap().S) == before);   // the same S as before the dice
    REQUIRE (rig.bar().msgShown() == "undo");
    REQUIRE (rig.bar().isDisabled (Btn::undo));
    REQUIRE_FALSE (rig.bar().isDisabled (Btn::redo));

    REQUIRE (rig.cmdKey ('z', true));   // Shift-Cmd-Z
    REQUIRE (fingerprint (rig.ctx().snap().S) == after);
    REQUIRE (rig.bar().msgShown() == "redo");

    REQUIRE (rig.cmdKey ('z'));
    REQUIRE (fingerprint (rig.ctx().snap().S) == before);
    REQUIRE (rig.cmdKey ('y'));         // Cmd-Y
    REQUIRE (fingerprint (rig.ctx().snap().S) == after);
}

TEST_CASE_METHOD (PluginTestFixture, "topbar: K G S N and the dice buttons each make an undo step and say their line", "[plugin][topbar][keys]")
{
    struct Case
    {
        juce::juce_wchar ch;
        Btn btn;
        const char* prefix;
    };
    const Case cases[] = {
        { 'k', Btn::kit, "kit dice: other hits, same rhythm" },
        { 'g', Btn::groove, "groove dice: " },
        { 's', Btn::sound, "sound dice: pitch, decay, tone and space per lane" },
        { 'n', Btn::nudge, "nudge: about one step in eight moved" },
        { 'd', Btn::dice, "dice: " },
    };
    for (const auto& c : cases)
    {
        INFO (std::string (1, static_cast<char> (c.ch)));
        for (int how = 0; how < 2; ++how)   // the key, then the button
        {
            Rig rig;
            const auto gen0 = rig.ctx().snap().generation;
            const auto fp0 = fingerprint (rig.ctx().snap().S) + fingerprintR (*rig.ctx().snap().R);
            if (how == 0)
                REQUIRE (rig.key (c.ch));
            else
                rig.bar().press (c.btn);
            REQUIRE (rig.ctx().snap().generation > gen0);
            REQUIRE (rig.ctx().snap().canUndo);
            REQUIRE (fingerprint (rig.ctx().snap().S) + fingerprintR (*rig.ctx().snap().R) != fp0);
            REQUIRE (rig.bar().msgShown().startsWith (c.prefix));
            REQUIRE (rig.bar().isHot (c.btn));   // flash: 180 ms
            REQUIRE (rig.cmdKey ('z'));
            REQUIRE (fingerprint (rig.ctx().snap().S) + fingerprintR (*rig.ctx().snap().R) == fp0);
        }
    }
    // capital letters work too (e.key === 'D')
    Rig rig;
    const auto gen0 = rig.ctx().snap().generation;
    REQUIRE (rig.key ('D'));
    REQUIRE (rig.ctx().snap().generation > gen0);
}

TEST_CASE_METHOD (PluginTestFixture, "topbar: the groove line names the style and the tempo of the new beat", "[plugin][topbar]")
{
    Rig rig;
    rig.bar().press (Btn::groove);
    const auto& s = rig.ctx().snap();
    const auto line = TopBar::diceLine (s, true);
    REQUIRE (line == rig.bar().msgShown());
    REQUIRE (line.startsWith ("groove dice: " + juce::String::fromUTF8 (s.S.style.c_str()) + ", "));
    // the tempo is written as the meta text has it
    REQUIRE (juce::String::fromUTF8 (s.metaText.c_str()).startsWith (line.fromLastOccurrenceOf (", ", false, false)));
}

TEST_CASE_METHOD (PluginTestFixture, "topbar: the dice line counts the locked lanes", "[plugin][topbar]")
{
    Rig rig;
    rig.ctx().post (cmd::SetLaneParam { 0, LaneParam::lock, 1 });
    rig.ctx().post (cmd::SetLaneParam { 2, LaneParam::lock, 1 });
    rig.bar().press (Btn::dice);
    REQUIRE (rig.bar().msgShown().endsWith (", 2 locked lanes kept"));

    Rig one;
    one.ctx().post (cmd::SetLaneParam { 1, LaneParam::lock, 1 });
    one.bar().press (Btn::dice);
    REQUIRE (one.bar().msgShown().endsWith (", 1 locked lane kept"));
}

TEST_CASE_METHOD (PluginTestFixture, "topbar: space starts and stops, the play button is lit while it plays", "[plugin][topbar][keys]")
{
    Rig rig;
    REQUIRE_FALSE (rig.ctx().snap().playWanted);
    REQUIRE (rig.key (' '));
    REQUIRE (rig.ctx().snap().playWanted);
    REQUIRE (rig.key (' '));
    REQUIRE_FALSE (rig.ctx().snap().playWanted);
    rig.bar().press (Btn::play);
    REQUIRE (rig.ctx().snap().playWanted);
    rig.bar().press (Btn::play);
    REQUIRE_FALSE (rig.ctx().snap().playWanted);

    // The loop plays (the Inline mode has no audio: PlayView is written by hand)
    REQUIRE_FALSE (rig.bar().isOn (Btn::play));
    rig.ctx().engine.playView().playing.store (true);
    rig.ctx().pollPlaying();
    REQUIRE (rig.bar().isOn (Btn::play));
    rig.ctx().engine.playView().playing.store (false);
    rig.ctx().pollPlaying();
    REQUIRE_FALSE (rig.bar().isOn (Btn::play));
}

TEST_CASE_METHOD (PluginTestFixture, "topbar: O opens the export and closes it again, the help button toggles the help", "[plugin][topbar][keys]")
{
    Rig rig;
    REQUIRE_FALSE (rig.ctx().ui().exportOpen);
    REQUIRE (rig.key ('o'));
    REQUIRE (rig.ctx().ui().exportOpen);
    REQUIRE (rig.key ('O'));
    REQUIRE_FALSE (rig.ctx().ui().exportOpen);

    REQUIRE_FALSE (rig.ctx().ui().helpOpen);
    rig.bar().press (Btn::help);
    REQUIRE (rig.ctx().ui().helpOpen);
    REQUIRE (rig.editor->helpOverlay().isVisible());
    rig.bar().press (Btn::help);
    REQUIRE_FALSE (rig.ctx().ui().helpOpen);
}

TEST_CASE_METHOD (PluginTestFixture, "topbar: keys that are not the bar's are left alone", "[plugin][topbar][keys]")
{
    Rig rig;
    REQUIRE_FALSE (rig.key ('q'));
    REQUIRE_FALSE (rig.key ('7'));   // the icons take 1-6, 7 is nobody's
    REQUIRE_FALSE (rig.cmdKey ('w'));
    const auto gen0 = rig.ctx().snap().generation;
    REQUIRE_FALSE (rig.cmdKey ('d'));   // Cmd-D is not dice (the page returns on any modifier)
    REQUIRE (rig.ctx().snap().generation == gen0);
}

TEST_CASE_METHOD (PluginTestFixture, "topbar: undo does nothing while a drag is in progress", "[plugin][topbar]")
{
    Rig rig;
    rig.key ('d');
    REQUIRE (rig.ctx().snap().canUndo);
    const auto fp = fingerprint (rig.ctx().snap().S);
    rig.ctx().beginGesture();
    rig.cmdKey ('z');
    rig.ctx().endGesture();
    REQUIRE (fingerprint (rig.ctx().snap().S) == fp);
}

TEST_CASE_METHOD (PluginTestFixture, "topbar: a click on a button does what the key does", "[plugin][topbar][mouse]")
{
    Rig rig;
    TopBar& bar = rig.bar();
    const auto centre = [&] (Btn b) { return bar.buttonBounds (b).getCentre(); };

    const auto gen0 = rig.ctx().snap().generation;
    bar.mouseUp (click (bar, centre (Btn::dice)));
    REQUIRE (rig.ctx().snap().generation > gen0);
    REQUIRE (bar.isHot (Btn::dice));

    bar.mouseUp (click (bar, centre (Btn::undo)));
    REQUIRE (bar.msgShown() == "undo");
    REQUIRE (bar.isDisabled (Btn::undo));
    const auto gen1 = rig.ctx().snap().generation;
    bar.mouseUp (click (bar, centre (Btn::undo)));   // greyed: nothing
    REQUIRE (rig.ctx().snap().generation == gen1);
    bar.mouseUp (click (bar, centre (Btn::redo)));
    REQUIRE (bar.msgShown() == "redo");

    bar.mouseUp (click (bar, centre (Btn::play)));
    REQUIRE (rig.ctx().snap().playWanted);
    bar.mouseUp (click (bar, centre (Btn::help)));
    REQUIRE (rig.ctx().ui().helpOpen);

    // a drag that ends over a button is not a click; a click on bare bar does nothing
    bar.mouseUp (click (bar, centre (Btn::help), true));
    REQUIRE (rig.ctx().ui().helpOpen);
    bar.mouseUp (click (bar, { 600, 22 }));
    REQUIRE (rig.ctx().ui().helpOpen);

    // every button answers with its tip under the mouse position
    REQUIRE (bar.hitTest (600, 22));
    REQUIRE_FALSE (bar.hitTest (600, 50));
}

// ---- time: the flash, the spin, the line ------------------------------------------------------------------------------

TEST_CASE_METHOD (PluginTestFixture, "topbar: a button stays hot for 180 ms", "[plugin][topbar][motion]")
{
    Rig rig;
    rig.key ('k');
    REQUIRE (rig.bar().isHot (Btn::kit));
    REQUIRE_FALSE (rig.bar().isHot (Btn::dice));
    rig.tick (16.0, 10);   // 160 ms
    REQUIRE (rig.bar().isHot (Btn::kit));
    rig.tick (16.0, 2);    // 192 ms
    REQUIRE_FALSE (rig.bar().isHot (Btn::kit));
    rig.tick (16.0, 300);
    REQUIRE_FALSE (rig.editor->animator().running());   // all quiet again: no frames asked for
}

TEST_CASE_METHOD (PluginTestFixture, "topbar: the dice icon turns for 480 ms, not with reduced motion", "[plugin][topbar][motion]")
{
    {
        Rig rig;
        REQUIRE_FALSE (rig.bar().spinning());
        rig.key ('d');
        REQUIRE (rig.bar().spinning());
        rig.tick (16.0, 10);   // 160 ms: on its way
        REQUIRE (rig.bar().spinAngle() > 0.1f);
        rig.tick (16.0, 25);   // past 480 ms
        REQUIRE_FALSE (rig.bar().spinning());
        REQUIRE (rig.bar().spinAngle() == 0.0f);
    }
    {
        Rig rig;
        setMotionReducedForTest (true);
        rig.key ('d');
        REQUIRE_FALSE (rig.bar().spinning());
        rig.key ('d');
        REQUIRE (rig.ctx().snap().canUndo);   // the dice itself still works
    }
    {
        Rig rig;
        rig.key ('k');   // only the dice button spins
        REQUIRE_FALSE (rig.bar().spinning());
    }
}

TEST_CASE_METHOD (PluginTestFixture, "topbar: the line shows for 2.6 s and fades", "[plugin][topbar][motion]")
{
    Rig rig;
    REQUIRE (rig.bar().msgAlpha() == 0.0f);
    rig.ctx().say ("hello");
    REQUIRE (rig.bar().msgShown() == "hello");
    rig.tick (16.0, 8);   // 128 ms: the opacity transition of 100 ms is over
    REQUIRE (rig.bar().msgAlpha() == Approx (1.0f));
    rig.tick (16.0, 150);   // 2.5 s
    REQUIRE (rig.bar().msgAlpha() == Approx (1.0f));
    rig.tick (16.0, 20);    // 2.8 s: fading
    REQUIRE (rig.bar().msgAlpha() < 1.0f);
    REQUIRE (rig.bar().msgAlpha() > 0.0f);
    rig.tick (16.0, 30);    // past 3.2 s
    REQUIRE (rig.bar().msgAlpha() == 0.0f);
    REQUIRE_FALSE (rig.editor->animator().running());

    // a new line while the old one shows restarts the clock
    rig.ctx().say ("one");
    rig.tick (16.0, 100);
    rig.ctx().say ("two");
    rig.tick (16.0, 100);   // 1.6 s after the second line, 3.2 s after the first
    REQUIRE (rig.bar().msgAlpha() == Approx (1.0f));
    REQUIRE (rig.bar().msgShown() == "two");
}

TEST_CASE_METHOD (PluginTestFixture, "topbar: the messages of the engine reach the line", "[plugin][topbar]")
{
    Rig rig;
    rig.ctx().post (cmd::Demo { "no such demo" });
    REQUIRE (rig.bar().msgShown().isNotEmpty());
    REQUIRE (rig.bar().msgShown().contains ("no such demo"));
}

TEST_CASE_METHOD (PluginTestFixture, "topbar: paints in the states the tool shoots", "[plugin][topbar]")
{
    Rig rig;
    rig.tick (16.0);
    const auto idle = rig.bar().createComponentSnapshot (rig.bar().getLocalBounds(), false, 1.0f);
    rig.key ('d');
    rig.tick (16.0, 6);
    const auto lit = rig.bar().createComponentSnapshot (rig.bar().getLocalBounds(), false, 1.0f);
    REQUIRE (alphaSum (idle) > 0.0);
    REQUIRE (alphaSum (lit) > alphaSum (idle));   // the line and the hot icon add pixels
    rig.ctx().setHelpOpen (true);
    rig.tick (16.0);
}

// ---- the logo --------------------------------------------------------------------------------------------------------------

TEST_CASE_METHOD (PluginTestFixture, "logo: columns are the peaks of the loop", "[plugin][logo]")
{
    const std::vector<float> silent (48000, 0.0f);
    const auto zero = Logo::columnsFor (silent);
    REQUIRE (zero.size() == 120);
    for (float a : zero)
        REQUIRE (a == 0.0f);

    const std::vector<float> loud (48000, 0.89f);   // 0.89 is the full scale of the page: 11 px up and down
    for (float a : Logo::columnsFor (loud))
        REQUIRE (a == Approx (11.0f).margin (1.0e-4));

    // one spike in the middle of the loop lands in column 60 only
    std::vector<float> spike (48000, 0.0f);
    spike[24000] = -0.445f;   // half of 0.89: (0.5)^0.8 * 11
    const auto cols = Logo::columnsFor (spike);
    REQUIRE (cols[60] == Approx (std::pow (0.5, 0.8) * 11.0).margin (1.0e-4));
    REQUIRE (cols[59] == 0.0f);
    REQUIRE (cols[61] == 0.0f);

    REQUIRE (Logo::columnsFor ({}).size() == 120);
}

TEST_CASE_METHOD (PluginTestFixture, "logo: draws the wave of the beat that plays", "[plugin][logo]")
{
    Rig rig;
    Logo& logo = rig.editor->logo();
    REQUIRE (logo.getWidth() == 120);
    REQUIRE (logo.getHeight() == 26);
    const auto img = logo.createComponentSnapshot (logo.getLocalBounds(), false, 1.0f);
    REQUIRE (alphaSum (img) > 100.0);
    REQUIRE (logo.columns().size() == 120);
    REQUIRE (*std::max_element (logo.columns().begin(), logo.columns().end()) > 1.0f);

    // a red picture: no green and no blue anywhere
    const juce::Image::BitmapData d (img, juce::Image::BitmapData::readOnly);
    for (int y = 0; y < img.getHeight(); ++y)
        for (int x = 0; x < img.getWidth(); ++x)
        {
            const auto c = d.getPixelColour (x, y);
            REQUIRE (c.getGreen() == 0);
            REQUIRE (c.getBlue() == 0);
        }

    // another beat, another wave
    const auto before = logo.columns();
    rig.key ('d');
    logo.createComponentSnapshot (logo.getLocalBounds(), false, 1.0f);
    REQUIRE (logo.columns() != before);
}

TEST_CASE_METHOD (PluginTestFixture, "logo: draws nothing without a beat", "[plugin][logo]")
{
    Rig rig (false);
    Logo& logo = rig.editor->logo();
    const auto img = logo.createComponentSnapshot (logo.getLocalBounds(), false, 1.0f);
    REQUIRE (alphaSum (img) == 0.0);
    REQUIRE (logo.columns().empty());
}

TEST_CASE_METHOD (PluginTestFixture, "logo: brightness 2.2 back to 1 in 160 ms on a tups hit", "[plugin][logo][motion]")
{
    REQUIRE (Logo::brightnessAt (0.0) == Approx (2.2f));
    REQUIRE (Logo::brightnessAt (80.0) == Approx (1.6f));
    REQUIRE (Logo::brightnessAt (160.0) == Approx (1.0f));
    REQUIRE (Logo::brightnessAt (500.0) == Approx (1.0f));

    Rig rig;
    setMotionReducedForTest (true);   // the mix panel's glyph also grows on a hit and keeps the clock running; here only the logo is looked at
    Logo& logo = rig.editor->logo();
    const auto rest = alphaSum (logo.createComponentSnapshot (logo.getLocalBounds(), false, 1.0f));
    REQUIRE (logo.brightness() == 1.0f);

    rig.ctx().emitHit (1, 1.0f);   // taps: no flash
    REQUIRE (logo.brightness() == 1.0f);
    REQUIRE_FALSE (rig.editor->animator().running());

    rig.ctx().emitHit (0, 0.9f);   // tups
    REQUIRE (logo.brightness() == Approx (2.2f));
    REQUIRE (rig.editor->animator().running());
    const auto flash = alphaSum (logo.createComponentSnapshot (logo.getLocalBounds(), false, 1.0f));
    REQUIRE (flash > rest);

    rig.tick (16.0, 5);   // 80 ms
    REQUIRE (logo.brightness() == Approx (1.6f).margin (0.05));
    rig.tick (16.0, 6);   // past 160 ms
    REQUIRE (logo.brightness() == 1.0f);
    REQUIRE_FALSE (rig.editor->animator().running());
    REQUIRE (alphaSum (logo.createComponentSnapshot (logo.getLocalBounds(), false, 1.0f)) == Approx (rest));
}

TEST_CASE_METHOD (PluginTestFixture, "logo: a click opens the export, a drag does not", "[plugin][logo][mouse]")
{
    Rig rig;
    Logo& logo = rig.editor->logo();
    REQUIRE (logo.hitTest (10, 10));
    REQUIRE_FALSE (logo.hitTest (130, 10));
    logo.mouseUp (click (logo, { 10, 10 }, true));
    REQUIRE_FALSE (rig.ctx().ui().exportOpen);
    logo.mouseUp (click (logo, { 10, 10 }));
    REQUIRE (rig.ctx().ui().exportOpen);
    logo.mouseUp (click (logo, { 10, 10 }));   // the page's openX() toggles
    REQUIRE_FALSE (rig.ctx().ui().exportOpen);
    REQUIRE (juce::String (Logo::tip()).isNotEmpty());
}

// ---- the help box --------------------------------------------------------------------------------------------------------

TEST_CASE_METHOD (PluginTestFixture, "help: the text of the page, 800 wide at x240 y90", "[plugin][help]")
{
    Rig rig;
    HelpOverlay& help = rig.editor->helpOverlay();
    const auto z = help.zone();
    REQUIRE (z.getX() == 240);
    REQUIRE (z.getY() == 90);
    REQUIRE (z.getWidth() == 800);
    REQUIRE (z.getHeight() == HelpOverlay::boxHeight());
    REQUIRE (z.getBottom() < 800);

    REQUIRE (std::string (HelpOverlay::title()) == "tupstaps: draw the groove");
    REQUIRE (HelpOverlay::rowCount() == 18);
    REQUIRE (std::string (HelpOverlay::term (0)) == "drop a sound");
    REQUIRE (std::string (HelpOverlay::term (16)) == "keys");
    REQUIRE (juce::String::fromUTF8 (HelpOverlay::text (16)).startsWith ("space play/stop"));
    REQUIRE (std::string (HelpOverlay::term (17)) == "out");

    // 22ch of the term column and the rest for the text, at 11 px: 22 and 91 chars
    for (const auto& row : HelpOverlay::rows())
    {
        REQUIRE_FALSE (row.dt.empty());
        REQUIRE_FALSE (row.dd.empty());
        for (const auto& l : row.dt)
            REQUIRE (l.length() <= 22);
        for (const auto& l : row.dd)
            REQUIRE (l.length() <= 91);
    }

    REQUIRE (HelpOverlay::wrap ("aaa bbb ccc", 7) == std::vector<juce::String> { "aaa bbb", "ccc" });
    REQUIRE (HelpOverlay::wrap ("aaa  bbb", 20) == std::vector<juce::String> { "aaa bbb" });
    REQUIRE (HelpOverlay::wrap ("", 10).size() == 1);
}

TEST_CASE_METHOD (PluginTestFixture, "help: Escape and a click close it, ? toggles it, only the box takes the mouse", "[plugin][help][keys]")
{
    Rig rig;
    HelpOverlay& help = rig.editor->helpOverlay();
    REQUIRE_FALSE (help.isVisible());

    rig.ctx().setHelpOpen (true);
    REQUIRE (help.isVisible());
    REQUIRE (rig.key (juce::KeyPress::escapeKey));   // taken: it closed something
    REQUIRE_FALSE (rig.ctx().ui().helpOpen);
    REQUIRE_FALSE (help.isVisible());
    REQUIRE_FALSE (rig.key (juce::KeyPress::escapeKey));

    REQUIRE (rig.key ('?'));
    REQUIRE (rig.ctx().ui().helpOpen);
    REQUIRE (rig.key ('?'));
    REQUIRE_FALSE (rig.ctx().ui().helpOpen);

    rig.ctx().setHelpOpen (true);
    REQUIRE (help.hitTest (300, 120));
    REQUIRE_FALSE (help.hitTest (100, 120));      // the page under it stays alive
    REQUIRE_FALSE (help.hitTest (300, 790));
    help.mouseUp (click (help, { 300, 120 }, true));
    REQUIRE (rig.ctx().ui().helpOpen);
    help.mouseUp (click (help, { 300, 120 }));
    REQUIRE_FALSE (rig.ctx().ui().helpOpen);
}

TEST_CASE_METHOD (PluginTestFixture, "help: paints inside its box", "[plugin][help]")
{
    Rig rig;
    rig.ctx().setHelpOpen (true);
    HelpOverlay& help = rig.editor->helpOverlay();
    const auto img = help.createComponentSnapshot (help.getLocalBounds(), false, 1.0f);
    REQUIRE (img.getWidth() == 1280);
    const auto z = help.zone();
    // nothing outside the box and its 1 px outline
    const juce::Image::BitmapData d (img, juce::Image::BitmapData::readOnly);
    REQUIRE (d.getPixelColour (100, 100).getAlpha() == 0);
    REQUIRE (d.getPixelColour (z.getX() + 400, z.getBottom() + 5).getAlpha() == 0);
    REQUIRE (d.getPixelColour (z.getX() + 400, z.getY() + 3).getAlpha() > 200);   // the black box
    REQUIRE (d.getPixelColour (z.getX() - 1, z.getY() + 100) == grey::line);      // the outline
}

TEST_CASE_METHOD (PluginTestFixture, "topbar: the tempo is dragged up and down, one undo step per drag", "[plugin][topbar][tempo]")
{
    Rig rig;
    TopBar& bar = rig.bar();
    const double bpm0 = rig.ctx().snap().S.bpm;
    REQUIRE (bar.bpmEditable());
    const auto b = bar.bpmBounds();
    REQUIRE_FALSE (b.isEmpty());
    REQUIRE (bar.msgBounds().getX() > b.getRight());
    REQUIRE (bar.syncBounds().getX() > b.getRight());
    REQUIRE (bar.msgBounds().getX() > bar.syncBounds().getRight());

    // A click without a move changes nothing and is no undo step.
    Pointer m (bar);
    const auto at = b.getCentre().toFloat();
    const bool undo0 = rig.ctx().snap().canUndo;
    m.click (at);
    REQUIRE (rig.ctx().snap().S.bpm == bpm0);
    REQUIRE (rig.ctx().snap().canUndo == undo0);

    // 20 px up: 10 bpm faster. One undo takes the whole drag back.
    m.down (at);
    m.dragBy (0.0f, -20.0f);
    m.up (at + juce::Point<float> (0.0f, -20.0f), true);
    REQUIRE (rig.ctx().snap().S.bpm == Approx (std::round (bpm0) + 10.0));
    REQUIRE (bar.metaShown().startsWith (juce::String (std::round (bpm0) + 10.0, 0) + " bpm"));
    rig.ctx().post (cmd::Undo {});
    REQUIRE (rig.ctx().snap().S.bpm == bpm0);

    // Down, and with Shift in tenths.
    m.down (at);
    m.dragBy (0.0f, 30.0f);
    m.up (at + juce::Point<float> (0.0f, 30.0f), true);
    REQUIRE (rig.ctx().snap().S.bpm == Approx (std::round (bpm0) - 15.0));
    const double b1 = rig.ctx().snap().S.bpm;
    m.down (at);
    m.dragBy (0.0f, -10.0f, true);
    m.up (at + juce::Point<float> (0.0f, -10.0f), true);
    REQUIRE (rig.ctx().snap().S.bpm == Approx (b1 + 0.5));

    // Never out of the range.
    m.down (at);
    m.dragBy (0.0f, -2000.0f);
    m.up (at, true);
    REQUIRE (rig.ctx().snap().S.bpm == Approx (TopBar::kMaxBpm));
}

TEST_CASE_METHOD (PluginTestFixture, "topbar: a double-click on the tempo opens a field to type it", "[plugin][topbar][tempo]")
{
    Rig rig;
    TopBar& bar = rig.bar();
    Pointer m (bar);
    const auto at = bar.bpmBounds().getCentre().toFloat();
    m.doubleClick (at);
    REQUIRE (bar.isEditingBpm());
    bar.bpmEditor()->setText ("128");
    bar.bpmEditor()->onReturnKey();
    REQUIRE_FALSE (bar.isEditingBpm());
    REQUIRE (rig.ctx().snap().S.bpm == 128.0);

    // Escape leaves it, a wrong number says so and changes nothing.
    m.doubleClick (at);
    bar.bpmEditor()->setText ("90");
    bar.bpmEditor()->onEscapeKey();
    REQUIRE (rig.ctx().snap().S.bpm == 128.0);
    m.doubleClick (at);
    bar.bpmEditor()->setText ("999");
    bar.bpmEditor()->onReturnKey();
    REQUIRE (rig.ctx().snap().S.bpm == 128.0);
    REQUIRE (bar.msgShown() == "tempo: a number from 20 to 400");

    REQUIRE (TopBar::parseBpm ("92.5") == 92.5);
    REQUIRE (TopBar::parseBpm (" 140 bpm") == 140.0);
    REQUIRE_FALSE (TopBar::parseBpm ("").has_value());
    REQUIRE_FALSE (TopBar::parseBpm ("1.2.3").has_value());
    REQUIRE_FALSE (TopBar::parseBpm ("10").has_value());
    REQUIRE_FALSE (TopBar::parseBpm ("abc").has_value());
}

TEST_CASE_METHOD (PluginTestFixture, "topbar: the sync switch; while the host leads the tempo only shows", "[plugin][topbar][tempo]")
{
    Rig rig;
    TopBar& bar = rig.bar();
    REQUIRE (bar.showsSync());
    REQUIRE (rig.ctx().snap().hostSync);

    // The host leads: the tempo is the host's and does not move.
    rig.ctx().post (cmd::SetHostTempo { 140.0 });
    REQUIRE (rig.ctx().snap().hostTempo);
    REQUIRE (rig.ctx().snap().S.bpm == 140.0);
    REQUIRE_FALSE (bar.bpmEditable());
    Pointer m (bar);
    const auto at = bar.bpmBounds().getCentre().toFloat();
    m.down (at);
    m.dragBy (0.0f, -20.0f);
    m.up (at, true);
    m.doubleClick (at);
    REQUIRE_FALSE (bar.isEditingBpm());
    REQUIRE (rig.ctx().snap().S.bpm == 140.0);

    // Sync off: the tempo stays where the host left it and is the plugin's own now.
    const bool undo0 = rig.ctx().snap().canUndo;
    m.click (bar.syncBounds().getCentre().toFloat());
    REQUIRE_FALSE (rig.ctx().snap().hostSync);
    REQUIRE_FALSE (rig.ctx().snap().hostTempo);
    REQUIRE_FALSE (rig.engine.playView().hostSync.load());
    REQUIRE (rig.ctx().snap().S.bpm == 140.0);
    REQUIRE (rig.ctx().snap().canUndo == undo0);   // the switch is no undo step
    REQUIRE (bar.bpmEditable());
    rig.ctx().post (cmd::SetHostTempo { 150.0 });   // the host is not followed
    REQUIRE (rig.ctx().snap().S.bpm == 140.0);
    m.down (at);
    m.dragBy (0.0f, -20.0f);
    m.up (at, true);
    REQUIRE (rig.ctx().snap().S.bpm == 150.0);
    rig.ctx().post (cmd::SetParam { Param::bpm, 100.0 });
    REQUIRE (rig.ctx().snap().S.bpm == 100.0);

    // On again: the host's tempo is back.
    m.click (bar.syncBounds().getCentre().toFloat());
    REQUIRE (rig.ctx().snap().hostSync);
    REQUIRE (rig.ctx().snap().hostTempo);
    REQUIRE (rig.ctx().snap().S.bpm == 150.0);

    // The Standalone app has no switch.
    bar.setShowsSync (false);
    REQUIRE (bar.syncBounds().isEmpty());
    REQUIRE (bar.msgBounds().getX() < bar.bpmBounds().getRight() + 200);
}
