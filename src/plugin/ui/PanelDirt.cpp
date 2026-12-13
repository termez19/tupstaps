#include "plugin/ui/PanelDirt.h"

#include <cmath>

#include "plugin/ui/PanelSource.h"

namespace tt::plugin::ui
{

namespace
{
const juce::Colour kOrange (0xffff9000);   // '#ff9000' (:1275)

juce::String pct (double v)   // index.html:1148
{
    return juce::String (static_cast<int> (std::floor (v * 100.0 + 0.5))) + "%";
}

SliderRow::Spec amountSpec()
{
    SliderRow::Spec s;
    s.label = "amount";
    s.min = 0.0;
    s.max = 1.0;
    s.def = 0.0;
    s.colour = kOrange;
    s.format = pct;
    return s;
}

float baselineIn (float top, float lineH, float px) noexcept
{
    return top + (lineH - 1.32f * px) * 0.5f + 1.02f * px;   // JetBrains Mono: ascent 1.02 em, descent 0.3 em
}

constexpr int kCols = static_cast<int> (384.0f / (kMonoAdvance * PanelDirt::kBlurbPx));   // 64 chars a line
} // namespace

const juce::String& PanelDirt::blurb()
{
    static const juce::String text ("on the whole beat, after the mix. soft: warm tape. hard: a clipped desk. fold: the top folds back into the wave.");
    return text;
}

PanelDirt::PanelDirt (UiContext& c)
    : UiPart (c),
      amount_ (amountSpec()),
      character_ ("character", { { "soft", "soft" }, { "hard", "hard" }, { "fold", "fold" } }, kOrange)
{
    amount_.onBegin = [this] { ctx.beginGesture(); };
    amount_.onChange = [this] (double v) { ctx.post (cmd::SetParam { Param::dirtAmt, v }); };
    amount_.onEnd = [this] { ctx.endGesture(); };
    character_.onClick = [this] (const juce::String& id) { ctx.post (cmd::SetDirtChar { id.toStdString() }); };
    addAndMakeVisible (amount_);
    addAndMakeVisible (character_);

    layoutAll();
    subs += ctx.onSnapshot.connect ([this] { onSnapshotChanged(); });
    onSnapshotChanged();
}

void PanelDirt::layoutAll()
{
    const int lines = std::max (1, static_cast<int> (PanelSource::wrapRuns ({ { blurb(), grey::t3 } }, kCols).size()));
    const int y = static_cast<int> (kLineH) * lines + kBlurbMarginBottom;
    amount_.setBounds (0, y, 384, SliderRow::kHeight);
    character_.setBounds (0, y + SliderRow::kHeight, 384, ChipRow::kHeight);
}

void PanelDirt::onSnapshotChanged()
{
    const State& S = ctx.snap().S;
    if (! ctx.inGesture())
        amount_.setValue (S.dirt.amt);
    character_.setOnly (juce::String::fromUTF8 (S.dirt.ch.c_str()));
    repaint();
}

bool PanelDirt::handleKey (const juce::KeyPress&)
{
    return false;
}

juce::Rectangle<int> PanelDirt::zone() const noexcept
{
    return getLocalBounds();
}

bool PanelDirt::hitTest (int x, int y)
{
    return zone().contains (x, y);
}

void PanelDirt::paint (juce::Graphics& g)
{
    const auto lines = PanelSource::wrapRuns ({ { blurb(), grey::t3 } }, kCols);
    g.setFont (mono (kBlurbPx));
    g.setColour (grey::t3);
    for (std::size_t k = 0; k < lines.size(); ++k)
    {
        const float base = baselineIn (kLineH * static_cast<float> (k), kLineH, kBlurbPx);
        for (const auto& run : lines[k])
            g.drawSingleLineText (run.text, 0, juce::roundToInt (base));
    }
}

} // namespace tt::plugin::ui
