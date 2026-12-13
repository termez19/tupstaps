// FamilyPanel: the family (eight children to hold and to take, new litter).
// Prototype: proto/index.html:1383-1433, CSS :88-97. Filled by W8-B.
// Bounds (set once by Editor): page x20 y604 420x184, the bottom of the left panel (local y = the y inside #pL - 152, so #famHead is at y8, #fam at y28, the hint 12 px over the bottom).
//
// Eight slots 90x50 in two rows of four (x18, y28, gap 8), each with the thumbnail of its child's pattern (drawChild,
// :1419-1431: the bar lines and a mark per hit, the lanes in their colours, a locked lane dim).
//   - hold the mouse on a slot = hear the child (cmd::Audition on); release = back to the main beat (off);
//   - a double click = take the child (cmd::TakeChild; the slot says 'taken');
//   - 'new litter' = cmd::NewLitter.
// A new litter shows its slots one after the other: 280 ms each, 35 ms apart, from opacity 0, 6 px down and 0.94 size
// (:1389; none when motion is reduced). The snapshot has no litter number: a litter is told by 'new litter' pressed here or by
// a slot that was empty and is there again.
#pragma once

#include <array>

#include "plugin/ui/UiContext.h"

namespace tt::plugin::ui
{

class FamilyPanel final : public UiPart, private Animator::Subscriber
{
public:
    static constexpr int kSlots = kFamilySize;
    static constexpr int kCols = 4;
    static constexpr int kSlotsX = 18, kSlotsY = 28, kSlotW = 90, kSlotH = 50, kGap = 8;
    static constexpr double kAppearMs = 280.0, kStaggerMs = 35.0;
    static constexpr float kRise = 6.0f, kFrom = 0.94f;

    explicit FamilyPanel (UiContext&);
    ~FamilyPanel() override;

    bool handleKey (const juce::KeyPress&) override;
    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    // Where the component draws and takes the mouse, in its own coordinates.
    juce::Rectangle<int> zone() const noexcept;

    // ---- geometry (static: tests and the tool use them) ----
    static juce::Rectangle<float> slotRect (int i) noexcept;
    static int slotAt (juce::Point<float> p) noexcept;           // -1 for none
    static juce::Rectangle<float> litterRect() noexcept;         // the 'new litter' button

    // ---- state ----
    int heldSlot() const noexcept { return held_; }              // the slot under the mouse button, -1 for none
    bool isTaken (int i) const noexcept;                         // the slot says 'taken'
    // The slot's look in the appearing: 1 when it is at rest (or no animation), 0 before its turn.
    float appearProgress (int i) const noexcept;
    bool appearing() const noexcept { return appearing_; }

private:
    void onFrame (double nowMs) override;
    void onNewSnapshot();
    void startAppear();
    void paintSlot (juce::Graphics&, const UiSnapshot&, int i);
    void paintThumb (juce::Graphics&, const UiSnapshot&, int i);

    int held_ = -1, hover_ = -1;
    bool litterDown_ = false, litterHover_ = false, litterPending_ = false;
    bool appearing_ = false;
    double appearStart_ = 0.0;
    std::array<bool, kSlots> prevPresent_ {};
    std::array<bool, kSlots> takenMark_ {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FamilyPanel)
};

} // namespace tt::plugin::ui
