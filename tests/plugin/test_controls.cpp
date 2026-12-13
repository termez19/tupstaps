// The shared controls (src/plugin/ui/Controls.h, LaneGlyphs.h, Sprites.h): the pure maths of the slider drag, the
// layout of chips and buttons, the SVG glyph parser, the sprite cache.
#include <cmath>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "plugin/ui/Controls.h"
#include "plugin/ui/LaneGlyphs.h"
#include "plugin/ui/Sprites.h"
#include "tests/plugin/PluginTestSupport.h"

using namespace tt::plugin::ui;
using Catch::Approx;
using tt::test::plugin_support::PluginTestFixture;

TEST_CASE ("controls: slider track and drag maths", "[plugin][controls]")
{
    // 14ch of 11 px = 92.4 px for the label, 7ch = 46.2 px for the value.
    const auto t = SliderRow::trackRect (384.0f);
    REQUIRE (t.getX() == Approx (92.4f));
    REQUIRE (t.getRight() == Approx (384.0f - 46.2f));
    REQUIRE (t.getHeight() == 22.0f);
    REQUIRE (SliderRow::trackRect (50.0f).getWidth() == 0.0f);

    SliderRow::Spec s;
    s.min = 0.0; s.max = 2.0; s.def = 1.0;
    const double w = 200.0;
    REQUIRE (SliderRow::dragValue (s, 1.0, 50.0, w, false) == Approx (1.5));           // a quarter of the track = a quarter of the range
    REQUIRE (SliderRow::dragValue (s, 1.0, 50.0, w, true) == Approx (1.0 + 0.5 * 0.2));   // Shift: 5 times finer
    REQUIRE (SliderRow::dragValue (s, 1.0, 1000.0, w, false) == 2.0);                  // clamped
    REQUIRE (SliderRow::dragValue (s, 1.0, -1000.0, w, false) == 0.0);
    REQUIRE (SliderRow::dragValue (s, 1.0, 10.0, 0.0, false) == 1.0);                  // no track, no change

    s.min = 3.0; s.max = 8.0; s.step = 1.0;
    REQUIRE (SliderRow::dragValue (s, 5.0, 25.0, 100.0, false) == 6.0);   // 5 + 1.25 -> 6
    REQUIRE (SliderRow::dragValue (s, 5.0, 10.0, 100.0, false) == 6.0);   // 5 + 0.5 -> 6 (Math.round rounds the half up)
    REQUIRE (SliderRow::dragValue (s, 5.0, 9.0, 100.0, false) == 5.0);    // 5 + 0.45 -> 5
}

TEST_CASE_METHOD (PluginTestFixture, "controls: slider row value, display only", "[plugin][controls]")
{
    SliderRow::Spec s;
    s.label = "peak";
    s.min = -36.0; s.max = 6.0; s.def = 0.0;
    s.format = [] (double v) { return juce::String (v, 1) + " dB"; };
    SliderRow row (s);
    REQUIRE (row.value() == 0.0);
    REQUIRE (row.valueText() == "0.0 dB");
    row.setValue (9.5);                        // out of the range: the text is the value, the fill stands at the edge
    REQUIRE (row.value() == 9.5);
    REQUIRE (row.fraction() == 1.0);
    row.setValue (-50.0);
    REQUIRE (row.fraction() == 0.0);
    row.setDisplayOnly (true);
    row.setDisplayText ("+9.5 dB");
    REQUIRE (row.isDisplayOnly());
    REQUIRE (row.valueText() == "+9.5 dB");
    row.setDisplayText ({});
    REQUIRE (row.valueText() == "-50.0 dB");
}

TEST_CASE_METHOD (PluginTestFixture, "controls: chip row layout and states", "[plugin][controls]")
{
    ChipRow row ("swing on", { { "16", "16ths" }, { "8", "8ths" }, { "x", "off" } });
    const auto r = row.layout (384.0f);
    REQUIRE (r.size() == 3);
    // The label is 8ch = 52.8 px, then a 12 px gap, then the chips 12 px apart, as wide as their text.
    REQUIRE (r[0].getX() == Approx (52.8f + 12.0f));
    REQUIRE (r[0].getWidth() == Approx (5 * 6.6f));
    REQUIRE (r[1].getX() == Approx (r[0].getRight() + 12.0f));
    REQUIRE (row.heightForWidth (384.0f) == 24);

    row.setOn ("16", true);
    row.setOn ("x", true);                      // several can be lit
    REQUIRE (row.isOn ("16"));
    REQUIRE_FALSE (row.isOn ("8"));
    REQUIRE (row.isOn ("x"));
    row.setOnly ("8");
    REQUIRE (row.isOn ("8"));
    REQUIRE_FALSE (row.isOn ("16"));
    row.setDisabled ("x", true);
    REQUIRE (row.isDisabled ("x"));
    REQUIRE_FALSE (row.isDisabled ("8"));
    row.setSize (384, 24);
    REQUIRE (row.chipAt (r[1].getCentre()) == 1);
    REQUIRE (row.chipAt ({ 2.0f, 12.0f }) == -1);   // on the label
}

TEST_CASE_METHOD (PluginTestFixture, "controls: wrapping chip row", "[plugin][controls]")
{
    ChipRow row ("", { { "a", "aaaaaaaaaa" }, { "b", "bbbbbbbbbb" }, { "c", "cccccccccc" } }, accent::main, true);   // 66 px each
    // 150 px: two chips fit (66 + 12 + 66 = 144), the third goes to the second row, 11 + 6 px lower.
    const auto r = row.layout (150.0f);
    REQUIRE (r[0].getY() == 0.0f);
    REQUIRE (r[1].getY() == 0.0f);
    REQUIRE (r[2].getY() == Approx (17.0f));
    REQUIRE (r[2].getX() == 0.0f);
    REQUIRE (row.heightForWidth (150.0f) == 28 + ChipRow::kWrapMarginBottom);
    REQUIRE (row.heightForWidth (1000.0f) == 11 + ChipRow::kWrapMarginBottom);
}

TEST_CASE_METHOD (PluginTestFixture, "controls: top button size and hot flash", "[plugin][controls]")
{
    TextBtn plain ("nudge");
    REQUIRE (plain.preferredWidth() == static_cast<int> (std::ceil (5 * 6.6)) + 16);   // 33 + 16 = 49
    TextBtn tiny ("");
    REQUIRE (tiny.preferredWidth() == TextBtn::kMinW);                                // the minimum width of 40
    juce::Path icon;
    icon.addEllipse (2.0f, 2.0f, 10.0f, 10.0f);
    TextBtn withIcon ("play");
    withIcon.setIcon (icon);
    REQUIRE (withIcon.preferredWidth() == 22 + 7 + static_cast<int> (std::ceil (4 * 6.6)) + 16);
    withIcon.setCompact (true);
    REQUIRE (withIcon.preferredWidth() == 22 + 7 + static_cast<int> (std::ceil (4 * 6.6)) + 18);

    REQUIRE_FALSE (plain.isHot());
    plain.flash();
    REQUIRE (plain.isHot());
    REQUIRE (TextBtn::kHotMs == 180);
    plain.setHot (false);
    REQUIRE_FALSE (plain.isHot());
    plain.setDisabled (true);
    REQUIRE (plain.isDisabled());
}

TEST_CASE ("controls: value tip box", "[plugin][controls]")
{
    // 4 chars: 4 * 6.6 + 14 wide, 11 + 8 high, centred on the anchor, 2 px under it.
    const auto b = ValueTip::boxFor ({ 100.0f, 50.0f, 40.0f, 30.0f }, 4);
    REQUIRE (b.getWidth() == Approx (4 * 6.6f + 14.0f));
    REQUIRE (b.getHeight() == 19.0f);
    REQUIRE (b.getCentreX() == Approx (120.0f));
    REQUIRE (b.getY() == 82.0f);
}

TEST_CASE ("controls: svg path parser", "[plugin][controls]")
{
    const auto p = parseSvgPath ("M1 8 L3 3 L4 13");
    REQUIRE (p.getBounds().getX() == 1.0f);
    REQUIRE (p.getBounds().getRight() == 4.0f);
    REQUIRE (p.getBounds().getY() == 3.0f);
    REQUIRE (p.getBounds().getBottom() == 13.0f);

    // Numbers with a sign need no blank; commas work; extra pairs after M are linetos.
    const auto q = parseSvgPath ("M1,8 3-3 5 8");
    REQUIRE (q.getBounds().getY() == -3.0f);
    REQUIRE (q.getBounds().getRight() == 5.0f);

    REQUIRE (parseSvgPath ("").isEmpty());

    // Every glyph of the page parses, stays in its 28 x 16 box (the cubic control points of tups reach out, the curve does not).
    for (int l = 0; l < 5; ++l)
    {
        const auto& g = laneGlyph (l);
        REQUIRE_FALSE (g.isEmpty());
        const auto bb = g.getBounds();
        INFO ("lane " << l);
        REQUIRE (bb.getX() == Approx (1.0f));
        REQUIRE (bb.getRight() == Approx (l == 3 ? 25.0f : 27.0f).margin (0.01));   // tones ends at 25 (:267)
        REQUIRE (bb.getY() >= -4.0f);
        REQUIRE (bb.getBottom() <= 20.0f);
    }
    REQUIRE (laneGlyph (5).isEmpty());
    REQUIRE (laneGlyph (-1).isEmpty());
    // taps (:264): 14 segments of L.
    REQUIRE (laneGlyph (1).getBounds().getY() == 2.0f);
    REQUIRE (laneGlyph (1).getBounds().getBottom() == 14.0f);
    // tones: Q then T reflect the control point: the wave dips below the line after rising above it.
    const auto tones = laneGlyph (3).getBounds();
    REQUIRE (tones.getY() < 8.0f);
    REQUIRE (tones.getBottom() > 8.0f);
}

TEST_CASE ("controls: lane colours are the page's HUE", "[plugin][controls]")
{
    REQUIRE (laneColour (0) == juce::Colour (0xffff0000));
    REQUIRE (laneColour (1) == juce::Colour (0xffff9000));
    REQUIRE (laneColour (2) == juce::Colour (0xffffe600));
    REQUIRE (laneColour (3) == juce::Colour (0xff00e1ff));
    REQUIRE (laneColour (4) == juce::Colour (0xff9a4dff));
}

TEST_CASE_METHOD (PluginTestFixture, "controls: sprite gradient and cache", "[plugin][controls]")
{
    Sprites sprites;
    const juce::Colour hue (0xff00e1ff);
    const auto& img = sprites.get (hue);
    REQUIRE (img.getWidth() == 48);
    REQUIRE (img.getHeight() == 48);

    // The middle is the hue mixed 75% with white, opaque; the rim is clear (the gradient ends at the radius 24).
    const auto mid = img.getPixelAt (24, 24);
    REQUIRE (mid.getAlpha() >= 240);
    REQUIRE (mid.getRed() > 150);
    REQUIRE (img.getPixelAt (0, 0).getAlpha() == 0);
    REQUIRE (img.getPixelAt (47, 47).getAlpha() == 0);
    // Alpha falls from the middle to the rim along the radius.
    int prev = 256;
    for (int x = 24; x < 48; ++x)
    {
        const int a = img.getPixelAt (x, 24).getAlpha();
        REQUIRE (a <= prev);
        prev = a;
    }

    // One bake per colour, then the cache answers; the bytes are claimed.
    const int before = sprites.bakes();
    sprites.get (hue);
    REQUIRE (sprites.bakes() == before);
    sprites.get (juce::Colour (0xffff0000));
    REQUIRE (sprites.bakes() == before + 1);
    REQUIRE (sprites.size() == 2);
    REQUIRE (sprites.bytes() == 2u * 48u * 48u * 4u);
    sprites.clear();
    REQUIRE (sprites.bytes() == 0u);
}
