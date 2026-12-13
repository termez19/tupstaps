// The states of the steps of the lanes (StepLayer): the hover cell with its readout, the steps forced on and off side by side (the
// marks are StageView's), a lane under lock. The demo is already loaded by the tool; the commands are those of the clicks.
#include "tools/ui/UiStates.h"

#include "plugin/ui/StageGeom.h"
#include "plugin/ui/StepLayer.h"
#include "plugin/ui/UiContext.h"

namespace
{
using namespace tt::plugin;
using namespace tt::plugin::ui;

void settle (tt::ui_tool::StateEnv& env)
{
    env.editor.animator().tickForTest (16.0);
}

bool stepOn (const UiSnapshot& s, int lane, int step)
{
    const auto& ln = s.main->pat.lanes[static_cast<std::size_t> (lane)];
    if (ln.on[static_cast<std::size_t> (step)] != 0)
        return true;
    for (const auto& h : ln.hits)
        if (h.s == step)
            return true;
    return false;
}

// The first step of a lane that is off (want false) or on (want true) after the step `from`.
int firstStep (const UiSnapshot& s, int lane, bool want, int from = 0)
{
    for (int k = from; k < s.main->pat.steps; ++k)
        if (stepOn (s, lane, k) == want)
            return k;
    return from;
}

void click (UiContext& ctx, int lane, int step)
{
    ctx.post (cmd::StepClick { lane, step, false });
}

// The pointer over a cell of the hats: the wash, the outline, the tick under the lanes and the line of the readout.
void setupHover (tt::ui_tool::StateEnv& env)
{
    UiContext& ctx = env.editor.context();
    const int lane = 2, step = firstStep (ctx.snap(), lane, false, 6);
    env.editor.stepLayer().setHover (stage::Cell { lane, step, false });
    ctx.setReadout (env.editor.stepLayer().readoutFor (lane, step));
    settle (env);
}

// The hover over a step that is forced on: "yours: on" and the way back.
void setupHoverForced (tt::ui_tool::StateEnv& env)
{
    UiContext& ctx = env.editor.context();
    const int lane = 1, step = firstStep (ctx.snap(), lane, false, 4);
    click (ctx, lane, step);
    env.editor.stepLayer().setHover (stage::Cell { lane, step, false });
    ctx.setReadout (env.editor.stepLayer().readoutFor (lane, step));
    settle (env);
}

// A step forced on (an empty one) and one forced off (a played one) in the same lane, and the same in the kick lane.
void setupForced (tt::ui_tool::StateEnv& env)
{
    UiContext& ctx = env.editor.context();
    for (const int lane : { 0, 2 })
    {
        click (ctx, lane, firstStep (ctx.snap(), lane, false, 3));
        click (ctx, lane, firstStep (ctx.snap(), lane, true, 8));
    }
    settle (env);
}

// The lane tones locked, and a step forced in it.
void setupLocked (tt::ui_tool::StateEnv& env)
{
    UiContext& ctx = env.editor.context();
    click (ctx, 3, firstStep (ctx.snap(), 3, false, 2));
    ctx.post (cmd::SetLaneParam { 3, LaneParam::lock, 1.0 });
    ctx.say ("tones: locked, the dice leave it alone");
    settle (env);
}

const tt::ui_tool::Registrar kStates[] = {
    { "steps-hover", setupHover },
    { "steps-hover-forced", setupHoverForced },
    { "steps-forced", setupForced },
    { "steps-locked", setupLocked },
};
} // namespace
