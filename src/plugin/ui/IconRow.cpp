#include "plugin/ui/IconRow.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "plugin/ui/LaneGlyphs.h"

namespace tt::plugin::ui
{

namespace
{
constexpr std::array<PanelId, kPanelCount> kOrder { PanelId::source, PanelId::kit, PanelId::groove,
                                                    PanelId::feel, PanelId::sound, PanelId::dirt };

constexpr float kBoxW = IconRow::kGridW / static_cast<float> (IconRow::kCols);   // grid-template-columns: repeat(3, 1fr)

// ICONS[].main of the page (index.html:1062-1072).
const IconRow::Main kMain[kPanelCount] = {
    { 0.0, 1.0, 0.55, 0.0 },   // source: sens
    { 3.0, 8.0, 8.0, 1.0 },    // kit: kitSize
    { 0.0, 2.0, 1.0, 0.0 },    // groove: push
    { 0.0, 1.0, 0.18, 0.0 },   // feel: swing
    { 0.0, 1.0, 0.6, 0.0 },    // sound: tape.amt
    { 0.0, 1.0, 0.0, 0.0 },    // dirt: dirt.amt
};

double jsRoundPos (double v) noexcept { return std::floor (v + 0.5); }   // Math.round of a value >= 0

int pctOf (double v) noexcept { return static_cast<int> (jsRoundPos (v * 100.0)); }

// .ic:hover { color: color-mix(in srgb, var(--c) 55%, #2a2a2a) } (:78)
juce::Colour hoverColour (juce::Colour c) noexcept
{
    const auto mixc = [] (juce::uint8 a) { return static_cast<juce::uint8> (std::lround (0.55 * a + 0.45 * 0x2a)); };
    return juce::Colour (mixc (c.getRed()), mixc (c.getGreen()), mixc (c.getBlue()));
}

// The drawings of the six icons in a 48 x 24 box (ICONS[].svg, :1060-1073). The dashed cuts of the kit are written out as
// dashes of 2 and gaps of 3 from y2 (stroke-dasharray "2 3"), the circles are outlines.
const std::array<juce::Path, kPanelCount>& icons()
{
    static const std::array<juce::Path, kPanelCount> paths = []
    {
        std::array<juce::Path, kPanelCount> p;
        p[0] = parseSvgPath ("M1 12 C5 2 8 22 12 12 S19 5 22 12 S30 19 33 12 S41 10 47 12");

        p[1] = parseSvgPath ("M1 12 C5 4 8 20 12 12 S19 6 22 12 S30 18 33 12 S41 10 47 12");
        for (const float x : { 12.0f, 24.0f, 36.0f })
            for (float y = 2.0f; y <= 22.0f; y += 5.0f)
            {
                p[1].startNewSubPath (x, y);
                p[1].lineTo (x, y + 2.0f > 22.0f ? 22.01f : y + 2.0f);   // the last dash is cut at 22: a dot
            }

        p[2] = parseSvgPath ("M1 19 L12 15 L22 17 L33 6 L47 6");
        p[2].addEllipse (12.0f - 1.6f, 15.0f - 1.6f, 3.2f, 3.2f);
        p[2].addEllipse (33.0f - 1.6f, 6.0f - 1.6f, 3.2f, 3.2f);

        p[3] = parseSvgPath ("M2 18 L12 6 L18 18 L31 6 L36 18 L46 6");

        p[4].addEllipse (13.0f - 7.0f, 11.0f - 7.0f, 14.0f, 14.0f);
        p[4].addEllipse (35.0f - 7.0f, 11.0f - 7.0f, 14.0f, 14.0f);
        p[4].addEllipse (13.0f - 1.5f, 11.0f - 1.5f, 3.0f, 3.0f);
        p[4].addEllipse (35.0f - 1.5f, 11.0f - 1.5f, 3.0f, 3.0f);
        p[4].startNewSubPath (6.0f, 20.0f);
        p[4].lineTo (42.0f, 20.0f);

        p[5] = parseSvgPath ("M1 12 L5 3 L12 3 L15 21 L22 21 L25 3 L32 3 L35 21 L42 21 L47 12");
        return p;
    }();
    return paths;
}

// .ic.open svg { filter: drop-shadow(0 0 3px c) drop-shadow(0 0 8px c 70%) } (:82) on a 1.3 px stroke.
inline constexpr GlowRecipe kOpenRecipe { { { { 8.0f, 1.3f, 0.7f, 0.0f }, { 3.0f, 1.3f, 1.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 0.0f } } }, 2 };

// The baseline of a text in a line box of height lineH (JetBrains Mono: ascent 1.02 em, descent 0.3 em).
float baselineIn (float top, float lineH, float px) noexcept
{
    return top + (lineH - 1.32f * px) * 0.5f + 1.02f * px;
}

Param paramOf (PanelId id) noexcept
{
    switch (id)
    {
        case PanelId::source: return Param::sens;
        case PanelId::kit:    return Param::kitSize;
        case PanelId::groove: return Param::push;
        case PanelId::feel:   return Param::swing;
        case PanelId::sound:  return Param::tapeAmt;
        case PanelId::dirt:   return Param::dirtAmt;
    }
    return Param::sens;
}
} // namespace

IconRow::IconRow (UiContext& c) : UiPart (c)
{
    subs += ctx.onSnapshot.connect ([this] { repaint(); });
    subs += ctx.onUiChange.connect ([this] (UiChange what)
    {
        if (what == UiChange::panel)
            repaint();
    });
}

// ---- geometry and values -----------------------------------------------------------------------------------------

juce::Rectangle<int> IconRow::zone() const noexcept
{
    return juce::Rectangle<float> (kGridX, kGridY, kGridW, kCellH * static_cast<float> (kRows)).toNearestInt();
}

juce::Rectangle<float> IconRow::cellRect (int i) noexcept
{
    const int col = i % kCols, row = i / kCols;
    return { kGridX + static_cast<float> (col) * kBoxW, kGridY + static_cast<float> (row) * kCellH, kBoxW, kCellH };
}

int IconRow::cellAt (juce::Point<float> p) noexcept
{
    for (int i = 0; i < kPanelCount; ++i)
        if (cellRect (i).contains (p))
            return i;
    return -1;
}

const IconRow::Main& IconRow::mainOf (PanelId id) noexcept
{
    return kMain[static_cast<std::size_t> (id)];
}

const char* IconRow::iconName (PanelId id) noexcept
{
    return id == PanelId::kit ? "slice" : panelName (id);
}

juce::String IconRow::valueText (PanelId id, double v)
{
    switch (id)
    {
        case PanelId::source: return "sensitivity " + juce::String (pctOf (v)) + "%";
        case PanelId::kit:    return "kit of " + juce::String (static_cast<int> (jsRoundPos (v)));
        case PanelId::groove: return "push " + juce::String (pctOf (v)) + "%";
        case PanelId::feel:   return "swing " + juce::String (pctOf (v)) + "%";
        case PanelId::sound:  return "tape " + juce::String (pctOf (v)) + "%";
        case PanelId::dirt:   return "dirt " + juce::String (pctOf (v)) + "%";
    }
    return {};
}

double IconRow::valueOf (PanelId id, const UiSnapshot& s) noexcept
{
    switch (id)
    {
        case PanelId::source: return s.S.sens;
        case PanelId::kit:    return s.S.kitSize;
        case PanelId::groove: return s.S.push;
        case PanelId::feel:   return s.S.swing;
        case PanelId::sound:  return s.S.tape.amt;
        case PanelId::dirt:   return s.S.dirt.amt;
    }
    return 0.0;
}

double IconRow::dragValue (PanelId id, double v0, double d, bool shift) noexcept
{
    const Main& m = mainOf (id);
    double v = std::clamp (v0 + d / static_cast<double> (kDragRange) * (m.max - m.min) * (shift ? static_cast<double> (kShiftFactor) : 1.0),
                           m.min, m.max);
    if (m.step > 0.0)
        v = jsRoundPos (v / m.step) * m.step;
    return v;
}

double IconRow::shownValue (PanelId id) const noexcept
{
    if (drag_ && press_ >= 0 && kOrder[static_cast<std::size_t> (press_)] == id)
        return dragValue_;
    return valueOf (id, ctx.snap());
}

const juce::String& IconRow::tipText() const noexcept
{
    static const juce::String none;
    return tip_ != nullptr && tip_->isVisible() ? tip_->text() : none;
}

bool IconRow::hitTest (int x, int y)
{
    return zone().contains (x, y);
}

// ---- keys --------------------------------------------------------------------------------------------------------

bool IconRow::handleKey (const juce::KeyPress& key)
{
    if (key.getModifiers().isCommandDown() || key.getModifiers().isCtrlDown())
        return false;
    const int code = key.getKeyCode(), text = static_cast<int> (key.getTextCharacter());
    const int ch = code >= '1' && code <= '6' ? code : text >= '1' && text <= '6' ? text : 0;
    if (ch == 0)
        return false;
    ctx.setPanel (kOrder[static_cast<std::size_t> (ch - '1')]);   // openPanel(ICONS[+e.key - 1].id), :1614
    return true;
}

// ---- the mouse ---------------------------------------------------------------------------------------------------

void IconRow::postValue (PanelId id, double v)
{
    ctx.post (cmd::SetParam { paramOf (id), v });
}

void IconRow::showTip (int i, const juce::String& text)
{
    juce::Component* layer = ctx.tipLayer();
    if (layer == nullptr)
        return;
    if (tip_ == nullptr)
        tip_ = std::make_unique<ValueTip>();
    if (tip_->getParentComponent() != layer)
        layer->addChildComponent (*tip_);
    // #dval sits under the icon: centred on it, 2 px below its bottom (showVal, :1101-1105).
    tip_->showAt (layer->getLocalArea (this, cellRect (i).toNearestInt()), text);
}

void IconRow::hideTip()
{
    if (tip_ != nullptr)
        tip_->hide();
}

void IconRow::mouseMove (const juce::MouseEvent& e)
{
    const int i = cellAt (e.position);
    if (i != hover_)
    {
        hover_ = i;
        repaint();
    }
}

void IconRow::mouseExit (const juce::MouseEvent&)
{
    if (hover_ != -1)
    {
        hover_ = -1;
        repaint();
    }
}

void IconRow::mouseDown (const juce::MouseEvent& e)
{
    press_ = -1;
    drag_ = false;
    if (! e.mods.isLeftButtonDown())          // if (e.button) return (:1083)
        return;
    press_ = cellAt (e.position);
    pressPos_ = e.position;
    if (press_ >= 0)
        pressValue_ = valueOf (kOrder[static_cast<std::size_t> (press_)], ctx.snap());
}

void IconRow::mouseDrag (const juce::MouseEvent& e)
{
    if (press_ < 0)
        return;
    const PanelId id = kOrder[static_cast<std::size_t> (press_)];
    const double d = static_cast<double> ((e.position.x - pressPos_.x) - (e.position.y - pressPos_.y));
    if (! drag_)
    {
        if (std::abs (d) < static_cast<double> (kDragStart))
            return;
        drag_ = true;
        lastPosted_ = pressValue_;
        ctx.beginGesture();                   // before() on the first move (:1090)
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    }
    const double v = dragValue (id, pressValue_, d, e.mods.isShiftDown());
    dragValue_ = v;
    if (v != lastPosted_)
    {
        lastPosted_ = v;
        postValue (id, v);
    }
    showTip (press_, valueText (id, v));
    repaint();
}

void IconRow::mouseUp (const juce::MouseEvent&)
{
    const int i = press_;
    const bool dragged = drag_;
    press_ = -1;
    drag_ = false;
    setMouseCursor (juce::MouseCursor::NormalCursor);
    hideTip();
    if (i < 0)
        return;
    if (dragged)
        ctx.endGesture();
    else
        ctx.setPanel (kOrder[static_cast<std::size_t> (i)]);   // a tap opens the panel (:1096)
    repaint();
}

void IconRow::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int i = cellAt (e.position);
    if (i < 0 || ! e.mods.isLeftButtonDown())
        return;
    const PanelId id = kOrder[static_cast<std::size_t> (i)];
    postValue (id, mainOf (id).def);          // its own undo step (before(), :1100)
    ctx.say (juce::String (iconName (id)) + ": back to default");
}

// ---- painting ----------------------------------------------------------------------------------------------------

void IconRow::paint (juce::Graphics& g)
{
    const auto& drawings = icons();
    for (int i = 0; i < kPanelCount; ++i)
    {
        const PanelId id = kOrder[static_cast<std::size_t> (i)];
        const bool open = ctx.ui().panel == id, hover = hover_ == i;
        const juce::Colour c = panelColour (id);
        const juce::Colour ink = open ? c : hover ? hoverColour (c) : juce::Colour (0xff4a4a4a);
        const auto cell = cellRect (i);

        // .ic: a column centred in 68 px: the drawing (24), 9 px, the name (10): 43 px, the top at 12.5
        const float top = cell.getY() + (kCellH - 43.0f) * 0.5f;
        {
            const juce::Graphics::ScopedSaveState state (g);
            g.addTransform (juce::AffineTransform::translation (cell.getCentreX() - 24.0f, top));
            if (open)
                glow_.draw (g, drawings[static_cast<std::size_t> (i)], c, kOpenRecipe, static_cast<std::uint64_t> (i + 1));
            else
            {
                g.setColour (ink);
                g.strokePath (drawings[static_cast<std::size_t> (i)],
                              juce::PathStrokeType (1.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
        }

        g.setFont (mono (10.0f).withExtraKerningFactor (0.08f));
        g.setColour (open ? grey::t1 : hover ? grey::t2 : grey::t3);
        g.drawSingleLineText (iconName (id), juce::roundToInt (cell.getCentreX()),
                              juce::roundToInt (baselineIn (top + 24.0f + 9.0f, 10.0f, 10.0f)), juce::Justification::horizontallyCentred);

        // .lv: the level of the main value, a line of 1 px with a glow
        const Main& m = mainOf (id);
        const double v = shownValue (id);
        const float w = static_cast<float> (static_cast<double> (kLevelW) * (v - m.min) / (m.max - m.min));
        if (w > 0.0f)
        {
            const juce::Rectangle<float> bar (cell.getX() + kLevelX, cell.getBottom() - 4.0f - 1.0f, w, 1.0f);
            paintBarGlow (g, bar, c.withAlpha (0.8f));
            g.setColour (c.withAlpha (0.8f));
            g.fillRect (bar);
        }
    }
}

} // namespace tt::plugin::ui
