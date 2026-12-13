#include "plugin/ui/UiContext.h"

#include <algorithm>
#include <cmath>

#include "plugin/ui/Theme.h"

namespace tt::plugin::ui
{

const char* panelName (PanelId p) noexcept
{
    switch (p)
    {
        case PanelId::source: return "source";
        case PanelId::kit:    return "kit";
        case PanelId::groove: return "groove";
        case PanelId::feel:   return "feel";
        case PanelId::sound:  return "sound";
        case PanelId::dirt:   return "dirt";
    }
    return "";
}

// ICONS[].c (index.html:1061-1072).
juce::Colour panelColour (PanelId p) noexcept
{
    switch (p)
    {
        case PanelId::source: return juce::Colour (0xff00ffa2);
        case PanelId::kit:    return juce::Colour (0xff4aa3ff);
        case PanelId::groove: return juce::Colour (0xff7dff00);
        case PanelId::feel:   return juce::Colour (0xffffe600);
        case PanelId::sound:  return juce::Colour (0xffff2bb5);
        case PanelId::dirt:   return juce::Colour (0xffff9000);
    }
    return grey::t1;
}

// CUR (index.html:261).
juce::Colour curveColour (CurveId c) noexcept
{
    switch (c)
    {
        case CurveId::density: return juce::Colour (0xff7dff00);
        case CurveId::offbeat: return juce::Colour (0xffff2bb5);
        case CurveId::repeat:  return juce::Colour (0xff4aa3ff);
    }
    return grey::t1;
}

const char* curveName (CurveId c) noexcept
{
    switch (c)
    {
        case CurveId::density: return "density";
        case CurveId::offbeat: return "offbeat";
        case CurveId::repeat:  return "repeat";
    }
    return "";
}

// The curve is x(t), y(t) with the ends (0, 0) and (1, 1); t for the given x by bisection (x(t) grows with t when
// x1 and x2 are inside 0..1, as CSS demands).
float cubicBezierEase (float x1, float y1, float x2, float y2, float x) noexcept
{
    if (x <= 0.0f) return 0.0f;
    if (x >= 1.0f) return 1.0f;
    const auto at = [] (float a, float b, float t)
    {
        const float u = 1.0f - t;
        return 3.0f * u * u * t * a + 3.0f * u * t * t * b + t * t * t;
    };
    float lo = 0.0f, hi = 1.0f;
    for (int i = 0; i < 24; ++i)
    {
        const float mid = 0.5f * (lo + hi);
        if (at (x1, x2, mid) < x)
            lo = mid;
        else
            hi = mid;
    }
    return at (y1, y2, 0.5f * (lo + hi));
}

UiContext::UiContext (EngineApi& e, Animator& a)
    : engine (e), animator (a), snap_ (e.snapshot())
{
    jassert (snap_ != nullptr);
    messageId_ = snap_->messageId;   // a message older than the editor is not shown
    playing_ = engine.playView().playing.load (std::memory_order_relaxed);
}

void UiContext::setSnapshot (std::shared_ptr<const UiSnapshot> s)
{
    if (s == nullptr)
        return;
    snap_ = std::move (s);
    const bool newMessage = snap_->messageId != messageId_;
    messageId_ = snap_->messageId;
    onSnapshot.emit();
    if (newMessage && ! snap_->message.empty())
        onMessage.emit (juce::String::fromUTF8 (snap_->message.c_str()));
    pollPlaying();
}

void UiContext::setScale (float scale)
{
    if (std::abs (scale - scale_) < 1.0e-6f)
        return;
    scale_ = scale;
    onScale.emit (scale_);
}

void UiContext::setCurve (CurveId c)
{
    if (ui_.curve == c) return;
    ui_.curve = c;
    changed (UiChange::curve);
}

void UiContext::setPanel (PanelId p)
{
    if (ui_.panel == p) return;
    ui_.panel = p;
    changed (UiChange::panel);
}

void UiContext::setSoundLane (int lane)
{
    lane = std::clamp (lane, 0, 4);
    if (ui_.soundLane == lane) return;
    ui_.soundLane = lane;
    changed (UiChange::soundLane);
}

void UiContext::setSnap (std::string snap)
{
    if (ui_.snap == snap) return;
    ui_.snap = std::move (snap);
    changed (UiChange::snap);
}

void UiContext::setHelpOpen (bool on)
{
    if (ui_.helpOpen == on) return;
    ui_.helpOpen = on;
    changed (UiChange::help);
}

void UiContext::setExportOpen (bool on)
{
    if (ui_.exportOpen == on) return;
    ui_.exportOpen = on;
    changed (UiChange::exportOpen);
}

void UiContext::beginGesture()
{
    if (gesture_) return;
    gesture_ = true;
    engine.beginGesture();
}

void UiContext::endGesture()
{
    if (! gesture_) return;
    gesture_ = false;
    engine.endGesture();
}

void UiContext::cancelGesture()
{
    if (! gesture_) return;
    gesture_ = false;
    engine.cancelGesture();
}

void UiContext::say (const juce::String& text)
{
    onMessage.emit (text);
}

void UiContext::setReadout (RichText text)
{
    readout_ = std::move (text);
    onReadout.emit();
}

void UiContext::setStageShift (juce::Point<float> shift)
{
    if (shift == shift_) return;
    shift_ = shift;
    onStageShift.emit (shift_);
}

void UiContext::pollPlaying()
{
    const bool now = engine.playView().playing.load (std::memory_order_relaxed);
    if (now == playing_) return;
    playing_ = now;
    onPlaying.emit (playing_);
}

void paintStub (juce::Graphics& g, juce::Rectangle<int> zone, const char* name, juce::Justification place)
{
    g.setColour (grey::line);
    g.drawRect (zone, 1);
    g.setColour (grey::t3);
    g.setFont (mono (10.0f));
    g.drawText (name, zone.reduced (5, 4), place, false);
}

} // namespace tt::plugin::ui
