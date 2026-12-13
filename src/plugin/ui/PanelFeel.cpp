#include "plugin/ui/PanelFeel.h"

#include <cmath>

#include "plugin/ui/PanelSource.h"

namespace tt::plugin::ui
{

namespace
{
const juce::Colour kYellow (0xffffe600);   // '#ffe600' (:1247)

juce::String pct (double v)   // index.html:1148
{
    return juce::String (static_cast<int> (std::floor (v * 100.0 + 0.5))) + "%";
}

SliderRow::Spec spec (const juce::String& label, double mn, double mx, double def, double step,
                      std::function<juce::String (double)> fmt)
{
    SliderRow::Spec s;
    s.label = label;
    s.min = mn;
    s.max = mx;
    s.def = def;
    s.step = step;
    s.colour = kYellow;
    s.format = std::move (fmt);
    return s;
}

// JS: v + ' bpm' with v a whole number (step 1)
juce::String bpmText (double v)
{
    return juce::String (static_cast<int> (std::floor (v + 0.5))) + " bpm";
}

float baselineIn (float top, float lineH, float px) noexcept
{
    return top + (lineH - 1.32f * px) * 0.5f + 1.02f * px;   // JetBrains Mono: ascent 1.02 em, descent 0.3 em
}

constexpr int kCols = static_cast<int> (384.0f / (kMonoAdvance * PanelFeel::kBlurbPx));   // 64 chars a line
} // namespace

const juce::String& PanelFeel::blurb()
{
    // T.LOOSE_MS = 12 (dsp.js:612)
    static const juce::String text ("time and hands. tight 100% = every hit dead on the grid, 0% = a loose hand: each hit up to 12 ms early or late "
                                    "(the same ones every time). swing = every second 16th (or 8th) comes late; 67% is a triplet feel.");
    return text;
}

juce::String PanelFeel::hostTempoText (double bpm)
{
    // the value column is 7 chars: "200 bpm" fits, "120.5 bpm" does not (it would be cut): then the number alone
    juce::String n = std::abs (bpm - std::floor (bpm)) < 1e-9 ? juce::String (static_cast<int> (std::floor (bpm))) : juce::String (bpm, 2);
    if (n.contains ("."))
        n = n.trimCharactersAtEnd ("0").trimCharactersAtEnd (".");
    const juce::String full = n + " bpm";
    return full.length() <= static_cast<int> (SliderRow::kValueCh) ? full : n;
}

PanelFeel::PanelFeel (UiContext& c)
    : UiPart (c),
      tempo_ (spec ("tempo", 60.0, 180.0, 92.0, 1.0, bpmText)),
      tight_ (spec ("tight", 0.0, 1.0, 1.0, 0.0, [] (double v) { return v >= 0.995 ? juce::String ("on grid") : v <= 0.005 ? juce::String ("loose") : pct (v); })),
      swing_ (spec ("swing", 0.0, 1.0, 0.18, 0.0, pct)),   // 0.18 as in the prototype, not the 0.32 of the default state
      swingOn_ ("swing on", { { "16", "16ths" }, { "8", "8ths" } }, kYellow),
      bars_ ("bars", { { "1", "1" }, { "2", "2" }, { "4", "4" } }, kYellow),
      tempoMode_ ("tempo", { { "follow", "follows the style" }, { "locked", "locked" } }, kYellow)
{
    const auto bind = [this] (SliderRow& row, Param p)
    {
        row.onBegin = [this] { ctx.beginGesture(); };
        row.onChange = [this, p] (double v) { ctx.post (cmd::SetParam { p, v }); };
        row.onEnd = [this] { ctx.endGesture(); };
    };
    bind (tight_, Param::tight);
    bind (swing_, Param::swing);

    // the tempo: a row that takes the host's tempo does nothing
    tempo_.onBegin = [this]
    {
        if (ctx.snap().hostTempo)
            return;
        tempoDragging_ = true;
        ctx.beginGesture();
    };
    tempo_.onChange = [this] (double v)
    {
        if (! ctx.snap().hostTempo)
            ctx.post (cmd::SetParam { Param::bpm, v });
    };
    tempo_.onEnd = [this]
    {
        if (tempoDragging_)
            ctx.endGesture();
        tempoDragging_ = false;
    };

    swingOn_.onClick = [this] (const juce::String& id) { ctx.post (cmd::SetParam { Param::swingGrid, static_cast<double> (id.getIntValue()) }); };
    bars_.onClick = [this] (const juce::String& id) { ctx.post (cmd::SetParam { Param::bars, static_cast<double> (id.getIntValue()) }); };
    tempoMode_.onClick = [this] (const juce::String& id)
    {
        if (! ctx.snap().hostTempo)
            ctx.post (cmd::SetParam { Param::tempoLock, id == "locked" ? 1.0 : 0.0 });
    };

    for (juce::Component* comp : { static_cast<juce::Component*> (&tempo_), static_cast<juce::Component*> (&tight_),
                                   static_cast<juce::Component*> (&swing_), static_cast<juce::Component*> (&swingOn_),
                                   static_cast<juce::Component*> (&bars_), static_cast<juce::Component*> (&tempoMode_) })
        addAndMakeVisible (*comp);

    subs += ctx.onSnapshot.connect ([this] { onSnapshotChanged(); });
    layoutAll();
    onSnapshotChanged();
}

void PanelFeel::layoutAll()
{
    const int lines = std::max (1, static_cast<int> (PanelSource::wrapRuns ({ { blurb(), grey::t3 } }, kCols).size()));
    rowsY_ = static_cast<int> (kLineH) * lines + kBlurbMarginBottom;
    constexpr int w = 384;
    int y = rowsY_;
    for (SliderRow* r : { &tempo_, &tight_, &swing_ })
    {
        r->setBounds (0, y, w, SliderRow::kHeight);
        y += SliderRow::kHeight;
    }
    for (ChipRow* r : { &swingOn_, &bars_, &tempoMode_ })
    {
        r->setBounds (0, y, w, ChipRow::kHeight);
        y += ChipRow::kHeight;
    }
}

void PanelFeel::onSnapshotChanged()
{
    const UiSnapshot& s = ctx.snap();
    const State& S = s.S;
    const bool host = s.hostTempo;

    if (host && tempoDragging_)
    {
        tempoDragging_ = false;   // the drag ends here: the row stops taking the mouse
        ctx.endGesture();
    }
    tempo_.setDisplayOnly (host);
    tempo_.setDisplayText (host ? hostTempoText (S.bpm) : juce::String());
    if (host || ! ctx.inGesture())
        tempo_.setValue (S.bpm);
    tempoMode_.setDisabled ("follow", host);
    tempoMode_.setDisabled ("locked", host);

    if (! ctx.inGesture())
    {
        tight_.setValue (S.tight);
        swing_.setValue (S.swing);
    }
    swingOn_.setOnly (S.swingGrid == 8 ? "8" : "16");
    bars_.setOnly (juce::String (S.bars));
    tempoMode_.setOnly (S.tempoLock ? "locked" : "follow");
    repaint();
}

bool PanelFeel::handleKey (const juce::KeyPress&)
{
    return false;
}

juce::Rectangle<int> PanelFeel::zone() const noexcept
{
    return getLocalBounds();
}

bool PanelFeel::hitTest (int x, int y)
{
    return zone().contains (x, y);
}

void PanelFeel::paint (juce::Graphics& g)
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
