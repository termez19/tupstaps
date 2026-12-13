// The states of the three curves (CurveLayer, Legend): each curve chosen in turn, a hand over a dot, a dot held in a
// drag (the line it is held on, the readout), a stroke in the making, snap on 16th. The demo is already loaded by the
// tool; the mouse is played by hand: a state that leaves the button down shows the gesture as it is.
#include <algorithm>
#include <cmath>

#include "tools/ui/UiStates.h"

#include "core/grid.h"
#include "plugin/ui/CurveLayer.h"
#include "plugin/ui/Legend.h"
#include "plugin/ui/StageGeom.h"
#include "plugin/ui/UiContext.h"

namespace
{
using namespace tt::plugin;
using namespace tt::plugin::ui;

void settle (tt::ui_tool::StateEnv& env)
{
    env.editor.animator().tickForTest (16.0);
}

// The default curves are flat; the states show curves with a few dots, like a hand has made them.
void shape (tt::ui_tool::StateEnv& env)
{
    auto& ctx = env.editor.context();
    ctx.post (cmd::SetCurve { CurveId::density, { { 0, 0.35 }, { 0.25, 0.8 }, { 0.5, 0.55 }, { 0.75, 0.9 }, { 1, 0.6 } } });
    ctx.post (cmd::SetCurve { CurveId::offbeat, { { 0, 0.2 }, { 0.4, 0.2 }, { 0.6, 0.7 }, { 1, 0.7 } } });
    ctx.post (cmd::SetCurve { CurveId::repeat, { { 0, 0.1 }, { 0.5, 0.45 }, { 1, 0.25 } } });
}

// The mouse of one component: builds the events JUCE would send.
struct Hand
{
    explicit Hand (juce::Component& comp) : c (comp) {}
    juce::Component& c;
    juce::Point<float> downPos;
    juce::Time t = juce::Time::getCurrentTime();

    juce::MouseEvent ev (juce::Point<float> p, bool dragged) const
    {
        return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), p, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier),
                                 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, t, downPos, t, 1, dragged);
    }
    void move (juce::Point<float> p) { c.mouseMove (ev (p, false)); }
    void down (juce::Point<float> p) { downPos = p; c.mouseDown (ev (p, false)); }
    void drag (juce::Point<float> p) { c.mouseDrag (ev (p, true)); }
};

// A place in the curve zone that is far from all three curves (for a stroke).
juce::Point<float> emptyPlace (CurveLayer& layer, double fx)
{
    const float x = static_cast<float> (stage::loopToX (fx));
    float bestY = static_cast<float> (stage::WY0), bestD = -1.0f;
    for (float y = static_cast<float> (stage::WY0); y <= static_cast<float> (stage::WY1); y += 2.0f)
    {
        float d = 1.0e9f;
        for (CurveId k : { CurveId::density, CurveId::offbeat, CurveId::repeat })
            d = std::min (d, std::abs (static_cast<float> (stage::valueToY (tt::evalCurve (layer.points (k), fx))) - y));
        if (d > bestD)
        {
            bestD = d;
            bestY = y;
        }
    }
    return { x, bestY };
}

void setupDensity (tt::ui_tool::StateEnv& env)
{
    shape (env);
    env.editor.context().setCurve (CurveId::density);
    settle (env);
}

void setupOffbeat (tt::ui_tool::StateEnv& env)
{
    shape (env);
    env.editor.context().setCurve (CurveId::offbeat);
    settle (env);
}

void setupRepeat (tt::ui_tool::StateEnv& env)
{
    shape (env);
    env.editor.context().setCurve (CurveId::repeat);
    settle (env);
}

// The hand is over a dot of the chosen curve: the ring round it, the readout of the three values.
void setupHover (tt::ui_tool::StateEnv& env)
{
    shape (env);
    auto& layer = env.editor.curveLayer();
    const auto& pts = layer.points (env.editor.context().ui().curve);
    Hand hand (layer);
    hand.move (CurveLayer::dotPos (pts[2]));
    settle (env);
}

// A dot is held and moved on the beat lines: the dotted line under it, the readout of the drag. The button stays down.
void setupDrag (tt::ui_tool::StateEnv& env)
{
    shape (env);
    auto& layer = env.editor.curveLayer();
    const auto& pts = layer.points (env.editor.context().ui().curve);
    const auto from = CurveLayer::dotPos (pts[2]);
    Hand hand (layer);
    hand.down (from);
    for (int i = 1; i <= 4; ++i)
        hand.drag (from + juce::Point<float> (11.0f * static_cast<float> (i), -9.0f * static_cast<float> (i)));
    settle (env);
}

// A stroke of the pen across an empty place, the button still down: the dotted stroke and the curve that follows it.
void setupSketch (tt::ui_tool::StateEnv& env)
{
    shape (env);
    auto& layer = env.editor.curveLayer();
    env.editor.context().setCurve (CurveId::offbeat);
    const auto from = emptyPlace (layer, 0.3);
    Hand hand (layer);
    hand.down (from);
    for (int i = 1; i <= 14; ++i)
    {
        const float u = static_cast<float> (i);
        hand.drag (from + juce::Point<float> (24.0f * u, 14.0f * std::sin (u * 0.7f)));
    }
    settle (env);
}

// The snap chip 16th is lit.
void setupSnap16 (tt::ui_tool::StateEnv& env)
{
    shape (env);
    env.editor.context().setSnap ("16th");
    settle (env);
}

const tt::ui_tool::Registrar kStates[] = {
    { "curves-density", setupDensity },
    { "curves-offbeat", setupOffbeat },
    { "curves-repeat", setupRepeat },
    { "curves-hover-dot", setupHover },
    { "curves-drag-dot", setupDrag },
    { "curves-sketch", setupSketch },
    { "curves-snap-16th", setupSnap16 },
};
} // namespace
