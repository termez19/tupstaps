// TopBar: the top line (take, meta, msg, the buttons dice, kit, groove, sound, nudge, undo, redo, play, help and their keys D K G S N, space, Cmd-Z).
// Prototype: proto/index.html:183-196 (the markup and the titles), :282 (msg), :888-890 (spin), :1053-1057 (take and meta),
// :1463-1490 (the dice and the flash), :1605-1625 (the keys). Filled by W7-B.
// Bounds (set once by Editor): page x20 y0 1240x44 (#top). The logo is its own component that the editor puts over local x0 y9 120x26, so the take starts at x142.
//
// The tempo: the 'bpm' at the start of the meta line is a control. Drag up/down: 1 bpm per 2 px (with Shift 0.1 bpm per
// 2 px), one undo step per drag; a double-click opens a field to type it (Enter or a click away takes it, Escape
// leaves it). While the host leads the tempo it only shows it, in green. Right after the meta line: the sync
// switch (only in a host: setShowsSync), green when on.
//
// The buttons are TextBtn children that take no mouse themselves: the bar takes it and forwards hover and click, so the
// bar can be a TooltipClient (the page's title="..." of each button). The window of the tips is made when the mouse
// first comes over a button (an idle editor has no tip timer).
#pragma once

#include <array>
#include <memory>
#include <optional>

#include "plugin/ui/Controls.h"
#include "plugin/ui/UiContext.h"

namespace tt::plugin::ui
{

class TopBar final : public UiPart, public juce::TooltipClient, private Animator::Subscriber
{
public:
    // The buttons from the left, in the order of the page.
    enum class Btn { dice, kit, groove, sound, nudge, undo, redo, play, help };
    static constexpr int kBtnCount = 9;

    // Timings of the page.
    static constexpr double kMsgHoldMs = 2600.0;      // msg(): the line stays this long (index.html:282)
    static constexpr double kMsgInMs = 100.0;         // #msg.on opacity transition (:30)
    static constexpr double kMsgOutMs = 600.0;        // #msg opacity transition (:29)
    static constexpr double kHotMs = 180.0;           // flash() (:1488)
    static constexpr double kSpinMs = 480.0;          // spin() (:889)
    static constexpr int kLeftGap = 22;               // #top .l gap
    static constexpr int kTakeX = 142;                // 120 logo + the gap

    explicit TopBar (UiContext&);
    ~TopBar() override;

    bool handleKey (const juce::KeyPress&) override;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool hitTest (int x, int y) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    // ---- the tempo and the sync switch ----
    static constexpr double kMinBpm = 20.0, kMaxBpm = 400.0;   // the engine's range
    static constexpr float kPxPerBpm = 2.0f;
    void setShowsSync (bool);                  // the Standalone app has no host: no switch
    bool showsSync() const noexcept { return showsSync_; }
    juce::Rectangle<int> bpmBounds() const;    // the bpm part of the meta line; empty without a source
    juce::Rectangle<int> syncBounds() const;   // empty when not shown
    bool bpmEditable() const;                  // a source and the host does not lead the tempo
    void toggleSync();
    void startBpmEdit();                       // the field over the bpm (nothing when not editable)
    bool isEditingBpm() const noexcept { return bpmEdit_ != nullptr && bpmEdit_->isVisible(); }
    juce::TextEditor* bpmEditor() noexcept { return bpmEdit_.get(); }
    static std::optional<double> parseBpm (const juce::String&);   // a number in the range, else nothing

    // Where the component draws and takes the mouse, in its own coordinates.
    juce::Rectangle<int> zone() const noexcept;

    // ---- one click of a button (what the mouse and the keys do) ----
    // A greyed undo or redo does nothing. The five dice buttons flash for 180 ms and say their line, like the page.
    void press (Btn);

    // ---- what the bar shows (tests and the tool) ----
    juce::Rectangle<int> buttonBounds (Btn) const;
    bool isHot (Btn) const;
    bool isDisabled (Btn) const;
    bool isOn (Btn) const;
    static const char* tip (Btn) noexcept;                // the page's title="..." of the button
    juce::String takeShown() const;                       // the name of the source, 'tupstaps' before one
    juce::String metaShown() const;                       // 'bpm · bars · hits'
    juce::String msgShown() const { return msg_; }        // the last line (also after it has faded)
    float msgAlpha() const noexcept { return msgAlpha_; } // 0..1
    float spinAngle() const noexcept { return spinAngle_; }   // radians of the dice icon now; 0 at rest
    bool spinning() const noexcept { return spinning_; }
    juce::Rectangle<int> msgBounds() const;               // where the line is drawn

    // The title of the button under the bar's mouse (TooltipClient).
    juce::String getTooltip() override;

    // The dice line of the page for the snapshot after it, built from S (index.html:1474, :1464). Exposed for tests.
    static juce::String diceLine (const UiSnapshot&, bool groove);

    // The hot flash and the spin by hand for the tool; the timers are on the animation clock.
    void setHotForTool (Btn, bool on);

private:
    enum class Pending { none, dice, groove };

    void onFrame (double nowMs) override;
    void wantFrames();
    void say (const juce::String&);
    void flash (Btn);
    void startSpin();
    void refreshButtons();
    void applySpin();
    int btnAt (juce::Point<int>) const;
    void ensureTooltips();
    TextBtn& btn (Btn b) { return *buttons_[static_cast<std::size_t> (b)]; }
    const TextBtn& btn (Btn b) const { return *buttons_[static_cast<std::size_t> (b)]; }

    std::array<std::unique_ptr<TextBtn>, kBtnCount> buttons_;
    std::array<double, kBtnCount> hotUntil_ {};
    juce::Path diceIcon_;
    juce::Rectangle<int> subBox_;          // the group kit / groove / sound: its left hairline is drawn here
    int leftEnd_ = 0;                      // the left cluster (take, meta, msg) is clipped at this x

    juce::String msg_;
    double msgStart_ = 0.0;
    float msgFrom_ = 0.0f;                 // the alpha the line started from
    bool msgLive_ = false;
    float msgAlpha_ = 0.0f;

    bool spinning_ = false;
    double spinStart_ = 0.0;
    float spinAngle_ = 0.0f;

    Pending pending_ = Pending::none;
    uint64_t pendingGen_ = 0;
    double pendingAt_ = 0.0;

    int hover_ = -1;
    enum class Spot { none, bpm, sync };
    Spot spotAt (juce::Point<int>) const;
    Spot hoverSpot_ = Spot::none;
    float metaX() const;
    juce::String bpmPart() const;
    void endBpmEdit (bool take);
    void postBpm (double);
    bool showsSync_ = false;
    bool bpmDrag_ = false, bpmGesture_ = false;
    double bpmFrom_ = 0.0, bpmSent_ = 0.0;
    std::unique_ptr<juce::TextEditor> bpmEdit_;
    std::unique_ptr<juce::TooltipWindow> tooltips_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TopBar)
};

} // namespace tt::plugin::ui
