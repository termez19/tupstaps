// CurveLayer: the three groove curves over the wave and the hand that edits them (hover, dots, a stroke). It takes the
// mouse in the curve zone only and says ctx.setReadout and ctx.emitStrokePoint.
// Prototype: proto/index.html:576-733 (drawing, snap, sketch), :735-801 (the mouse in the curve zone).
// Bounds (set once by Editor): the whole stage 1240x392 (local px = the px of StageGeom.h). The zone is x TL..TR, y WY0-8..WY1+8 (stage::inCurveZone).
//
// The mouse (index.html:735-801):
//   press on a dot (9 px)       the curve is chosen, a drag of that dot: the end dots only move up and down, the others
//                               land on the lines of the snap mode (Shift: free and 5 times finer). A drag is one undo step.
//   press on an empty place     a stroke (a pen): fewer than 3 points = nothing, else the curve is made by tt::applySketch
//                               of the core. One undo step. Near another curve (9 px) the press only chooses that curve.
//   double click on a dot       removes it (not the end dots); on the field it adds a dot (at most 8).
// The gesture (ctx.beginGesture) starts when the curve really starts to change (the first move of a drag, the third
// point of a stroke), so a click or a short stroke leaves no empty undo step and no redo behind.
// While a gesture runs the layer draws its own copy of the curve, so the dot follows the hand also when the engine's
// snapshot lags (Threaded mode); the copy goes when the snapshot has caught up.
#pragma once

#include <optional>
#include <vector>

#include "core/curve_edit.h"
#include "plugin/ui/Glow.h"
#include "plugin/ui/UiContext.h"

namespace tt::plugin::ui
{

class CurveLayer final : public UiPart
{
public:
    static constexpr float kHitR = 9.0f;          // the radius of a dot for the mouse (index.html:645)
    static constexpr int kMinStroke = 3;          // a stroke of fewer points is cancelled (index.html:777)

    struct Dot
    {
        CurveId curve;
        int index;
        bool operator== (const Dot&) const = default;
    };

    explicit CurveLayer (UiContext&);

    bool handleKey (const juce::KeyPress&) override;
    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    // Where the component draws and takes the mouse, in its own coordinates.
    juce::Rectangle<int> zone() const noexcept;

    // The place of a dot in stage px (cx and cy of the page).
    static juce::Point<float> dotPos (const CurvePt&) noexcept;
    // The dot under a point (the selected curve first), nullopt for none (hitDot).
    std::optional<Dot> dotAt (juce::Point<float>) const;
    // The curve whose line is within 9 px above or below a point (nearCurve); nullopt for none.
    std::optional<CurveId> nearCurve (juce::Point<float>) const;
    // The dots of a curve as drawn now (the layer's copy during a gesture, else the snapshot).
    const std::vector<CurvePt>& points (CurveId) const;

    bool dragging() const noexcept { return drag_.has_value(); }
    bool sketching() const noexcept { return sketch_.has_value(); }
    std::optional<Dot> hoverDot() const noexcept { return hover_; }

    static juce::String stepName (int step);      // 1.1.1 (stepName of the page)

private:
    struct DragState
    {
        Dot dot;
        tt::DragState st;
        std::vector<CurvePt> pts;
        bool began = false;
    };
    struct SketchState
    {
        CurveId curve;
        tt::Sketch sketch;
        std::vector<CurvePt> live;
        bool began = false;
    };
    struct Hold
    {
        CurveId curve;
        std::vector<CurvePt> pts;
        int quiet = 0;
    };

    void onSnapshot();
    void dragTo (juce::Point<float> p, bool shift);
    void sketchTo (juce::Point<float> p, bool shift);
    void finish (CurveId, std::vector<CurvePt>);
    void abortLocal();
    void hoverReadout (float x);
    void updateCursor (juce::Point<float> p);
    int stepsNow() const;
    void drawCurve (juce::Graphics&, CurveId, bool sel);
    void drawDots (juce::Graphics&, CurveId, bool sel);

    std::optional<Dot> hover_;
    std::optional<DragState> drag_;
    std::optional<SketchState> sketch_;
    std::optional<Hold> hold_;
    GlowCache glow_ { 12 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CurveLayer)
};

} // namespace tt::plugin::ui
