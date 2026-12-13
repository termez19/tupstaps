// StepLayer: the steps of the lanes under the hand (hover of a cell, a click on a step, a click on the name of a lane = lock).
// Prototype: proto/index.html:746-770, :586-591, :724-729. Filled by W9-A.
// Bounds (set once by Editor): the whole stage 1240x392 (local px = the px of StageGeom.h). The zone is x 0..TR, y LY0..LAST (stage::inLaneZone).
//
// A press on a cell of the main beat: the step is forced to the opposite of what it is now (cmd::StepClick), Shift = free again
// (the style decides), Alt = hear the hit of that step (cmd::ShotHit). A press on the name of a lane (x < TL) = the lock of the
// lane (cmd::SetLaneParam lock). Every action but the hearing is one undo step. The layer paints the hover cell, says the
// readout of it and sets the pointer cursor; the marks of forced steps and the lock are StageView's.
#pragma once

#include <optional>

#include "plugin/ui/StageGeom.h"
#include "plugin/ui/UiContext.h"

namespace tt::plugin::ui
{

class StepLayer final : public UiPart
{
public:
    explicit StepLayer (UiContext&);

    bool handleKey (const juce::KeyPress&) override;
    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;

    // Where the component draws and takes the mouse, in its own coordinates.
    juce::Rectangle<int> zone() const noexcept;

    // The cell under a point of the stage (lane and step, or the label of a lane); empty outside the lanes or with no beat.
    stage::Cell cellAt (juce::Point<float> p) const;
    // The hover cell the layer shows (lane, step); empty when the pointer is not over a step.
    std::optional<stage::Cell> hover() const noexcept { return hover_; }
    // What the mouse does: set the hover cell by hand (the tool shoots it; mouseMove goes through here).
    void setHover (std::optional<stage::Cell> cell);

    // The text of the readout for a cell (the page's :727) and the name of a step, bar.beat.step (stepName, :583).
    RichText readoutFor (int lane, int step) const;
    static juce::String stepName (int step);

private:
    void press (stage::Cell cell, bool shift, bool alt);
    bool stepOn (int lane, int step) const;
    int stepsNow() const;
    void updateCursor (juce::Point<float> p);

    std::optional<stage::Cell> hover_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StepLayer)
};

} // namespace tt::plugin::ui
