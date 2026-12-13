// StageView: the colour of a wave column (the pure function of the page's drawWave, proto/index.html:545-560), the baked
// wave, and that the images are baked once per snapshot (and once more for a new snapshot or a new scale).
#include <array>
#include <memory>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <juce_gui_basics/juce_gui_basics.h>

#include "plugin/engine/Engine.h"
#include "plugin/ui/Editor.h"
#include "plugin/ui/MotionPrefs.h"
#include "plugin/ui/StageGeom.h"
#include "plugin/ui/StageView.h"
#include "tests/plugin/PluginTestSupport.h"

using namespace tt::plugin;
using namespace tt::plugin::ui;
using Catch::Approx;
using tt::test::plugin_support::makeProcessor;
using tt::test::plugin_support::PluginTestFixture;

namespace
{
using Gains = std::array<double, tt::kLanes>;
constexpr Gains kUnit { 1, 1, 1, 1, 1 };

tt::Stems silentStems (std::size_t n)
{
    tt::Stems s;
    for (auto& v : s)
        v.assign (n, 0.0f);
    return s;
}

// The premultiplied pixel of a baked image at a stage point (getPixelAt would divide by the alpha).
juce::PixelARGB rawPixel (const stagewave::Baked& b, double stageX, double stageY)
{
    const juce::Image::BitmapData bd (b.image, juce::Image::BitmapData::readOnly);
    return *reinterpret_cast<const juce::PixelARGB*> (bd.getPixelPointer (static_cast<int> (stageX - b.dest.getX()), static_cast<int> (stageY - b.dest.getY())));
}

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

    void paint()
    {
        juce::Image img (juce::Image::ARGB, 1240, 392, true);
        juce::Graphics g (img);
        editor->stageView().paintEntireComponent (g, false);
    }

    Engine engine;
    std::unique_ptr<Processor> proc;
    std::unique_ptr<Editor> editor;
};
} // namespace

TEST_CASE ("stage wave: the dominant lane of a column is the biggest stem times its gain", "[plugin][stage]")
{
    auto stems = silentStems (100);
    stems[0][10] = 0.5f;   // tups
    stems[3][10] = 0.4f;   // tones

    REQUIRE (stagewave::dominantLane (stems, kUnit, 0, 100) == 0);
    // The gain decides, not the raw stem: tones at +6 dB (x2) beat tups.
    REQUIRE (stagewave::dominantLane (stems, { 1, 1, 1, 2, 1 }, 0, 100) == 3);
    // A muted lane (gain 0) never wins; with nothing else the column has no colour.
    REQUIRE (stagewave::dominantLane (stems, { 0, 1, 1, 1, 1 }, 0, 100) == 3);
    REQUIRE (stagewave::dominantLane (stems, { 0, 0, 0, 0, 0 }, 0, 100) == -1);
    // A tie goes to the first lane (the page compares with >).
    stems[3][10] = 0.5f;
    REQUIRE (stagewave::dominantLane (stems, kUnit, 0, 100) == 0);
    // A silent column has no colour.
    REQUIRE (stagewave::dominantLane (silentStems (100), kUnit, 0, 100) == -1);
}

TEST_CASE ("stage wave: the stems are read at every second sample inside [i0, i1)", "[plugin][stage]")
{
    auto stems = silentStems (100);
    stems[2][11] = 0.9f;   // an odd place: the page steps from i0 by 2 and never looks here
    REQUIRE (stagewave::dominantLane (stems, kUnit, 10, 20) == -1);
    REQUIRE (stagewave::dominantLane (stems, kUnit, 11, 20) == 2);
    stems[2][11] = 0.0f;
    stems[4][20] = 0.9f;   // i1 itself is outside
    REQUIRE (stagewave::dominantLane (stems, kUnit, 10, 20) == -1);
    REQUIRE (stagewave::dominantLane (stems, kUnit, 10, 21) == 4);
    // A stem shorter than the range is read only as far as it goes.
    REQUIRE (stagewave::dominantLane (silentStems (5), kUnit, 0, 100) == -1);
}

TEST_CASE ("stage wave: columns of a mix", "[plugin][stage]")
{
    // 4 columns over 8 samples: column c covers samples 2c, 2c+1.
    std::vector<float> mix { 0.89f, 0.0f, 0.0f, 0.0f, 0.445f, -0.445f, 0.0f, 0.0f };
    auto stems = silentStems (8);
    stems[1][0] = 0.3f;
    stems[4][4] = 0.2f;
    const auto cols = stagewave::columns (mix, stems, kUnit, 4);
    REQUIRE (cols.size() == 4);
    REQUIRE (cols[0].amp == Approx (1.0f).margin (1e-6));            // (0.89 / 0.89) ^ 0.9
    REQUIRE (cols[0].dom == 1);
    REQUIRE (cols[1].amp == 0.0f);
    REQUIRE (cols[1].dom == -1);
    REQUIRE (cols[2].amp == Approx (std::pow (0.5, 0.9)).margin (1e-6));
    REQUIRE (cols[2].dom == 4);
    REQUIRE (cols[3].dom == -1);
    // The gains of the state: muted = 0, else 10 ^ (db / 20).
    tt::State S;
    S.lanes[1].db = -6;
    S.lanes[2].mute = true;
    const auto g = stagewave::laneGains (S);
    REQUIRE (g[0] == Approx (1.0));
    REQUIRE (g[1] == Approx (std::pow (10.0, -6.0 / 20.0)));
    REQUIRE (g[2] == 0.0);
}

TEST_CASE ("stage wave: the baked wave has the lane colour, a light core and a glow", "[plugin][stage]")
{
    std::vector<stagewave::Column> cols (static_cast<std::size_t> (stage::TW));
    for (std::size_t c = 100; c < 120; ++c)
        cols[c] = { 1.0f, 0 };   // tups: red
    for (const bool fast : { false, true })
    {
        const auto baked = stagewave::bake (cols, fast, 1.0f);
        REQUIRE (baked.image.isValid());
        REQUIRE (baked.dest.getWidth() == Approx (stage::TW + 2 * (fast ? 9 : 30)));
        const float mx = baked.dest.getX(), my = baked.dest.getY();
        const auto at = [&] (double stageX, double stageY) { return rawPixel (baked, stageX, stageY); };
        const double mid = (stage::WY0 + stage::WY1) / 2;
        const auto core = at (stage::TL + 110, mid);          // the light core: more than the red alone
        REQUIRE (core.getRed() > 200);
        REQUIRE (core.getGreen() > 50);
        REQUIRE (core.getBlue() > 50);
        const auto body = at (stage::TL + 110, mid - 50);     // the body of the column: red, half bright
        REQUIRE (body.getRed() > 100);
        REQUIRE (body.getGreen() < 40);
        const auto glow = at (stage::TL + 124, mid);          // a few px right of the columns: only the glow, red
        REQUIRE (glow.getRed() > 0);
        REQUIRE (glow.getRed() < core.getRed());
        REQUIRE (glow.getBlue() <= glow.getRed());
        REQUIRE (at (stage::TL + 600, mid).getAlpha() == 0);  // far away: nothing
    }
    // The fast bake has the smaller glow: the pixel 20 px off the columns is dark, the full one has a light there.
    const auto full = stagewave::bake (cols, false, 1.0f), fast = stagewave::bake (cols, true, 1.0f);
    const double mid = (stage::WY0 + stage::WY1) / 2;
    const auto px = [&] (const stagewave::Baked& b) { return rawPixel (b, stage::TL + 135, mid); };
    REQUIRE (px (full).getRed() > px (fast).getRed());
}

TEST_CASE ("stage wave: bakes at a window scale of 2 keep their size", "[plugin][stage]")
{
    std::vector<stagewave::Column> cols (static_cast<std::size_t> (stage::TW));
    cols[500] = { 0.7f, 3 };
    const auto baked = stagewave::bake (cols, false, 2.0f);
    REQUIRE (baked.image.getWidth() == static_cast<int> (std::ceil (baked.dest.getWidth() * 2)));
    REQUIRE (baked.image.getHeight() == static_cast<int> (std::ceil (baked.dest.getHeight() * 2)));
}

TEST_CASE_METHOD (PluginTestFixture, "stage view: the images are baked once per snapshot", "[plugin][stage]")
{
    Rig rig;
    auto& view = rig.editor->stageView();
    const int before = view.bakeCount();

    rig.paint();
    REQUIRE (view.bakeCount() == before + 1);
    rig.paint();
    rig.paint();
    REQUIRE (view.bakeCount() == before + 1);   // nothing new: only drawn

    rig.editor->context().post (cmd::SetParam { Param::swing, 0.5 });   // a new snapshot
    rig.paint();
    REQUIRE (view.bakeCount() == before + 2);
    rig.paint();
    REQUIRE (view.bakeCount() == before + 2);
}

TEST_CASE_METHOD (PluginTestFixture, "stage view: draws every style and the held child without trouble", "[plugin][stage]")
{
    Rig rig;
    auto& ctx = rig.editor->context();
    for (const char* style : { "boom bap", "trap", "drill", "dilla", "uk garage", "lofi" })
    {
        ctx.post (cmd::SetStyle { style });
        rig.paint();
    }
    ctx.post (cmd::SetParam { Param::bars, 1 });
    rig.paint();
    ctx.post (cmd::NewLitter {});
    ctx.post (cmd::Audition { 1, true });
    rig.paint();
    REQUIRE (ctx.snap().audition != nullptr);
}
