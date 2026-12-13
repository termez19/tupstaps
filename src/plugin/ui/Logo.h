// Logo: the logo (the live wave of the beat, 120x26). A press opens the export (ctx.openExport()), a drag gives the beat as a wav.
// Prototype: proto/index.html:183, :26, :841 (the flash), :948-959 (the wave), :961-968 (the drag), :1051 (the click).
// Bounds (set once by Editor): page x20 y9 120x26, over the left end of TopBar.
//
// The wave is the loop that plays (ctx.snap().current()->mix): 120 columns, each one the peak of its slice of the loop,
// drawn red with a glow. A hit of the lane tups (ctx.onHit) lights it: brightness 2.2 back to 1 in 160 ms.
#pragma once

#include <memory>
#include <vector>

#include "plugin/ExportService.h"
#include "plugin/ui/UiContext.h"

namespace tt::plugin::ui
{

class Logo final : public UiPart, public juce::TooltipClient, private Animator::Subscriber
{
public:
    static constexpr int kW = 120, kH = 26;
    static constexpr double kFlashMs = 160.0;        // :841
    static constexpr float kFlashBrightness = 2.2f;
    static constexpr int kDragPx = 4;                // a press that moves more than this drags the beat out as a wav

    explicit Logo (UiContext&);
    ~Logo() override;

    bool handleKey (const juce::KeyPress&) override;
    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

    // Where the component draws and takes the mouse, in its own coordinates.
    juce::Rectangle<int> zone() const noexcept;

    // The title of the page's canvas (TooltipClient; the tip window is TopBar's).
    juce::String getTooltip() override;
    static const char* tip() noexcept;

    // The half heights of the 120 columns in px (0 = no line), from the samples of a loop (:951-957). Exposed for tests.
    static std::vector<float> columnsFor (const std::vector<float>& mix);
    // The brightness factor `ms` after a flash started: 2.2 falling linearly to 1 (the keyframes of :841).
    static float brightnessAt (double ms) noexcept;

    // The drag of the beat as a wav (dragstart, :961-968): makes the file in a temporary folder and hands it to the system.
    // false: no source, or the system did not start it. The mouse calls it after kDragPx; tests call it by hand.
    bool startDrag();

    const std::vector<float>& columns() const noexcept { return cols_; }
    float brightness() const noexcept { return brightness_; }   // the factor painted now (1 at rest)

private:
    void onFrame (double nowMs) override;
    void rebuild();
    void startFlash();

    ExportService& service();

    std::unique_ptr<ExportService> service_;   // made at the first drag
    bool dragged_ = false;             // this press already started its drag
    Buffer mix_;                       // the loop the columns are from
    std::vector<float> cols_;
    juce::Image image_;                // the wave at the physical scale
    int imageScaleMilli_ = 0;
    bool flashing_ = false;
    double flashStart_ = 0.0;
    float brightness_ = 1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Logo)
};

} // namespace tt::plugin::ui
