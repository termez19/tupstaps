#include "plugin/ui/TopBar.h"

#include <algorithm>
#include <cmath>
#include <string_view>

#include "plugin/ui/LaneGlyphs.h"
#include "plugin/ui/MotionPrefs.h"
#include "plugin/ui/Theme.h"

namespace tt::plugin::ui
{

namespace
{
constexpr int kBarH = 44;                 // #top
constexpr int kBtnY = (kBarH - TextBtn::kHeight) / 2;
constexpr int kBtnGap = 6;                // #top .r gap
constexpr int kSubPadLeft = 4, kSubBorder = 1, kSubMarginRight = 10;   // .dsub
constexpr float kTakePx = 12.0f, kMetaPx = 11.0f, kMsgPx = 11.0f;
constexpr float kTakeSpacing = 0.02f;     // #take letter-spacing .02em
constexpr double kPendingMaxMs = 3000.0;  // a dice line is not said for a snapshot that came much later
constexpr std::string_view kSyncText = "sync";
constexpr int kSpotPad = 3;               // the tempo and the switch take the mouse a little around their text
constexpr const char* kTipBpm = "tempo: drag up or down (Shift: fine), double-click to type";
constexpr const char* kTipBpmHost = "the tempo of the host: sync is on";
constexpr const char* kTipSyncOn = "sync on: the host leads the tempo and play. click for own tempo and play button";
constexpr const char* kTipSyncOff = "sync off: own tempo and play button. click to follow the host";

constexpr const char* kTips[TopBar::kBtnCount] = {
    "dice: a whole new beat from the same sound: kit, groove and sound (D)",
    "kit dice: other hits, same rhythm (K)",
    "groove dice: another style and rhythm, same hits (G)",
    "sound dice: pitch, decay, tone and space per lane (S)",
    "nudge: change about one step in eight (N)",
    "undo (Cmd-Z)",
    "redo (Shift-Cmd-Z)",
    "play / stop (space)",
    "help",
};

constexpr const char* kTexts[TopBar::kBtnCount] = { "dice", "kit", "groove", "sound", "nudge", "", "", "", "" };

// The icons of the page (the svg of each button, viewBox 22 x 18, :188-195).
juce::Path diceIconPath()
{
    juce::Path p;
    p.addRoundedRectangle (3.0f, 1.0f, 16.0f, 16.0f, 3.0f);
    for (const auto& c : { juce::Point<float> { 7.5f, 5.5f }, { 14.5f, 12.5f }, { 11.0f, 9.0f } })
        p.addEllipse (c.x - 0.9f, c.y - 0.9f, 1.8f, 1.8f);
    return p;
}

juce::Path iconFor (TopBar::Btn b)
{
    switch (b)
    {
        case TopBar::Btn::dice:  return diceIconPath();
        case TopBar::Btn::nudge: return parseSvgPath ("M2 12 C6 4 9 4 11 9 S16 14 20 6 M17 6 L20 6 L20 9");
        case TopBar::Btn::undo:  return parseSvgPath ("M8 4 L3 9 L8 14 M3 9 L14 9 C17 9 19 11 19 14");
        case TopBar::Btn::redo:  return parseSvgPath ("M14 4 L19 9 L14 14 M19 9 L8 9 C5 9 3 11 3 14");
        case TopBar::Btn::play:
        {
            juce::Path p;
            p.startNewSubPath (6.0f, 2.0f);
            p.lineTo (18.0f, 9.0f);
            p.lineTo (6.0f, 16.0f);
            p.closeSubPath();
            return p;
        }
        case TopBar::Btn::help:
        {
            auto p = parseSvgPath ("M7.5 6 C7.5 3 14.5 3 14.5 6.5 C14.5 9 11 9 11 12");
            p.addEllipse (11.0f - 0.6f, 15.5f - 0.6f, 1.2f, 1.2f);
            return p;
        }
        case TopBar::Btn::kit:
        case TopBar::Btn::groove:
        case TopBar::Btn::sound: return {};
    }
    return {};
}

int lowerCode (const juce::KeyPress& k) noexcept
{
    return static_cast<int> (juce::CharacterFunctions::toLowerCase (static_cast<juce::juce_wchar> (k.getKeyCode())));
}
} // namespace

TopBar::TopBar (UiContext& c) : UiPart (c)
{
    for (int i = 0; i < kBtnCount; ++i)
    {
        const auto b = static_cast<Btn> (i);
        auto t = std::make_unique<TextBtn> (kTexts[i], b == Btn::play ? accent::play : accent::main);
        t->setCompact (b == Btn::kit || b == Btn::groove || b == Btn::sound);
        const auto icon = iconFor (b);
        if (! icon.isEmpty())
            t->setIcon (icon);
        t->setSize (t->preferredWidth(), TextBtn::kHeight);
        t->setInterceptsMouseClicks (false, false);   // the bar takes the mouse (the tips)
        addAndMakeVisible (*t);
        buttons_[static_cast<std::size_t> (i)] = std::move (t);
    }
    diceIcon_ = diceIconPath();
    setMouseCursor (juce::MouseCursor::NormalCursor);

    ctx.animator.addOnFrame (this);
    subs += ctx.onSnapshot.connect ([this]
    {
        refreshButtons();
        if (pending_ != Pending::none)
        {
            const auto& s = ctx.snap();
            if (s.generation != pendingGen_)
            {
                const auto kind = pending_;
                pending_ = Pending::none;
                if (ctx.animator.nowMs() - pendingAt_ <= kPendingMaxMs)
                    ctx.say (diceLine (s, kind == Pending::groove));
            }
        }
        repaint();
    });
    subs += ctx.onMessage.connect ([this] (const juce::String& text) { say (text); });
    subs += ctx.onPlaying.connect ([this] (bool) { refreshButtons(); });
    refreshButtons();
}

TopBar::~TopBar()
{
    ctx.animator.want (this, false);
    ctx.animator.removeOnFrame (this);
}

juce::Rectangle<int> TopBar::zone() const noexcept
{
    return getLocalBounds();
}

bool TopBar::hitTest (int x, int y)
{
    return zone().contains (x, y);
}

// ---- layout ----------------------------------------------------------------------------------------------------------------

void TopBar::resized()
{
    // From the right edge: help, play, redo, undo, nudge, [the group, 10 px of margin], dice; 6 px between the items.
    int x = getWidth();
    const auto place = [&] (Btn b)
    {
        auto& t = btn (b);
        x -= t.preferredWidth();
        t.setBounds (x, kBtnY, t.preferredWidth(), TextBtn::kHeight);
        x -= kBtnGap;
    };
    place (Btn::help);
    place (Btn::play);
    place (Btn::redo);
    place (Btn::undo);
    place (Btn::nudge);

    x -= kSubMarginRight;
    const int groupW = btn (Btn::kit).preferredWidth() + btn (Btn::groove).preferredWidth() + btn (Btn::sound).preferredWidth();
    const int boxW = kSubBorder + kSubPadLeft + groupW;
    x -= boxW;
    subBox_ = { x, kBtnY, boxW, TextBtn::kHeight };
    int sx = x + kSubBorder + kSubPadLeft;
    for (auto b : { Btn::kit, Btn::groove, Btn::sound })
    {
        auto& t = btn (b);
        t.setBounds (sx, kBtnY, t.preferredWidth(), TextBtn::kHeight);
        sx += t.preferredWidth();
    }
    x -= kBtnGap;
    place (Btn::dice);
    leftEnd_ = x + kBtnGap;   // .l ends where the buttons start
}

juce::Rectangle<int> TopBar::buttonBounds (Btn b) const
{
    return btn (b).getBounds();
}

bool TopBar::isHot (Btn b) const { return btn (b).isHot(); }
bool TopBar::isDisabled (Btn b) const { return btn (b).isDisabled(); }
bool TopBar::isOn (Btn b) const { return btn (b).isOn(); }

const char* TopBar::tip (Btn b) noexcept
{
    return kTips[static_cast<int> (b)];
}

int TopBar::btnAt (juce::Point<int> p) const
{
    for (int i = 0; i < kBtnCount; ++i)
        if (buttons_[static_cast<std::size_t> (i)]->getBounds().contains (p))
            return i;
    return -1;
}

// ---- state shown -------------------------------------------------------------------------------------------------------------

juce::String TopBar::takeShown() const
{
    const auto& s = ctx.snap();
    return s.hasSource && ! s.takeText.empty() ? juce::String::fromUTF8 (s.takeText.c_str()) : juce::String ("tupstaps");
}

juce::String TopBar::metaShown() const
{
    const auto& s = ctx.snap();
    return s.hasSource ? juce::String::fromUTF8 (s.metaText.c_str()) : juce::String();   // updMeta needs a beat (:1051)
}

juce::Rectangle<int> TopBar::msgBounds() const
{
    float end = metaX() + monoWidth (metaShown().length(), kMetaPx);
    if (showsSync_)
        end += static_cast<float> (kLeftGap) + monoWidth (kSyncText.length(), kMetaPx);
    const int x = static_cast<int> (std::ceil (end)) + kLeftGap;
    return { x, 0, std::max (0, leftEnd_ - x), kBarH };
}

juce::String TopBar::diceLine (const UiSnapshot& s, bool groove)
{
    // The page prints S.bpm as a JS number; the meta text of the snapshot already has it in that form.
    juce::String bpm = juce::String::fromUTF8 (s.metaText.c_str());
    const int at = bpm.indexOf (" bpm");
    bpm = at > 0 ? bpm.substring (0, at) : juce::String (s.S.bpm);
    const auto style = juce::String::fromUTF8 (s.S.style.c_str());
    if (groove)
        return "groove dice: " + style + ", " + bpm + " bpm";   // :1464
    int locked = 0;
    for (const auto& l : s.S.lanes)
        locked += l.lock ? 1 : 0;
    juce::String line = "dice: " + style + ", " + bpm + " bpm";   // :1474
    if (locked > 0)
        line += ", " + juce::String (locked) + " locked lane" + (locked > 1 ? "s" : "") + " kept";
    return line;
}

void TopBar::refreshButtons()
{
    btn (Btn::undo).setDisabled (! ctx.snap().canUndo);
    btn (Btn::redo).setDisabled (! ctx.snap().canRedo);
    btn (Btn::play).setOn (ctx.playing());
}

// ---- the animation clock ---------------------------------------------------------------------------------------------------------

void TopBar::wantFrames()
{
    bool any = spinning_ || msgLive_ || msgAlpha_ > 0.0f;
    for (double h : hotUntil_)
        any = any || h > 0.0;
    ctx.animator.want (this, any);
}

void TopBar::say (const juce::String& text)
{
    msg_ = text;
    msgStart_ = ctx.animator.nowMs();
    msgFrom_ = msgAlpha_;
    msgLive_ = true;
    wantFrames();
    repaint();
}

void TopBar::flash (Btn b)
{
    hotUntil_[static_cast<std::size_t> (b)] = ctx.animator.nowMs() + kHotMs;
    btn (b).setHot (true);
    wantFrames();
}

void TopBar::setHotForTool (Btn b, bool on)
{
    hotUntil_[static_cast<std::size_t> (b)] = 0.0;
    btn (b).setHot (on);
    wantFrames();
}

void TopBar::startSpin()
{
    if (motionReduced())
        return;   // :889
    spinning_ = true;
    spinStart_ = ctx.animator.nowMs();
    spinAngle_ = 0.0f;
    wantFrames();
}

void TopBar::applySpin()
{
    const auto rot = juce::AffineTransform::rotation (spinAngle_, 11.0f, 9.0f);   // the svg turns round its own middle
    juce::Path turned (diceIcon_);
    turned.applyTransform (rot);
    btn (Btn::dice).setIcon (turned);
}

void TopBar::onFrame (double now)
{
    for (int i = 0; i < kBtnCount; ++i)
    {
        auto& until = hotUntil_[static_cast<std::size_t> (i)];
        if (until > 0.0 && now >= until)
        {
            until = 0.0;
            buttons_[static_cast<std::size_t> (i)]->setHot (false);
        }
    }

    if (spinning_)
    {
        const double t = (now - spinStart_) / kSpinMs;
        if (t >= 1.0)
        {
            spinning_ = false;
            spinAngle_ = 0.0f;   // a whole turn
        }
        else
            spinAngle_ = cubicBezierEase (0.3f, 1.35f, 0.5f, 1.0f, static_cast<float> (std::max (0.0, t))) * juce::MathConstants<float>::twoPi;
        applySpin();
    }

    if (msgLive_ || msgAlpha_ > 0.0f)
    {
        const double e = now - msgStart_;
        float a;
        if (e < kMsgHoldMs)
            a = std::min (1.0f, msgFrom_ + static_cast<float> (e / kMsgInMs));   // .on: opacity .1s
        else
        {
            msgLive_ = false;
            a = std::max (0.0f, 1.0f - static_cast<float> ((e - kMsgHoldMs) / kMsgOutMs));   // off: opacity .6s
        }
        if (std::abs (a - msgAlpha_) > 1.0e-4f)
        {
            msgAlpha_ = a;
            repaint (msgBounds());
        }
    }
    wantFrames();
}

// ---- actions --------------------------------------------------------------------------------------------------------------------

void TopBar::press (Btn b)
{
    const auto& s = ctx.snap();
    switch (b)
    {
        case Btn::dice:
            if (! s.hasSource) return;
            pending_ = Pending::dice;
            pendingGen_ = s.generation;
            pendingAt_ = ctx.animator.nowMs();
            startSpin();
            ctx.post (cmd::Dice { DiceKind::all });
            flash (b);
            break;
        case Btn::kit:
            if (! s.hasSource) return;
            ctx.post (cmd::Dice { DiceKind::kit });
            ctx.say ("kit dice: other hits, same rhythm");   // :1463
            flash (b);
            break;
        case Btn::groove:
            if (! s.hasSource) return;
            pending_ = Pending::groove;
            pendingGen_ = s.generation;
            pendingAt_ = ctx.animator.nowMs();
            ctx.post (cmd::Dice { DiceKind::groove });
            flash (b);
            break;
        case Btn::sound:
            if (! s.hasSource) return;
            ctx.post (cmd::Dice { DiceKind::sound });
            ctx.say ("sound dice: pitch, decay, tone and space per lane");   // :1469
            flash (b);
            break;
        case Btn::nudge:
            if (! s.hasSource) return;
            ctx.post (cmd::Dice { DiceKind::nudge });
            ctx.say ("nudge: about one step in eight moved");   // :1486
            flash (b);
            break;
        case Btn::undo:
            if (! s.canUndo || ctx.inGesture() || s.inGesture) return;   // doUndo: nothing to undo, or a drag (:326)
            ctx.post (cmd::Undo {});
            ctx.say ("undo");
            break;
        case Btn::redo:
            if (! s.canRedo || ctx.inGesture() || s.inGesture) return;
            ctx.post (cmd::Redo {});
            ctx.say ("redo");
            break;
        case Btn::play:
            ctx.post (cmd::Play { ! (ctx.playing() || s.playWanted) });   // PL.playing ? stop() : play() (:1490)
            break;
        case Btn::help:
            ctx.setHelpOpen (! ctx.ui().helpOpen);   // :1493
            break;
    }
}

bool TopBar::handleKey (const juce::KeyPress& key)
{
    const auto mods = key.getModifiers();
    if (mods.isCommandDown() || mods.isCtrlDown())   // metaKey || ctrlKey (:1608)
    {
        const int code = lowerCode (key);
        if (code == 'z')
        {
            press (mods.isShiftDown() ? Btn::redo : Btn::undo);
            return true;
        }
        if (code == 'y')
        {
            press (Btn::redo);
            return true;
        }
        return false;
    }

    if (key == juce::KeyPress::spaceKey || key.getTextCharacter() == ' ')
    {
        press (Btn::play);
        return true;
    }
    switch (juce::CharacterFunctions::toLowerCase (key.getTextCharacter()))
    {
        case 'd': press (Btn::dice); return true;
        case 'k': press (Btn::kit); return true;
        case 'g': press (Btn::groove); return true;
        case 's': press (Btn::sound); return true;
        case 'n': press (Btn::nudge); return true;
        case 'o': ctx.setExportOpen (! ctx.ui().exportOpen); return true;   // openX() toggles (:1045)
        default: break;
    }
    return false;
}

// ---- the mouse and the tips -------------------------------------------------------------------------------------------------------------

void TopBar::ensureTooltips()
{
    if (tooltips_ != nullptr)
        return;
    auto* top = getTopLevelComponent();
    if (top == nullptr || top == this)
        return;
    tooltips_ = std::make_unique<juce::TooltipWindow> (top, 700);
    tooltips_->setColour (juce::TooltipWindow::backgroundColourId, grey::bg);
    tooltips_->setColour (juce::TooltipWindow::textColourId, grey::t1);
    tooltips_->setColour (juce::TooltipWindow::outlineColourId, grey::line);
}

juce::String TopBar::getTooltip()
{
    const auto at = getMouseXYRelative();
    const int i = btnAt (at);
    if (i >= 0)
        return kTips[i];
    switch (spotAt (at))
    {
        case Spot::bpm:  return ctx.snap().hostTempo ? kTipBpmHost : kTipBpm;
        case Spot::sync: return ctx.snap().hostSync ? kTipSyncOn : kTipSyncOff;
        case Spot::none: break;
    }
    return {};
}

void TopBar::mouseMove (const juce::MouseEvent& e)
{
    const int i = btnAt (e.getPosition());
    if (i != hover_)
    {
        if (hover_ >= 0)
            buttons_[static_cast<std::size_t> (hover_)]->mouseExit (e);
        hover_ = i;
        if (hover_ >= 0)
            buttons_[static_cast<std::size_t> (hover_)]->mouseEnter (e);
    }
    const Spot spot = i >= 0 ? Spot::none : spotAt (e.getPosition());
    if (spot != hoverSpot_)
    {
        hoverSpot_ = spot;
        repaint();
    }
    if (i >= 0)
        setMouseCursor (! buttons_[static_cast<std::size_t> (i)]->isDisabled() ? juce::MouseCursor::PointingHandCursor
                                                                                : juce::MouseCursor::NormalCursor);
    else if (spot == Spot::bpm && bpmEditable())
        setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    else if (spot == Spot::sync)
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    else
        setMouseCursor (juce::MouseCursor::NormalCursor);
    if (i >= 0 || spot != Spot::none)
        ensureTooltips();
}

void TopBar::mouseExit (const juce::MouseEvent& e)
{
    if (hover_ >= 0)
        buttons_[static_cast<std::size_t> (hover_)]->mouseExit (e);
    hover_ = -1;
    if (hoverSpot_ != Spot::none && ! bpmDrag_)
    {
        hoverSpot_ = Spot::none;
        repaint();
    }
    setMouseCursor (juce::MouseCursor::NormalCursor);
}

void TopBar::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() || isEditingBpm() || spotAt (e.getPosition()) != Spot::bpm || ! bpmEditable())
        return;
    bpmDrag_ = true;
    bpmGesture_ = false;
    bpmFrom_ = bpmSent_ = ctx.snap().S.bpm;
}

void TopBar::mouseDrag (const juce::MouseEvent& e)
{
    if (! bpmDrag_)
        return;
    const double step = e.mods.isShiftDown() ? 0.1 : 1.0;
    const double moved = std::floor (static_cast<double> (-e.getDistanceFromDragStartY()) / kPxPerBpm) * step;
    const double v = std::clamp (std::round ((bpmFrom_ + moved) / step) * step, kMinBpm, kMaxBpm);
    if (std::fabs (v - bpmSent_) < 1.0e-9)
        return;
    if (! bpmGesture_)
    {
        ctx.beginGesture();   // only now: a click without a move is no undo step
        bpmGesture_ = true;
    }
    bpmSent_ = v;
    postBpm (v);
}

void TopBar::mouseUp (const juce::MouseEvent& e)
{
    if (bpmDrag_)
    {
        bpmDrag_ = false;
        if (bpmGesture_)
            ctx.endGesture();
        bpmGesture_ = false;
        repaint();
        return;
    }
    if (! e.mouseWasClicked() || e.mods.isPopupMenu())
        return;
    const int i = btnAt (e.getPosition());
    if (i >= 0 && ! buttons_[static_cast<std::size_t> (i)]->isDisabled())
        press (static_cast<Btn> (i));
    else if (i < 0 && spotAt (e.getPosition()) == Spot::sync)
        toggleSync();
}

void TopBar::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (spotAt (e.getPosition()) == Spot::bpm)
        startBpmEdit();
}

// ---- the tempo and the sync switch ---------------------------------------------------------------------------------------------------

float TopBar::metaX() const
{
    const float takeW = static_cast<float> (takeShown().length()) * (monoWidth (1, kTakePx) + kTakeSpacing * kTakePx);
    return static_cast<float> (kTakeX) + takeW + static_cast<float> (kLeftGap);
}

juce::String TopBar::bpmPart() const
{
    const auto meta = metaShown();
    const int at = meta.indexOf (" bpm");
    return at > 0 ? meta.substring (0, at + 4) : juce::String();
}

juce::Rectangle<int> TopBar::bpmBounds() const
{
    const auto part = bpmPart();
    if (part.isEmpty())
        return {};
    return juce::Rectangle<float> (metaX(), static_cast<float> (kBtnY), monoWidth (part.length(), kMetaPx), static_cast<float> (TextBtn::kHeight))
        .getSmallestIntegerContainer()
        .expanded (kSpotPad, 0)
        .getIntersection ({ 0, 0, std::max (0, leftEnd_), kBarH });
}

juce::Rectangle<int> TopBar::syncBounds() const
{
    if (! showsSync_)
        return {};
    const auto meta = metaShown();
    float x = metaX();
    if (meta.isNotEmpty())
        x += monoWidth (meta.length(), kMetaPx) + static_cast<float> (kLeftGap);
    return juce::Rectangle<float> (x, static_cast<float> (kBtnY), monoWidth (static_cast<int> (kSyncText.length()), kMetaPx), static_cast<float> (TextBtn::kHeight))
        .getSmallestIntegerContainer()
        .expanded (kSpotPad, 0)
        .getIntersection ({ 0, 0, std::max (0, leftEnd_), kBarH });
}

TopBar::Spot TopBar::spotAt (juce::Point<int> p) const
{
    if (bpmBounds().contains (p)) return Spot::bpm;
    if (syncBounds().contains (p)) return Spot::sync;
    return Spot::none;
}

bool TopBar::bpmEditable() const
{
    const auto& s = ctx.snap();
    return s.hasSource && ! s.hostTempo;
}

void TopBar::setShowsSync (bool on)
{
    if (showsSync_ == on)
        return;
    showsSync_ = on;
    repaint();
}

void TopBar::toggleSync()
{
    if (showsSync_)
        ctx.post (cmd::SetSync { ! ctx.snap().hostSync });
}

void TopBar::postBpm (double v)
{
    ctx.post (cmd::SetParam { Param::bpm, v });
}

std::optional<double> TopBar::parseBpm (const juce::String& text)
{
    const auto t = text.trim().upToFirstOccurrenceOf (" ", false, false);
    if (t.isEmpty() || ! t.containsOnly ("0123456789.") || t.indexOfChar ('.') != t.lastIndexOfChar ('.') || t == ".")
        return std::nullopt;
    const double v = t.getDoubleValue();
    if (! std::isfinite (v) || v < kMinBpm || v > kMaxBpm)
        return std::nullopt;
    return std::round (v * 100.0) / 100.0;
}

void TopBar::startBpmEdit()
{
    if (! bpmEditable() || isEditingBpm())
        return;
    if (bpmEdit_ == nullptr)
    {
        bpmEdit_ = std::make_unique<juce::TextEditor>();
        bpmEdit_->setFont (mono (kMetaPx));
        bpmEdit_->setJustification (juce::Justification::centredLeft);
        bpmEdit_->setInputRestrictions (6, "0123456789.");
        bpmEdit_->setColour (juce::TextEditor::backgroundColourId, grey::bg);
        bpmEdit_->setColour (juce::TextEditor::textColourId, grey::t1);
        bpmEdit_->setColour (juce::TextEditor::outlineColourId, accent::main);
        bpmEdit_->setColour (juce::TextEditor::focusedOutlineColourId, accent::main);
        bpmEdit_->setColour (juce::TextEditor::highlightColourId, accent::main.withAlpha (0.35f));
        bpmEdit_->setColour (juce::CaretComponent::caretColourId, accent::main);
        bpmEdit_->onReturnKey = [this] { endBpmEdit (true); };
        bpmEdit_->onEscapeKey = [this] { endBpmEdit (false); };
        bpmEdit_->onFocusLost = [this] { endBpmEdit (true); };
        addChildComponent (*bpmEdit_);
    }
    const auto b = bpmBounds();
    bpmEdit_->setBounds (b.getX(), (kBarH - 22) / 2, std::max (b.getWidth(), 60), 22);
    bpmEdit_->setText (bpmPart().upToFirstOccurrenceOf (" ", false, false), false);
    bpmEdit_->setVisible (true);
    bpmEdit_->grabKeyboardFocus();
    bpmEdit_->selectAll();
}

void TopBar::endBpmEdit (bool take)
{
    if (! isEditingBpm())
        return;
    const auto text = bpmEdit_->getText();
    bpmEdit_->setVisible (false);   // first: the focus it loses now must not take it twice
    if (! take)
        return;
    if (const auto v = parseBpm (text))
    {
        if (bpmEditable())
            postBpm (*v);
    }
    else
        say ("tempo: a number from 20 to 400");
}

// ---- paint -------------------------------------------------------------------------------------------------------------------------------

void TopBar::paint (juce::Graphics& g)
{
    {
        const juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (0, 0, std::max (0, leftEnd_), kBarH);   // #top .l: overflow hidden

        const auto take = takeShown();
        const float takeW = static_cast<float> (take.length()) * (monoWidth (1, kTakePx) + kTakeSpacing * kTakePx);
        float x = static_cast<float> (kTakeX);
        g.setFont (mono (kTakePx).withExtraKerningFactor (kTakeSpacing));
        g.setColour (grey::t1);
        g.drawText (take, juce::Rectangle<float> (x, 0.0f, takeW + 4.0f, static_cast<float> (kBarH)), juce::Justification::centredLeft, false);
        x += takeW + static_cast<float> (kLeftGap);

        // The meta line: its bpm part is the tempo control (green while the host leads, bright under the mouse).
        const auto meta = metaShown();
        const auto bpm = bpmPart();
        const auto rest = meta.substring (bpm.length());
        const float bpmW = monoWidth (bpm.length(), kMetaPx);
        const float metaW = monoWidth (meta.length(), kMetaPx);
        const float h = static_cast<float> (kBarH);
        const auto& s = ctx.snap();
        g.setFont (mono (kMetaPx));
        if (bpm.isNotEmpty() && ! isEditingBpm())
        {
            const bool hot = bpmEditable() && (hoverSpot_ == Spot::bpm || bpmDrag_);
            g.setColour (s.hostTempo ? accent::main : hot ? grey::t1 : grey::t3);
            g.drawText (bpm, juce::Rectangle<float> (x, 0.0f, bpmW + 4.0f, h), juce::Justification::centredLeft, false);
            if (hot)   // the drag cue: a small up and down arrow under the number
            {
                const float cx = x + bpmW * 0.5f, cy = h * 0.5f + 9.0f;
                juce::Path cue;
                cue.addTriangle (cx - 3.0f, cy - 1.0f, cx + 3.0f, cy - 1.0f, cx, cy - 4.0f);
                cue.addTriangle (cx - 3.0f, cy + 1.0f, cx + 3.0f, cy + 1.0f, cx, cy + 4.0f);
                g.fillPath (cue);
            }
        }
        g.setColour (grey::t3);
        g.drawText (rest, juce::Rectangle<float> (x + bpmW, 0.0f, metaW - bpmW + 4.0f, h), juce::Justification::centredLeft, false);
        if (meta.isNotEmpty())
            x += metaW + static_cast<float> (kLeftGap);

        if (showsSync_)
        {
            const juce::String text (kSyncText.data(), kSyncText.size());
            const float w = monoWidth (text.length(), kMetaPx);
            g.setColour (s.hostSync ? accent::main : hoverSpot_ == Spot::sync ? grey::t1 : grey::t3);
            g.drawText (text, juce::Rectangle<float> (x, 0.0f, w + 4.0f, h), juce::Justification::centredLeft, false);
            if (s.hostSync)   // a lit dot before the word, like a lit chip
                g.fillEllipse (x - 7.0f, h * 0.5f - 2.0f, 4.0f, 4.0f);
            x += w + static_cast<float> (kLeftGap);
        }

        if (msgAlpha_ > 0.0f && msg_.isNotEmpty())
        {
            g.setFont (mono (kMsgPx));
            g.setColour (grey::t2.withMultipliedAlpha (msgAlpha_));
            g.drawText (msg_, juce::Rectangle<float> (x, 0.0f, std::max (0.0f, static_cast<float> (leftEnd_) - x), static_cast<float> (kBarH)),
                        juce::Justification::centredLeft, true);   // text-overflow: ellipsis
        }
    }

    g.setColour (grey::line);   // .dsub border-left
    g.fillRect (subBox_.getX(), subBox_.getY(), kSubBorder, subBox_.getHeight());
}

} // namespace tt::plugin::ui
