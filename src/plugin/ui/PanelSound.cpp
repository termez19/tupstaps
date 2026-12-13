#include "plugin/ui/PanelSound.h"

#include <cmath>

#include "core/tables.h"
#include "plugin/ui/LaneGlyphs.h"

namespace tt::plugin::ui
{

namespace
{
const juce::Colour kPink (0xffff2bb5);   // '#ff2bb5' (:1265)
constexpr int kLanesN = 5;

juce::String pct (double v)   // index.html:1148
{
    return juce::String (static_cast<int> (std::floor (v * 100.0 + 0.5))) + "%";
}

juce::String whole (double v)
{
    return juce::String (static_cast<int> (std::floor (v + 0.5)));
}

SliderRow::Spec spec (const juce::String& label, double mn, double mx, double def, double step, juce::Colour c,
                      std::function<juce::String (double)> fmt)
{
    SliderRow::Spec s;
    s.label = label;
    s.min = mn;
    s.max = mx;
    s.def = def;
    s.step = step;
    s.colour = c;
    s.format = std::move (fmt);
    return s;
}

std::vector<ChipRow::Chip> laneChips()
{
    std::vector<ChipRow::Chip> chips;
    for (int l = 0; l < kLanesN; ++l)
    {
        const auto n = tt::kLaneNameViews[static_cast<std::size_t> (l)];
        const auto name = juce::String::fromUTF8 (n.data(), static_cast<int> (n.size()));
        chips.push_back ({ juce::String (l), name });
    }
    return chips;
}
} // namespace

juce::String PanelSound::pitchText (double v)
{
    return (v > 0.0 ? juce::String ("+") : juce::String()) + whole (v) + " st";
}

juce::String PanelSound::toneText (double v)
{
    return v < -0.05 ? "dark " + pct (-v) : v > 0.05 ? "bright " + pct (v) : juce::String ("flat");
}

PanelSound::PanelSound (UiContext& c)
    : UiPart (c),
      tape_ (spec ("tape", 0.0, 1.0, 0.6, 0.0, kPink, pct)),
      reverse_ (spec ("reverse", 0.0, 1.0, 0.12, 0.0, kPink, pct)),
      stutter_ (spec ("stutter", 0.0, 1.0, 0.12, 0.0, kPink, pct)),
      spread_ (spec ("pitch spread", 0.0, 12.0, 0.0, 1.0, kPink, [] (double v) { return juce::String::fromUTF8 ("\xC2\xB1") + whole (v) + " st"; })),
      tapeOn_ ("tape on", laneChips(), kPink)
{
    const auto bind = [this] (SliderRow& row, Param p)
    {
        row.onBegin = [this] { ctx.beginGesture(); };
        row.onChange = [this, p] (double v) { ctx.post (cmd::SetParam { p, v }); };
        row.onEnd = [this] { ctx.endGesture(); };
        addAndMakeVisible (row);
    };
    bind (tape_, Param::tapeAmt);
    bind (reverse_, Param::tapeRev);
    bind (stutter_, Param::tapeRat);
    bind (spread_, Param::tapePitch);

    tapeOn_.onClick = [this] (const juce::String& id)
    {
        const int l = id.getIntValue();
        const bool now = ctx.snap().S.tape.lanes[static_cast<std::size_t> (l)];
        ctx.post (cmd::SetLaneParam { l, LaneParam::tape, now ? 0.0 : 1.0 });
    };
    addAndMakeVisible (tapeOn_);

    for (int l = 0; l < kLanesN; ++l)
        buildSet (l);
    layoutAll();
    subs += ctx.onSnapshot.connect ([this] { onSnapshotChanged(); });
    subs += ctx.onUiChange.connect ([this] (UiChange what)
    {
        if (what == UiChange::soundLane)
            onSnapshotChanged();
    });
    onSnapshotChanged();
}

void PanelSound::buildSet (int l)
{
    const juce::Colour hue = laneColour (l);
    LaneSet& set = sets_[static_cast<std::size_t> (l)];

    set.chips = std::make_unique<ChipRow> ("lane", laneChips(), hue);
    set.chips->onClick = [this] (const juce::String& id) { ctx.setSoundLane (id.getIntValue()); };

    const auto make = [this, hue, l] (const juce::String& label, double mn, double mx, double def, double step, SndParam p,
                                      std::function<juce::String (double)> fmt)
    {
        auto row = std::make_unique<SliderRow> (spec (label, mn, mx, def, step, hue, std::move (fmt)));
        row->onBegin = [this] { ctx.beginGesture(); };
        row->onChange = [this, p, l] (double v) { ctx.post (cmd::SetSnd { l, p, v }); };
        row->onEnd = [this] { ctx.endGesture(); };
        return row;
    };
    set.pitch = make ("pitch", -12.0, 12.0, 0.0, 1.0, SndParam::pitch, pitchText);
    set.decay = make ("decay", 0.1, 1.0, 1.0, 0.0, SndParam::decay, pct);
    set.tone = make ("tone", -1.0, 1.0, 0.0, 0.0, SndParam::tone, toneText);
    set.space = make ("space", 0.0, 1.0, 0.0, 0.0, SndParam::space, pct);

    for (juce::Component* comp : { static_cast<juce::Component*> (set.chips.get()), static_cast<juce::Component*> (set.pitch.get()),
                                   static_cast<juce::Component*> (set.decay.get()), static_cast<juce::Component*> (set.tone.get()),
                                   static_cast<juce::Component*> (set.space.get()) })
        addChildComponent (*comp);
}

void PanelSound::layoutAll()
{
    constexpr int w = 384;
    for (auto& set : sets_)
    {
        int y = 0;
        set.chips->setBounds (0, y, w, ChipRow::kHeight);
        y += ChipRow::kHeight;
        for (SliderRow* r : { set.pitch.get(), set.decay.get(), set.tone.get(), set.space.get() })
        {
            r->setBounds (0, y, w, SliderRow::kHeight);
            y += SliderRow::kHeight;
        }
    }
    int y = ChipRow::kHeight + 4 * SliderRow::kHeight + 17;   // .sep: 1 px with 8 px above and under
    for (SliderRow* r : { &tape_, &reverse_, &stutter_, &spread_ })
    {
        r->setBounds (0, y, w, SliderRow::kHeight);
        y += SliderRow::kHeight;
    }
    tapeOn_.setBounds (0, y, w, ChipRow::kHeight);
}

void PanelSound::showLane()
{
    const int l = ctx.ui().soundLane;
    for (int i = 0; i < kLanesN; ++i)
    {
        LaneSet& set = sets_[static_cast<std::size_t> (i)];
        const bool on = i == l;
        for (juce::Component* comp : { static_cast<juce::Component*> (set.chips.get()), static_cast<juce::Component*> (set.pitch.get()),
                                       static_cast<juce::Component*> (set.decay.get()), static_cast<juce::Component*> (set.tone.get()),
                                       static_cast<juce::Component*> (set.space.get()) })
            comp->setVisible (on);
    }
}

void PanelSound::onSnapshotChanged()
{
    const UiSnapshot& s = ctx.snap();
    showLane();
    for (int l = 0; l < kLanesN; ++l)
        sets_[static_cast<std::size_t> (l)].chips->setOnly (juce::String (ctx.ui().soundLane));
    for (int i = 0; i < kLanesN; ++i)
        tapeOn_.setOn (juce::String (i), s.S.tape.lanes[static_cast<std::size_t> (i)]);
    if (! ctx.inGesture())
    {
        for (int l = 0; l < kLanesN; ++l)
        {
            LaneSet& set = sets_[static_cast<std::size_t> (l)];
            const Snd& n = s.S.snd[static_cast<std::size_t> (l)];
            set.pitch->setValue (n.pitch);
            set.decay->setValue (n.decay);
            set.tone->setValue (n.tone);
            set.space->setValue (n.space);
        }
        tape_.setValue (s.S.tape.amt);
        reverse_.setValue (s.S.tape.rev);
        stutter_.setValue (s.S.tape.rat);
        spread_.setValue (s.S.tape.pitch);
    }
    repaint();
}

bool PanelSound::handleKey (const juce::KeyPress&)
{
    return false;
}

juce::Rectangle<int> PanelSound::zone() const noexcept
{
    return getLocalBounds();
}

bool PanelSound::hitTest (int x, int y)
{
    return zone().contains (x, y);
}

void PanelSound::paint (juce::Graphics& g)
{
    // .sep: a hairline #1c1c1c between the lane and the tape, 8 px of space above and under (the sliders end at 24 + 4 * 22)
    g.setColour (juce::Colour (0xff1c1c1c));
    g.fillRect (0, ChipRow::kHeight + 4 * SliderRow::kHeight + 8, getWidth(), 1);
}

} // namespace tt::plugin::ui
