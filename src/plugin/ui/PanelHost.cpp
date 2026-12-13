#include "plugin/ui/PanelHost.h"

#include <cmath>

#include "core/tables.h"
#include "plugin/ui/Controls.h"
#include "plugin/ui/MotionPrefs.h"
#include "plugin/ui/PanelDirt.h"
#include "plugin/ui/PanelFeel.h"
#include "plugin/ui/PanelGroove.h"
#include "plugin/ui/PanelKit.h"
#include "plugin/ui/PanelSound.h"
#include "plugin/ui/PanelSource.h"
#include "plugin/ui/Theme.h"

namespace tt::plugin::ui
{

namespace
{
// pct of the page (index.html:1148): Math.round(v * 100) + '%'.
juce::String pct (double v)
{
    return juce::String (static_cast<int> (std::floor (v * 100.0 + 0.5))) + "%";
}

juce::String str (std::string_view s)
{
    return juce::String::fromUTF8 (s.data(), static_cast<int> (s.size()));
}
} // namespace

PanelHost::PanelHost (UiContext& c) : UiPart (c)
{
    panels_[static_cast<std::size_t> (PanelId::source)] = std::make_unique<PanelSource> (ctx);
    panels_[static_cast<std::size_t> (PanelId::kit)]    = std::make_unique<PanelKit> (ctx);
    panels_[static_cast<std::size_t> (PanelId::groove)] = std::make_unique<PanelGroove> (ctx);
    panels_[static_cast<std::size_t> (PanelId::feel)]   = std::make_unique<PanelFeel> (ctx);
    panels_[static_cast<std::size_t> (PanelId::sound)]  = std::make_unique<PanelSound> (ctx);
    panels_[static_cast<std::size_t> (PanelId::dirt)]   = std::make_unique<PanelDirt> (ctx);
    for (auto& p : panels_)
    {
        p->setBounds (kBodyX, kBodyY, kBodyW, kBodyH);
        addChildComponent (*p);
    }

    ctx.animator.addOnFrame (this);
    subs += ctx.onUiChange.connect ([this] (UiChange what)
    {
        if (what == UiChange::panel)
            show (ctx.ui().panel, true);
        else if (what == UiChange::soundLane)
            repaint (0, 0, getWidth(), kBodyY);   // the value of the sound panel is the lane
    });
    subs += ctx.onSnapshot.connect ([this] { repaint (0, 0, getWidth(), kBodyY); });
    show (ctx.ui().panel, false);
}

PanelHost::~PanelHost()
{
    ctx.animator.want (this, false);
    ctx.animator.removeOnFrame (this);
}

bool PanelHost::handleKey (const juce::KeyPress& key)
{
    return panel (shown_).handleKey (key);
}

void PanelHost::show (PanelId id, bool animate)
{
    shown_ = id;
    for (std::size_t i = 0; i < panels_.size(); ++i)
        panels_[i]->setVisible (i == static_cast<std::size_t> (id));

    animating_ = animate && ! motionReduced();
    swapAtMs_ = ctx.animator.nowMs();
    place (animating_ ? 0.0f : 1.0f);
    ctx.animator.want (this, animating_);
    repaint();
}

void PanelHost::place (float progress)
{
    UiPart& p = panel (shown_);
    if (progress >= 1.0f)
    {
        p.setAlpha (1.0f);
        p.setTransform ({});
        return;
    }
    const float e = easeOut (progress);
    p.setAlpha (e);
    p.setTransform (juce::AffineTransform::translation (0.0f, kRise * (1.0f - e)));
}

void PanelHost::onFrame (double nowMs)
{
    if (! animating_)
        return;
    const float progress = static_cast<float> ((nowMs - swapAtMs_) / kSwapMs);
    if (progress >= 1.0f)
    {
        animating_ = false;
        ctx.animator.want (this, false);
    }
    place (progress);
}

RichText PanelHost::valueText() const
{
    const UiSnapshot& s = ctx.snap();
    const juce::Colour hi = grey::t1, lo = grey::t3;   // .ph .v b and .ph .v (index.html:68-69)
    switch (shown_)
    {
        case PanelId::source:
            if (! s.hasSource)
                return {};
            return { { juce::String (static_cast<int> (s.slices->size())), hi }, { " hits", lo } };
        case PanelId::kit:
        {
            int n = 0;
            if (s.main != nullptr)
                for (const auto& pool : s.main->pools)
                    n += static_cast<int> (pool.size());
            return { { juce::String (n), hi }, { " of " + juce::String (s.S.kitSize) + " hits", lo } };
        }
        case PanelId::groove:
            return { { juce::String::fromUTF8 (s.S.style.c_str()), hi } };
        case PanelId::feel:
            return { { "tight ", lo }, { pct (s.S.tight), hi }, { juce::String::fromUTF8 (" \xC2\xB7 swing "), lo }, { pct (s.S.swing), hi } };
        case PanelId::sound:
            return { { str (tt::kLaneNameViews[static_cast<std::size_t> (ctx.ui().soundLane)]), hi } };
        case PanelId::dirt:
            return { { pct (s.S.dirt.amt), hi }, { " " + juce::String::fromUTF8 (s.S.dirt.ch.c_str()), lo } };
    }
    return {};
}

void PanelHost::paint (juce::Graphics& g)
{
    // .ph: left 18, right 18, top 14; the title 13 px in the colour of the icon, the value 11 px on the same baseline
    // (JetBrains Mono: the baseline is 0.86 em under the top of a line of height 1).
    constexpr float kTitlePx = 13.0f, kValuePx = 11.0f, kPad = 18.0f, kTop = 14.0f;
    const float w = static_cast<float> (getWidth());

    g.setColour (panelColour (shown_));
    g.setFont (mono (kTitlePx).withExtraKerningFactor (0.02f));
    g.drawText (panelName (shown_), juce::Rectangle<float> (kPad, kTop, w * 0.5f, kTitlePx), juce::Justification::centredLeft, false);

    const RichText runs = valueText();
    int chars = 0;
    for (const auto& run : runs)
        chars += run.text.length();
    if (chars == 0)
        return;
    const float top = kTop + 0.86f * (kTitlePx - kValuePx);
    float x = w - kPad - monoWidth (chars, kValuePx);
    g.setFont (mono (kValuePx));
    for (const auto& run : runs)
    {
        const float rw = monoWidth (run.text.length(), kValuePx);
        g.setColour (run.colour);
        g.drawText (run.text, juce::Rectangle<float> (x, top, rw + 2.0f, kValuePx), juce::Justification::centredLeft, false);
        x += rw;
    }
}

} // namespace tt::plugin::ui
