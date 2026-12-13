// The gallery of the shared controls (src/plugin/ui/Controls.h, LaneGlyphs.h, Sprites.h) for review by eye: sliders at
// several values, chips, buttons, the value tip, the lane glyphs in their colours, the glow sprites of the five lanes.
// It is a black child over the whole editor and goes away with it.
#include <memory>
#include <vector>

#include "tools/ui/UiStates.h"

#include "core/tables.h"
#include "plugin/ui/Controls.h"
#include "plugin/ui/LaneGlyphs.h"
#include "plugin/ui/Sprites.h"
#include "plugin/ui/StageGeom.h"
#include "plugin/ui/Theme.h"

namespace
{
using namespace tt::plugin::ui;

juce::Path dicePath()
{
    juce::Path p;
    p.addRoundedRectangle (3.0f, 2.0f, 14.0f, 14.0f, 2.0f);
    p.addEllipse (7.0f, 6.0f, 1.6f, 1.6f);
    p.addEllipse (12.0f, 10.5f, 1.6f, 1.6f);
    return p;
}

class Gallery final : public juce::Component, private juce::ComponentListener
{
public:
    explicit Gallery (juce::Component& host) : host_ (host)
    {
        setOpaque (true);
        setBounds (0, 0, frame::w, frame::h);
        host_.addAndMakeVisible (this);
        host_.addComponentListener (this);

        // Sliders in the middle panel: x 468 (454 + 14), 384 wide, 22 px rows (the page's #body is 18 px in).
        struct S { const char* label; double min, max, def, v; double step; juce::Colour c; int dec; const char* unit; };
        const S rows[] {
            { "sensitivity", 0, 1, 0.5, 0.0, 0, accent::main, 2, "" },
            { "kit size", 3, 8, 5, 5.0, 1, accent::main, 0, "" },
            { "push", 0, 2, 1, 1.0, 0, tt::plugin::ui::laneColour (1), 2, "" },
            { "swing", 0, 1, 0.18, 0.18, 0, tt::plugin::ui::laneColour (3), 0, "%" },
            { "tempo", 60, 180, 92, 92.0, 1, accent::play, 0, " bpm" },
            { "tape amt", 0, 1, 0.6, 1.0, 0, tt::plugin::ui::laneColour (4), 2, "" },
        };
        int y = 0;
        for (const auto& r : rows)
        {
            SliderRow::Spec sp;
            sp.label = r.label;
            sp.min = r.min; sp.max = r.max; sp.def = r.def; sp.step = r.step; sp.colour = r.c;
            const int dec = r.dec;
            const juce::String unit = r.unit;
            const bool pct = unit == "%";
            sp.format = [dec, unit, pct] (double v) { return pct ? juce::String (juce::roundToInt (v * 100.0)) + unit : juce::String (v, dec) + unit; };
            auto row = std::make_unique<SliderRow> (sp);
            row->setValue (r.v);
            row->setBounds (468, 40 + y, 384, SliderRow::kHeight);
            addAndMakeVisible (*row);
            sliders_.push_back (std::move (row));
            y += 26;
        }
        // Display only: the value is out of the range, the text says more than the track.
        {
            SliderRow::Spec sp;
            sp.label = "peak";
            sp.min = -36; sp.max = 6; sp.def = 0; sp.colour = accent::main;
            auto row = std::make_unique<SliderRow> (sp);
            row->setDisplayOnly (true);
            row->setValue (9.5);
            row->setDisplayText ("+9.5 dB");
            row->setBounds (468, 40 + y, 384, SliderRow::kHeight);
            addAndMakeVisible (*row);
            sliders_.push_back (std::move (row));
        }

        auto chips = [this] (ChipRow* row, int y)
        {
            row->setBounds (468, y, 384, row->heightForWidth (384.0f));
            addAndMakeVisible (*row);
            chips_.emplace_back (row);
        };
        auto* c1 = new ChipRow ("swing on", { { "16", "16ths" }, { "8", "8ths" } });
        c1->setOnly ("16");
        chips (c1, 240);
        auto* c2 = new ChipRow ("style", { { "a", "boom bap" }, { "b", "trap" }, { "c", "the source itself" }, { "d", "dilla" }, { "e", "drill" }, { "f", "uk garage" }, { "g", "lofi" }}, accent::main, true);
        c2->setOn ("b", true);
        c2->setOn ("e", true);
        c2->setDisabled ("c", true);
        chips (c2, 276);
        auto* c3 = new ChipRow ("soft/hard", { { "s", "soft" }, { "h", "hard" }, { "f", "fold" } }, laneColour (0));
        c3->setOnly ("h");
        chips (c3, 330);

        // Buttons of the top line.
        int bx = 20;
        auto btn = [&] (const char* text, bool icon, int mode)
        {
            auto b = std::make_unique<TextBtn> (text);
            if (icon)
                b->setIcon (dicePath());
            if (mode == 1) b->setDisabled (true);
            if (mode == 2) b->setHot (true);
            if (mode == 3) { b->setOn (true); b->setColour (accent::play); }
            b->setBounds (bx, 400, b->preferredWidth(), TextBtn::kHeight);
            bx += b->getWidth() + 6;
            addAndMakeVisible (*b);
            buttons_.push_back (std::move (b));
        };
        btn ("", true, 0);
        btn ("nudge", false, 0);
        btn ("undo", false, 1);
        btn ("redo", true, 2);
        btn ("play", true, 3);

        tip_ = std::make_unique<ValueTip>();
        addAndMakeVisible (*tip_);
        tip_->showAt ({ 380, 396, 48, 24 }, "0.62");
    }

    ~Gallery() override { host_.removeComponentListener (this); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (grey::bg);
        g.setFont (mono (11.0f));
        g.setColour (grey::t3);
        g.drawText ("sliders and chips (middle panel)", 468, 20, 384, 14, juce::Justification::centredLeft, false);
        g.drawText ("lane glyphs", 20, 20, 200, 14, juce::Justification::centredLeft, false);
        g.drawText ("sprites", 20, 200, 200, 14, juce::Justification::centredLeft, false);
        g.drawText ("buttons, value tip", 20, 380, 300, 14, juce::Justification::centredLeft, false);
        g.drawText ("stage geometry", 900, 20, 300, 14, juce::Justification::centredLeft, false);

        // Lane glyphs: 28 x 16, 1.2 px, round, in the lane colour with a soft glow like the mix row.
        for (int l = 0; l < 5; ++l)
        {
            const auto c = laneColour (l);
            const juce::Graphics::ScopedSaveState s (g);
            g.addTransform (juce::AffineTransform::translation (20.0f, 50.0f + 30.0f * static_cast<float> (l)));
            glow_.draw (g, laneGlyph (l), c, kBtnLike, static_cast<std::uint64_t> (l + 1));
            g.setFont (mono (10.0f));
            g.setColour (grey::t2);
            g.drawText (juce::String (tt::kLaneNameViews[static_cast<std::size_t> (l)].data(), tt::kLaneNameViews[static_cast<std::size_t> (l)].size()),
                        40, -3, 90, 22, juce::Justification::centredLeft, false);
        }

        // Sprites of the five lane colours on black: 48 px as baked and 96 px scaled.
        for (int l = 0; l < 5; ++l)
        {
            sprites_.draw (g, laneColour (l), { 20.0f + 56.0f * static_cast<float> (l), 224.0f, 48.0f, 48.0f });
            sprites_.draw (g, laneColour (l), { 20.0f + 56.0f * static_cast<float> (l), 280.0f, 48.0f, 48.0f }, 0.5f);
        }
        sprites_.draw (g, juce::Colour (0xff00ffa2), { 310.0f, 224.0f, 68.0f, 104.0f }, 0.5f);

        // The stage grid of the page in a small view: the lanes, the zone of the curves, a hit of each kind in step 3 of 16.
        namespace st = tt::plugin::ui::stage;
        const juce::Graphics::ScopedSaveState s (g);
        g.addTransform (juce::AffineTransform::scale (0.28f).translated (900.0f, 44.0f));
        g.setColour (grey::line);
        g.drawRect (static_cast<float> (st::TL), static_cast<float> (st::WY0), static_cast<float> (st::TW), static_cast<float> (st::WY1 - st::WY0), 2.0f);
        for (int l = 0; l < 5; ++l)
        {
            g.drawRect (static_cast<float> (st::TL), static_cast<float> (st::laneY (l)), static_cast<float> (st::TW), static_cast<float> (st::LH), 2.0f);
            const double steps = 16;
            const double sd = 1.0;
            const int kinds[5][4] { { 0, 0, 0, 0 }, { 1, 0, 0, 0 }, { 0, 2, 0, 0 }, { 0, 0, 1, 0 }, { 0, 0, 0, 3 } };
            const double x = st::hitX (3, 3.6 * sd, sd, static_cast<int> (steps), kinds[l][0], kinds[l][1], kinds[l][2] != 0, kinds[l][3]);
            g.setColour (laneColour (l));
            g.fillRect (static_cast<float> (x), static_cast<float> (st::laneY (l) + 4), static_cast<float> (st::hitWidth (kinds[l][0], kinds[l][1], kinds[l][2] != 0, kinds[l][3])), 14.0f);
        }
    }

private:
    void componentBeingDeleted (juce::Component&) override { delete this; }

    static constexpr GlowRecipe kBtnLike { { { { 3.0f, 1.2f, 0.7f, 0.0f }, { 0.0f, 1.2f, 1.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 0.0f } } }, 2 };

    juce::Component& host_;
    std::vector<std::unique_ptr<SliderRow>> sliders_;
    std::vector<std::unique_ptr<ChipRow>> chips_;
    std::vector<std::unique_ptr<TextBtn>> buttons_;
    std::unique_ptr<ValueTip> tip_;
    GlowCache glow_;
    Sprites sprites_;
};

void setupGallery (tt::ui_tool::StateEnv& env)
{
    new Gallery (env.editor);   // owns itself: deleted with the editor
    env.editor.animator().tickForTest (16.0);
}
}

TT_UI_STATE (gallery, setupGallery);
