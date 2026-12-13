#include "plugin/ui/ExportPopover.h"

#include <algorithm>
#include <cmath>

#include "plugin/ui/Logo.h"
#include "plugin/ui/MotionPrefs.h"
#include "plugin/ui/Theme.h"

namespace tt::plugin::ui
{

namespace
{
constexpr int kBoxW = 478, kBoxH = 92;                       // #xpop: padding 6 + 4 tiles + 3 gaps + padding 6; the hint line below
constexpr int kBoxX = 20, kBoxY = 40;
constexpr int kPad = ExportPopover::kPad, kTileH = ExportPopover::kTileH;
constexpr int kHintY = kPad + kTileH + 7;                   // .xh margin-top 7 (:137)
constexpr int kHintX = kPad + 2, kHintW = 462, kHintH = 13;  // margin 2px, width 462, line-height 13
constexpr float kIconX = 9.0f, kIconY = 6.0f;                // padding 0 9px; the content (18 + 4 + 12) centred in 46
constexpr float kTitleX = 9.0f + 22.0f + 8.0f;               // grid column 22px, gap 8
constexpr float kSubY = kIconY + 18.0f + 4.0f;
constexpr float kSubW = 112.0f - 18.0f;

juce::String plural (int n, const char* word)
{
    return juce::String (n) + " " + word + (n == 1 ? "" : "s");
}

juce::Colour mixBlack (juce::Colour c, float k) noexcept   // color-mix(in srgb, c k%, #000)
{
    return juce::Colour (static_cast<juce::uint8> (std::round (c.getRed() * k)), static_cast<juce::uint8> (std::round (c.getGreen() * k)),
                         static_cast<juce::uint8> (std::round (c.getBlue() * k)));
}
} // namespace

ExportPopover::ExportPopover (UiContext& c) : UiPart (c), service_ (c.engine)
{
    ctx.animator.addOnFrame (this);
    subs += ctx.onSnapshot.connect ([this] { repaint(); });
}

ExportPopover::~ExportPopover()
{
    juce::Desktop::getInstance().removeGlobalMouseListener (&outside_);
    ctx.animator.want (this, false);
    ctx.animator.removeOnFrame (this);
}

// ---- geometry -------------------------------------------------------------------------------------------------------------

juce::Rectangle<int> ExportPopover::zone() const noexcept
{
    return { kBoxX, kBoxY, kBoxW, kBoxH };
}

juce::Rectangle<int> ExportPopover::tileRect (int i) const noexcept
{
    return { kBoxX + kPad + i * (kTileW + kGap), kBoxY + kPad, kTileW, kTileH };
}

int ExportPopover::tileAt (int x, int y) const noexcept
{
    for (int i = 0; i < kTiles; ++i)
        if (tileRect (i).contains (x, y))
            return i;
    return -1;
}

bool ExportPopover::hitTest (int x, int y)
{
    return zone().contains (x, y);
}

// ---- the four tiles -------------------------------------------------------------------------------------------------------

const char* ExportPopover::tileId (int i) noexcept
{
    static const char* ids[] = { "wav", "stems", "kit", "midi" };
    return ids[std::clamp (i, 0, kTiles - 1)];
}

juce::Colour ExportPopover::tileColour (int i) noexcept
{
    static const juce::Colour cols[] = { juce::Colour (0xffff0000), juce::Colour (0xffffe600), juce::Colour (0xffff9000), juce::Colour (0xff00e1ff) };   // :1009-1018
    return cols[std::clamp (i, 0, kTiles - 1)];
}

const char* ExportPopover::tileTip (int i) noexcept
{
    static const char* tips[] = {
        "the whole beat as you hear it, with the room and the dirt",
        "a .wav per lane that plays: its hits at their times, silence between",
        "every hit of the kit as its own .wav, named with its pad and note (C1 and up), plus the .mid that plays them",
        "one note per hit on its kit pad, C1 and up, velocity = loudness, the tempo inside" };
    return tips[std::clamp (i, 0, kTiles - 1)];
}

ExportKind ExportPopover::tileKind (int i) noexcept
{
    static const ExportKind kinds[] = { ExportKind::wav, ExportKind::stems, ExportKind::kit, ExportKind::midi };
    return kinds[std::clamp (i, 0, kTiles - 1)];
}

const char* ExportPopover::defaultHint() noexcept
{
    return "drag into the daw or click to save";
}

const char* ExportPopover::noSourceHint() noexcept
{
    return "drop a sound first";
}

bool ExportPopover::tileEnabled() const noexcept
{
    return plan() != nullptr;
}

juce::String ExportPopover::tileSub (int i) const
{
    const auto* p = plan();
    if (p == nullptr)
        return {};
    switch (i)
    {
        case 0: return juce::String::fromUTF8 (p->tiles[0].sub.c_str());   // "4 bars . 6.81 s"
        case 1: return plural (static_cast<int> (p->stems.size()), "lane");   // no " . zip": the plugin drags loose files
        case 2: return juce::String::fromUTF8 (p->tiles[2].sub.c_str());   // "8 hits + mid"
        default: return juce::String::fromUTF8 (p->tiles[3].sub.c_str());  // "102 notes"
    }
}

juce::String ExportPopover::tileFile (int i) const
{
    const auto* p = plan();
    if (p == nullptr)
        return {};
    switch (i)
    {
        case 0: return juce::String::fromUTF8 (p->beatName.c_str());
        case 1: return juce::String::fromUTF8 (p->stemsZipName.c_str());
        case 2: return juce::String::fromUTF8 (p->kitZipName.c_str());
        default: return juce::String::fromUTF8 (p->midiName.c_str());
    }
}

juce::String ExportPopover::hintText() const
{
    if (! tileEnabled())
        return noSourceHint();
    if (hover_ >= 0)
        return tileFile (hover_);
    return defaultHint();
}

juce::String ExportPopover::getTooltip()
{
    const int i = tileAt (getMouseXYRelative().x, getMouseXYRelative().y);
    return i >= 0 ? juce::String (tileTip (i)) : juce::String();
}

// ---- keys and the mouse ---------------------------------------------------------------------------------------------------

bool ExportPopover::handleKey (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey)
    {
        const bool was = ctx.ui().exportOpen;
        ctx.setExportOpen (false);   // :1620; the others close what is theirs on the same press
        return was;
    }
    return false;   // O is TopBar's (openX() toggles, :1045)
}

void ExportPopover::pressOutside (juce::Component* where)
{
    if (! ctx.ui().exportOpen || where == nullptr)
        return;
    if (where == this || dynamic_cast<Logo*> (where) != nullptr)
        return;   // `!$('xpop').contains(e.target) && e.target !== $('logo')` (:1052)
    ctx.setExportOpen (false);
}

void ExportPopover::visibilityChanged()
{
    auto& desktop = juce::Desktop::getInstance();
    if (isVisible())
    {
        desktop.addGlobalMouseListener (&outside_);
        if (! motionReduced())
        {
            fading_ = true;
            fadeStart_ = ctx.animator.nowMs();
            alpha_ = 0.0f;
            dy_ = -4.0f;
            ctx.animator.want (this, true);
        }
    }
    else
    {
        desktop.removeGlobalMouseListener (&outside_);
        fading_ = false;
        alpha_ = 1.0f;
        dy_ = 0.0f;
        ctx.animator.want (this, false);
        hover_ = pressed_ = dragging_ = -1;
    }
}

void ExportPopover::onFrame (double now)
{
    if (! fading_)
    {
        ctx.animator.want (this, false);
        return;
    }
    const float t = static_cast<float> (std::clamp ((now - fadeStart_) / kFadeMs, 0.0, 1.0));
    const float e = easeOut (t);   // ease-out (:1048)
    alpha_ = e;
    dy_ = -4.0f * (1.0f - e);
    if (t >= 1.0f)
    {
        fading_ = false;
        alpha_ = 1.0f;
        dy_ = 0.0f;
        ctx.animator.want (this, false);
    }
    repaint (zone().expanded (8));
}

void ExportPopover::hover (int tile)
{
    if (tile == hover_)
        return;
    hover_ = tile;
    setMouseCursor (tile >= 0 && tileEnabled() ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);   // cursor: grab
    repaint (zone().expanded (2));
}

void ExportPopover::mouseMove (const juce::MouseEvent& e)
{
    hover (tileAt (e.x, e.y));
}

void ExportPopover::mouseExit (const juce::MouseEvent&)
{
    hover (-1);
}

void ExportPopover::mouseDown (const juce::MouseEvent& e)
{
    pressed_ = tileEnabled() && ! e.mods.isPopupMenu() ? tileAt (e.x, e.y) : -1;
}

void ExportPopover::mouseDrag (const juce::MouseEvent& e)
{
    if (pressed_ < 0 || dragging_ >= 0 || e.getDistanceFromDragStart() <= kDragPx)
        return;
    const int tile = pressed_;
    pressed_ = -1;   // one drag per press
    startDrag (tile);
}

void ExportPopover::mouseUp (const juce::MouseEvent& e)
{
    const int tile = pressed_;
    pressed_ = -1;
    if (tile < 0 || ! e.mouseWasClicked() || tileAt (e.x, e.y) != tile)
        return;
    clickTile (tile);   // b.onclick = () => xSave(it.make) (:1042)
}

// ---- drag and click -------------------------------------------------------------------------------------------------------

bool ExportPopover::startDrag (int tile)
{
    if (tile < 0 || tile >= kTiles || ! tileEnabled())
        return false;
    const auto r = service_.prepareForDrag (tileKind (tile));   // the files are made when the drag starts (:1033)
    if (! r.ok())
    {
        ctx.say (r.error.isNotEmpty() ? r.error : juce::String ("nothing to drag"));
        return false;
    }
    juce::StringArray paths;
    for (const auto& f : r.files)
        paths.add (f.getFullPathName());
    dragging_ = tile;
    repaint (zone().expanded (2));
    juce::Component::SafePointer<ExportPopover> self (this);
    const bool started = ExportService::dragOut (paths, this, [self]
    {
        if (self != nullptr)
        {
            self->dragging_ = -1;   // dragend (:1040)
            self->repaint (self->zone().expanded (2));
        }
    });
    if (! started)
    {
        dragging_ = -1;
        repaint (zone().expanded (2));
        ctx.say ("could not start the drag");
        return false;
    }
    ctx.say ("dragging " + (r.files.size() == 1 ? r.files.getFirst().getFileName() : juce::String (r.files.size()) + " files"));
    return true;
}

bool ExportPopover::saveTile (int tile, const juce::File& target)
{
    if (tile < 0 || tile >= kTiles || ! tileEnabled())
        return false;
    juce::String error;
    const auto f = service_.singleFile (tileKind (tile));
    if (! f)
    {
        ctx.say ("nothing to save");
        return false;
    }
    if (! ExportService::write (*f, target, error))
    {
        ctx.say (error);
        return false;
    }
    const auto* p = plan();
    int n = 0;   // the files inside a zip (:1005)
    if (p != nullptr && tile == 1)
        n = static_cast<int> (p->stems.size());
    if (p != nullptr && tile == 2)
        n = static_cast<int> (p->kit.size());
    ctx.say ("saved " + target.getFileName() + (n > 0 ? " (" + juce::String (n) + " files)" : juce::String()));   // :1006
    return true;
}

void ExportPopover::clickTile (int tile)
{
    if (tile < 0 || tile >= kTiles || ! tileEnabled())
        return;
    const auto name = tileFile (tile);
    const auto start = juce::File::getSpecialLocation (juce::File::userDesktopDirectory).getChildFile (name);
    const auto ext = "*" + name.fromLastOccurrenceOf (".", true, false);
    chooser_ = std::make_unique<juce::FileChooser> ("save " + name, start, ext);
    juce::Component::SafePointer<ExportPopover> self (this);
    chooser_->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                               | juce::FileBrowserComponent::warnAboutOverwriting,
                           [self, tile] (const juce::FileChooser& fc)
                           {
                               const auto result = fc.getResult();
                               if (self == nullptr || result == juce::File())
                                   return;   // cancelled
                               self->saveTile (tile, result);
                           });
}

// ---- paint ----------------------------------------------------------------------------------------------------------------

void ExportPopover::paintIcon (juce::Graphics& g, int i, juce::Rectangle<float> box, juce::Colour c) const
{
    // The viewBox 22x18 of the page's svg at 22x18 px (stroke 1.2, round caps and joins); the paths are those of XI (:1009-1018).
    juce::Path p;
    const auto pt = [&box] (float x, float y) { return juce::Point<float> (box.getX() + x, box.getY() + y); };
    const auto line = [&] (float x0, float y0, float x1, float y1) { p.startNewSubPath (pt (x0, y0)); p.lineTo (pt (x1, y1)); };
    switch (i)
    {
        case 0:
        {
            static constexpr float wave[][2] = { { 4, 9 }, { 6, 3 }, { 9, 15 }, { 12, 5 }, { 14, 12 }, { 16, 9 }, { 21, 9 } };
            p.startNewSubPath (pt (1, 9));
            for (const auto& q : wave)
                p.lineTo (pt (q[0], q[1]));
            break;
        }
        case 1:
            line (2, 4, 20, 4);
            line (2, 9, 14, 9);
            line (2, 14, 17, 14);
            break;
        case 2:
            p.addRectangle (pt (3, 1).x, pt (3, 1).y, 7.0f, 7.0f);
            p.addRectangle (pt (12, 1).x, pt (12, 1).y, 7.0f, 7.0f);
            p.addRectangle (pt (3, 10).x, pt (3, 10).y, 7.0f, 7.0f);
            p.addRectangle (pt (12, 10).x, pt (12, 10).y, 7.0f, 7.0f);
            break;
        default:
            line (2, 3, 8, 3);
            line (6, 7, 13, 7);
            line (11, 11, 15, 11);
            line (14, 15, 20, 15);
            break;
    }
    g.setColour (c);
    g.strokePath (p, juce::PathStrokeType (1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void ExportPopover::paintTile (juce::Graphics& g, int i) const
{
    const auto r = tileRect (i);
    const bool on = tileEnabled();
    const auto k = tileColour (i);
    const bool isHover = on && hover_ == i;

    if (! on)
        g.beginTransparencyLayer (0.35f);   // .xi:disabled { opacity: .35 }

    if (on && dragging_ == i)
    {
        g.setColour (mixBlack (k, 0.14f));   // .xi.drag: color-mix(var(--k) 14%, #000)
        g.fillRect (r);
    }
    g.setColour (isHover ? mixBlack (k, 0.55f) : juce::Colour (0xff1a1a1a));   // outline: 1px solid #1a1a1a; hover 55% of --k
    g.drawRect (r.expanded (1), 1);

    const auto rf = r.toFloat();
    paintIcon (g, i, { rf.getX() + kIconX, rf.getY() + kIconY, 22.0f, 18.0f }, k);

    g.setFont (mono (12.0f).withExtraKerningFactor (0.02f));
    g.setColour (grey::t1);
    g.drawText (tileId (i), juce::Rectangle<float> (rf.getX() + kTitleX, rf.getY() + kIconY, 60.0f, 18.0f), juce::Justification::centredLeft, false);

    const auto sub = tileSub (i);
    if (sub.isNotEmpty())
    {
        g.setFont (mono (9.5f));
        g.setColour (isHover ? grey::t2 : grey::t3);
        g.drawText (sub, juce::Rectangle<float> (rf.getX() + kIconX, rf.getY() + kSubY, kSubW, 12.0f), juce::Justification::centredLeft, true);
    }

    if (! on)
        g.endTransparencyLayer();
}

void ExportPopover::paint (juce::Graphics& g)
{
    const bool layer = alpha_ < 0.999f;
    if (layer)
        g.beginTransparencyLayer (alpha_);
    {
        const juce::Graphics::ScopedSaveState state (g);
        if (dy_ != 0.0f)
            g.addTransform (juce::AffineTransform::translation (0.0f, dy_));

        const auto box = zone();
        g.setColour (grey::line);   // outline: 1px solid var(--line)
        g.drawRect (box.expanded (1), 1);
        g.setColour (grey::bg);
        g.fillRect (box);

        for (int i = 0; i < kTiles; ++i)
            paintTile (g, i);

        g.setFont (mono (9.5f));
        g.setColour (grey::t3);
        g.drawText (hintText(), juce::Rectangle<int> (box.getX() + kHintX, box.getY() + kHintY, kHintW, kHintH),
                    juce::Justification::topLeft, true);
    }
    if (layer)
        g.endTransparencyLayer();
}

} // namespace tt::plugin::ui
