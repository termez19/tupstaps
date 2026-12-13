#include "plugin/ui/PanelGroove.h"

#include <cmath>

#include "core/styles.h"
#include "core/tables.h"
#include "plugin/ui/LaneGlyphs.h"

namespace tt::plugin::ui
{

namespace
{
juce::String utf8 (std::string_view s)
{
    return juce::String::fromUTF8 (s.data(), static_cast<int> (s.size()));
}

juce::String pct (double v)   // index.html:1148
{
    return juce::String (static_cast<int> (std::floor (v * 100.0 + 0.5))) + "%";
}

SliderRow::Spec spec (const juce::String& label, double mn, double mx, double def, juce::Colour c)
{
    SliderRow::Spec s;
    s.label = label;
    s.min = mn;
    s.max = mx;
    s.def = def;
    s.colour = c;
    s.format = pct;
    return s;
}

// The green of the groove ('#7dff00'). A function, not a global copy of accent::main: in the LTO build of the plugin the
// copy could run before accent::main was set and stay transparent, so the lit genre and style chips were invisible.
juce::Colour grooveColour() { return accent::main; }
constexpr int kLanesN = 5;

// "130-150", or one number when the range is a point (the source itself). The page's bpmOf.
juce::String bpmText (const std::array<double, 2>& bpm)
{
    const auto one = [] (double v) { return std::floor (v) == v ? juce::String (static_cast<int> (v)) : juce::String (v); };
    return bpm[0] == bpm[1] ? one (bpm[0]) : one (bpm[0]) + "-" + one (bpm[1]);
}
} // namespace

// ---- the row of the shapes ---------------------------------------------------------------------------------------

const std::vector<juce::String>& PanelGroove::ShapeRow::shapes()
{
    static const std::vector<juce::String> names { "flat", "rise", "fall", "arc", "break", "steps" };
    return names;
}

PanelGroove::ShapeRow::ShapeRow (CurveId id, juce::Colour colour) : id_ (id), colour_ (colour)
{
    setSize (384, kHeight);
}

std::vector<juce::Rectangle<float>> PanelGroove::ShapeRow::buttonRects()
{
    std::vector<juce::Rectangle<float>> out;
    float x = kNameColW;
    for (const auto& n : shapes())
    {
        const float w = monoWidth (n.length(), kShapePx);
        out.emplace_back (x, 0.0f, w, static_cast<float> (kHeight - 1));
        x += w + kGap;
    }
    return out;
}

int PanelGroove::ShapeRow::shapeAt (juce::Point<float> p) const
{
    const auto rects = buttonRects();
    for (std::size_t i = 0; i < rects.size(); ++i)
        if (rects[i].contains (p))
            return static_cast<int> (i);
    return -1;
}

void PanelGroove::ShapeRow::paint (juce::Graphics& g)
{
    const float h = static_cast<float> (kHeight - 1);
    g.setColour (juce::Colour (0xff141414));
    g.fillRect (0.0f, h, static_cast<float> (getWidth()), 1.0f);

    g.setFont (mono (kNamePx));
    g.setColour (colour_);
    g.drawText (curveName (id_), juce::Rectangle<float> (0.0f, 0.0f, kNameColW, h), juce::Justification::centredLeft, false);

    g.setFont (mono (kShapePx));
    const auto rects = buttonRects();
    for (std::size_t i = 0; i < rects.size(); ++i)
    {
        g.setColour (static_cast<int> (i) == hover_ ? grey::t1 : grey::t3);
        g.drawText (shapes()[i], rects[i].withWidth (rects[i].getWidth() + 2.0f), juce::Justification::centredLeft, false);
    }
}

void PanelGroove::ShapeRow::mouseMove (const juce::MouseEvent& e)
{
    const int i = shapeAt (e.position);
    setMouseCursor (i >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    if (i != hover_)
    {
        hover_ = i;
        repaint();
    }
}

void PanelGroove::ShapeRow::mouseExit (const juce::MouseEvent&)
{
    if (hover_ != -1)
    {
        hover_ = -1;
        repaint();
    }
}

void PanelGroove::ShapeRow::mouseUp (const juce::MouseEvent& e)
{
    if (! e.mouseWasClicked() || e.mods.isPopupMenu())
        return;
    const int i = shapeAt (e.position);
    if (i >= 0 && onPick)
        onPick (shapes()[static_cast<std::size_t> (i)]);
}

// ---- the flat button -----------------------------------------------------------------------------------------------

PanelGroove::TextLink::TextLink (juce::String text) : text_ (std::move (text))
{
    setSize (preferredWidth(), ChipRow::kHeight);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

int PanelGroove::TextLink::preferredWidth() const
{
    return static_cast<int> (std::ceil (monoWidth (text_.length(), ChipRow::kFontPx)));
}

void PanelGroove::TextLink::paint (juce::Graphics& g)
{
    g.setFont (mono (ChipRow::kFontPx));
    g.setColour (hover_ ? grey::t1 : grey::t2);
    g.drawText (text_, getLocalBounds().toFloat().withWidth (static_cast<float> (getWidth()) + 2.0f), juce::Justification::centredLeft, false);
}

void PanelGroove::TextLink::mouseEnter (const juce::MouseEvent&)
{
    hover_ = true;
    repaint();
}

void PanelGroove::TextLink::mouseExit (const juce::MouseEvent&)
{
    hover_ = false;
    repaint();
}

void PanelGroove::TextLink::mouseUp (const juce::MouseEvent& e)
{
    if (e.mouseWasClicked() && ! e.mods.isPopupMenu() && onClick)
        onClick();
}

// ---- the panel -----------------------------------------------------------------------------------------------------

juce::String PanelGroove::genreOf (const UiSnapshot& s)
{
    if (s.S.style == tt::kSource)
        return "free";   // the source itself is of the genre free (and so is the loose style it falls back to)
    for (const auto& st : tt::styles())
        if (st.name == s.S.style)
            return utf8 (st.genre);
    return "free";   // styleInfo gives loose for a name that is not a style
}

juce::String PanelGroove::hatAfter (const juce::String& hat, int d)
{
    std::vector<juce::String> hn { "free" };
    for (const auto& h : tt::hats())
        hn.push_back (utf8 (h.name));
    int at = -1;
    for (std::size_t i = 0; i < hn.size(); ++i)
        if (hn[i] == hat)
            at = static_cast<int> (i);
    const int n = static_cast<int> (hn.size());
    const int next = (at + d + n) % n;
    return next >= 0 ? hn[static_cast<std::size_t> (next)] : juce::String ("free");
}

PanelGroove::PanelGroove (UiContext& c)
    : UiPart (c),
      style_ ("style", grooveColour()),
      freeSteps_ ("free steps"),
      rolls_ (spec ("rolls", 0.0, 1.0, 0.5, laneColour (2)))   // def 0.5 (:1233), the hue of percs
{
    std::vector<ChipRow::Chip> genres;
    for (const auto& g : tt::genres())
        genres.push_back ({ utf8 (g), utf8 (g) });
    genre_ = std::make_unique<ChipRow> ("genre", std::move (genres), grooveColour());
    genre_->onClick = [this] (const juce::String& id) { ctx.post (cmd::SetGenre { id.toStdString() }); };
    addAndMakeVisible (*genre_);

    style_.onClick = [this] { setStylesOpen (! stylesOpen()); };
    addAndMakeVisible (style_);

    styleList_.onTake = [this] (const juce::String& id)
    {
        setStylesOpen (false);
        if (id != utf8 (ctx.snap().S.style))   // the page does nothing for the style that is already on
            ctx.post (cmd::SetStyle { id.toStdString() });
    };
    addChildComponent (styleList_);   // hidden; over the rows below once opened

    freeSteps_.onClick = [this]
    {
        ctx.post (cmd::FreeSteps {});
        ctx.say ("all steps free");
    };
    addAndMakeVisible (freeSteps_);

    rolls_.onBegin = [this] { ctx.beginGesture(); };
    rolls_.onChange = [this] (double v) { ctx.post (cmd::SetParam { Param::rolls, v }); };
    rolls_.onEnd = [this] { ctx.endGesture(); };
    addAndMakeVisible (rolls_);

    for (const auto id : { CurveId::density, CurveId::offbeat, CurveId::repeat })
    {
        auto row = std::make_unique<ShapeRow> (id, curveColour (id));
        row->onPick = [this, id] (const juce::String& shape)
        {
            ctx.post (cmd::CurveShape { id, shape.toStdString() });
            ctx.setCurve (id);   // selectCurve (:1237)
            ctx.say (juce::String (curveName (id)) + ": " + shape);
        };
        addAndMakeVisible (*row);
        shapeRows_.push_back (std::move (row));
    }

    for (int l = 0; l < kLanesN; ++l)
    {
        const auto name = tt::kLaneNameViews[static_cast<std::size_t> (l)];
        auto row = std::make_unique<SliderRow> (spec (utf8 (name) + " busy", 0.0, 2.0, 1.0, laneColour (l)));
        row->onBegin = [this] { ctx.beginGesture(); };
        row->onChange = [this, l] (double v) { ctx.post (cmd::SetLaneParam { l, LaneParam::busy, v }); };
        row->onEnd = [this] { ctx.endGesture(); };
        addAndMakeVisible (*row);
        busy_.push_back (std::move (row));
    }

    subs += ctx.onSnapshot.connect ([this] { onSnapshotChanged(); });
    onSnapshotChanged();
}

void PanelGroove::buildStyleList (const juce::String& genre, bool hasRhythm)
{
    const Rhythm* rhythm = ctx.snap().rhythm.has_value() ? &*ctx.snap().rhythm : nullptr;
    std::vector<StyleList::Item> items;
    for (const auto& st : tt::styles())
        if (utf8 (st.genre) == genre)
            items.push_back ({ utf8 (st.name), bpmText (st.bpm), false });
    if (genre == "free")
        items.push_back ({ utf8 (tt::kSource), bpmText (tt::styleInfo (tt::kSource, rhythm).bpm), ! hasRhythm });
    style_.setCount (static_cast<int> (items.size()));
    styleList_.setItems (std::move (items));   // the source itself needs the rhythm of the source (srcRhythm, :1226)
    styleGenre_ = genre;
    styleRhythm_ = hasRhythm;
    layoutAll();
}

void PanelGroove::buildHatChips (const juce::String& hat)
{
    hats_ = std::make_unique<ChipRow> ("hats", std::vector<ChipRow::Chip> { { "prev", "<" }, { "cur", hat }, { "next", ">" } }, laneColour (2));
    hats_->setOn ("cur", true);
    hats_->onClick = [this] (const juce::String& id)
    {
        const int d = id == "prev" ? -1 : 1;
        const juce::String next = hatAfter (utf8 (ctx.snap().S.hat), d);
        ctx.post (cmd::HatStep { d });
        ctx.say ("hats: " + next);
    };
    addAndMakeVisible (*hats_);
    hatShown_ = hat;
    layoutAll();
}

void PanelGroove::layoutAll()
{
    constexpr int w = 384;
    int y = 0;
    genre_->setBounds (0, y, w, ChipRow::kHeight);
    y += ChipRow::kHeight;
    style_.setBounds (0, y, w, ChipRow::kHeight);
    // the list: left at 8ch, top 2 px above the bottom of the row (#spop, left 8ch, top 22px); the outline is 1 px outside the box
    styleList_.setTopLeftPosition (static_cast<int> (monoWidth (static_cast<int> (ChipRow::kLabelCh), ChipRow::kFontPx)), y + ChipRow::kHeight - 2 - 1);
    y += ChipRow::kHeight;
    const int linkW = freeSteps_.preferredWidth();
    if (hats_ != nullptr)
        hats_->setBounds (0, y, w - linkW - 8, ChipRow::kHeight);
    freeSteps_.setBounds (w - linkW, y, linkW, ChipRow::kHeight);   // margin-left: auto
    y += ChipRow::kHeight;
    rolls_.setBounds (0, y, w, SliderRow::kHeight);
    y += SliderRow::kHeight;
    for (auto& r : shapeRows_)
    {
        r->setBounds (0, y, w, ShapeRow::kHeight);
        y += ShapeRow::kHeight;
    }
    for (auto& r : busy_)
    {
        r->setBounds (0, y, w, SliderRow::kHeight);
        y += SliderRow::kHeight;
    }
}

void PanelGroove::onSnapshotChanged()
{
    const UiSnapshot& s = ctx.snap();
    const juce::String genre = genreOf (s);
    const bool hasRhythm = s.rhythm.has_value();
    genre_->setOnly (genre);
    if (genre != styleGenre_ || hasRhythm != styleRhythm_ || styleList_.count() == 0)
        buildStyleList (genre, hasRhythm);
    style_.setCurrent (utf8 (s.S.style));
    styleList_.setCurrent (utf8 (s.S.style));

    const juce::String hat = utf8 (s.S.hat);
    if (hats_ == nullptr || hat != hatShown_)
        buildHatChips (hat);

    if (! ctx.inGesture())
    {
        rolls_.setValue (s.S.rolls);
        for (int l = 0; l < kLanesN; ++l)
            busy_[static_cast<std::size_t> (l)]->setValue (s.S.lanes[static_cast<std::size_t> (l)].busy);
    }
    repaint();
}

PanelGroove::~PanelGroove()
{
    juce::Desktop::getInstance().removeGlobalMouseListener (&outside_);
}

void PanelGroove::setStylesOpen (bool open)
{
    if (open == stylesOpen())
        return;
    styleList_.setVisible (open);
    if (open)
    {
        styleList_.toFront (false);
        juce::Desktop::getInstance().addGlobalMouseListener (&outside_);
    }
    else
        juce::Desktop::getInstance().removeGlobalMouseListener (&outside_);
}

void PanelGroove::pressOutside (juce::Component* where)
{
    if (! stylesOpen() || where == nullptr)
        return;
    if (where == &style_ || where == &styleList_)
        return;   // the row toggles by itself, the list takes the click itself
    setStylesOpen (false);
}

void PanelGroove::visibilityChanged()
{
    if (! isVisible())
        setStylesOpen (false);
}

bool PanelGroove::handleKey (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey)
    {
        const bool was = stylesOpen();
        setStylesOpen (false);
        return was;   // the rest of Esc (help, export, a stroke) is for the others
    }
    return false;
}

juce::Rectangle<int> PanelGroove::zone() const noexcept
{
    return getLocalBounds();
}

bool PanelGroove::hitTest (int x, int y)
{
    return zone().contains (x, y);
}

void PanelGroove::paint (juce::Graphics&) {}

} // namespace tt::plugin::ui
