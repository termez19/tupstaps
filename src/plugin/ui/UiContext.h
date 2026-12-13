// What every UI component gets: the engine, the current snapshot, the animation clock, the scale of the window, the
// local state of the UI (what the page keeps outside S: the chosen curve, the open panel ...) and the signals the
// components talk through. One UiContext per editor; it outlives every component. Message thread only.
//
// A component is a UiPart: a juce::Component with the context and handleKey(). It reads ctx.snap() when it paints and
// subscribes in its constructor:
//
//     subs += ctx.onSnapshot.connect ([this] { repaint(); });
//
// The connection ends when `subs` dies (with the component), so a callback never runs on a dead component.
//
// Changing the session: ctx.post (cmd::...) for an action of the page, ctx.edit (...) when there is no command for it.
// A drag is one undo step: ctx.beginGesture() on the press, the commands while it moves, ctx.endGesture() on release.
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <juce_gui_basics/juce_gui_basics.h>

#include "plugin/engine/EngineApi.h"
#include "plugin/ui/Animator.h"

namespace tt::plugin::ui
{

// ---- signals -------------------------------------------------------------------------------------------------

// One subscription. Ends it when destroyed or on disconnect(); safe when the signal died first.
class Connection
{
public:
    struct Slot
    {
        bool alive = true;
    };

    Connection() = default;
    explicit Connection (std::shared_ptr<Slot> s) : slot_ (std::move (s)) {}
    Connection (Connection&&) noexcept = default;
    Connection& operator= (Connection&& other) noexcept
    {
        if (this != &other)
        {
            disconnect();
            slot_ = std::move (other.slot_);
        }
        return *this;
    }
    Connection (const Connection&) = delete;
    Connection& operator= (const Connection&) = delete;
    ~Connection() { disconnect(); }

    void disconnect() noexcept
    {
        if (slot_ != nullptr)
            slot_->alive = false;
        slot_.reset();
    }
    bool connected() const noexcept { return slot_ != nullptr && slot_->alive; }

private:
    std::shared_ptr<Slot> slot_;
};

// The subscriptions of one component: subs += signal.connect (...).
class Connections
{
public:
    Connections& operator+= (Connection c)
    {
        list_.push_back (std::move (c));
        return *this;
    }
    void clear() { list_.clear(); }

private:
    std::vector<Connection> list_;
};

// A list of callbacks. connect() and disconnect() are allowed from inside a callback; a callback connected during an
// emit is first called by the next one.
template <typename... Args>
class Signal
{
public:
    using Fn = std::function<void (Args...)>;

    Signal() = default;
    Signal (const Signal&) = delete;
    Signal& operator= (const Signal&) = delete;

    [[nodiscard]] Connection connect (Fn fn)
    {
        auto s = std::make_shared<SlotFn>();
        s->fn = std::move (fn);
        slots_.push_back (s);
        return Connection (s);
    }

    void emit (Args... args)
    {
        ++depth_;
        const auto copy = slots_;
        for (const auto& s : copy)
            if (s->alive && s->fn)
                s->fn (args...);
        if (--depth_ == 0)
            std::erase_if (slots_, [] (const auto& s) { return ! s->alive; });
    }

    int sizeForTest() const noexcept
    {
        int n = 0;
        for (const auto& s : slots_)
            n += s->alive ? 1 : 0;
        return n;
    }

private:
    struct SlotFn final : Connection::Slot
    {
        Fn fn;
    };

    std::vector<std::shared_ptr<SlotFn>> slots_;
    int depth_ = 0;
};

// ---- the local state of the UI ---------------------------------------------------------------------------------

// The six icons of the left panel in the order of the keys 1..6 (ICONS, index.html:1060-1073). The page calls the
// second one 'slice', its panel has the title 'kit'.
enum class PanelId { source, kit, groove, feel, sound, dirt };
inline constexpr int kPanelCount = 6;

const char* panelName (PanelId) noexcept;      // source, kit, groove, feel, sound, dirt (the title of the panel)
juce::Colour panelColour (PanelId) noexcept;   // the colour of the icon (ICONS[].c)
juce::Colour curveColour (CurveId) noexcept;   // CUR (index.html:261)
const char* curveName (CurveId) noexcept;      // density, offbeat, repeat

// What the page keeps outside S and outside the undo history (facts-2, section 6).
struct UiState
{
    CurveId curve = CurveId::density;      // curveSel (index.html:315)
    PanelId panel = PanelId::groove;       // panel (index.html:315)
    int soundLane = 0;                     // the lane of the sound panel (index.html:1436)
    std::string snap = "beat";             // where curve dots land: off, bar, beat, 16th (index.html:581)
    bool helpOpen = false;                 // #help.on
    bool exportOpen = false;               // #xpop.on
};

enum class UiChange { curve, panel, soundLane, snap, help, exportOpen };

// A line of text in parts of different colours (the <b> of the page's readout and values).
struct TextRun
{
    juce::String text;
    juce::Colour colour;
};
using RichText = std::vector<TextRun>;

// CSS easing: the y of cubic-bezier (x1, y1, x2, y2) at the time x (0..1).
float cubicBezierEase (float x1, float y1, float x2, float y2, float x) noexcept;
inline float easeOut (float x) noexcept { return cubicBezierEase (0.0f, 0.0f, 0.58f, 1.0f, x); }
inline float easeInOut (float x) noexcept { return cubicBezierEase (0.42f, 0.0f, 0.58f, 1.0f, x); }

// ---- the context -----------------------------------------------------------------------------------------------

class UiContext
{
public:
    UiContext (EngineApi& engine, Animator& animator);

    EngineApi& engine;
    Animator& animator;

    // ---- the snapshot of the engine ----
    // The snapshot the UI draws now. Never null; the reference lives until the next onSnapshot.
    const UiSnapshot& snap() const noexcept { return *snap_; }
    std::shared_ptr<const UiSnapshot> snapPtr() const noexcept { return snap_; }
    Signal<> onSnapshot;                          // a new snapshot is in snap()

    // ---- the window ----
    float scale() const noexcept { return scale_; }   // logical px -> window px (for images baked at the real size)
    Signal<float> onScale;

    // ---- the local state ----
    const UiState& ui() const noexcept { return ui_; }
    void setCurve (CurveId);
    void setPanel (PanelId);
    void setSoundLane (int lane);                 // 0..4
    void setSnap (std::string snap);
    void setHelpOpen (bool);
    void setExportOpen (bool);
    Signal<UiChange> onUiChange;                  // after a setter really changed something

    // ---- commands ----
    void post (Command command) { engine.post (std::move (command)); }
    // The way out when there is no command (EngineApi::edit). fn captures values only and must not call the engine.
    void edit (Recalc recalc, bool undoStep, std::function<void (tt::Session&)> fn)
    {
        engine.edit (recalc, undoStep, std::move (fn));
    }
    // One undo step for a whole drag. A second begin and an end without a begin do nothing.
    void beginGesture();
    void endGesture();
    void cancelGesture();
    bool inGesture() const noexcept { return gesture_; }

    // ---- the message line (#msg, index.html:282) ----
    // The UI's own messages and the engine's (UiSnapshot::message) both come out of onMessage.
    void say (const juce::String& text);
    Signal<const juce::String&> onMessage;

    // ---- the readout of the stage (#readout) ----
    void setReadout (RichText text);              // empty = nothing
    const RichText& readout() const noexcept { return readout_; }
    Signal<> onReadout;

    // ---- the export popover ----
    void openExport() { setExportOpen (true); }

    // ---- what the effects say ----
    // A hit is heard now: lane 0..4, gain 0..1. Sent by FxLayer; MixPanel and Logo listen.
    void emitHit (int lane, float gain) { onHit.emit (lane, gain); }
    Signal<int, float> onHit;
    // One point of a curve stroke, in stage px, with the colour of the curve (sparkle, index.html:718, 865).
    void emitStrokePoint (juce::Point<float> stagePoint, juce::Colour colour) { onStrokePoint.emit (stagePoint, colour); }
    Signal<juce::Point<float>, juce::Colour> onStrokePoint;
    // The stage is moved by this many logical px (the shake, index.html:858-863); {0, 0} puts it back.
    void setStageShift (juce::Point<float> shift);
    juce::Point<float> stageShift() const noexcept { return shift_; }
    Signal<juce::Point<float>> onStageShift;

    // ---- the transport ----
    // What PlayView::playing said at the last poll. The host may start the loop with no new snapshot, so the editor
    // polls 20 times a second and after every snapshot; onPlaying comes when the answer changed.
    bool playing() const noexcept { return playing_; }
    Signal<bool> onPlaying;
    void pollPlaying();                           // tests and UI states call it after writing PlayView by hand

    // ---- floating things ----
    // A layer over the panels and under the overlays, the size of the frame (1280x800), no mouse: the place for a
    // ValueTip and the like. Null only in a context without an editor.
    juce::Component* tipLayer() const noexcept { return tipLayer_; }

    // ---- for the editor only ----
    void setSnapshot (std::shared_ptr<const UiSnapshot> s);
    void setScale (float scale);
    void setTipLayer (juce::Component* c) noexcept { tipLayer_ = c; }

private:
    void changed (UiChange c) { onUiChange.emit (c); }

    std::shared_ptr<const UiSnapshot> snap_;
    uint64_t messageId_ = 0;
    UiState ui_;
    RichText readout_;
    juce::Point<float> shift_;
    juce::Component* tipLayer_ = nullptr;
    float scale_ = 1.0f;
    bool gesture_ = false;
    bool playing_ = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UiContext)
};

// ---- the base of every component ---------------------------------------------------------------------------------

class UiPart : public juce::Component
{
public:
    explicit UiPart (UiContext& c) : ctx (c) {}

    // A key nobody above took. true = taken. The editor asks the overlays first, then TopBar, IconRow and the rest;
    // Escape goes to everybody (the page closes help, the export and a stroke with one press, index.html:1620).
    virtual bool handleKey (const juce::KeyPress&) { return false; }

protected:
    UiContext& ctx;
    Connections subs;
};

// The look of a component that is not written yet: a hairline frame around `zone` and its name in t3 at `place`.
void paintStub (juce::Graphics& g, juce::Rectangle<int> zone, const char* name,
                juce::Justification place = juce::Justification::topLeft);

} // namespace tt::plugin::ui
