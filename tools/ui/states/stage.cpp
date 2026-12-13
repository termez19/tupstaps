// The states of the stage picture (StageView): the grid, the wave, the five lanes and the shapes of the hits, the axis.
// Styles with their own shapes (boom bap, trap and drill with triplets and rolls), one and four bars, a locked lane,
// a muted lane, forced steps and the hearing of a child of the family. The demo is already loaded by the tool.
#include "tools/ui/UiStates.h"

#include "plugin/ui/UiContext.h"

namespace
{
using namespace tt::plugin;
using namespace tt::plugin::ui;

void settle (tt::ui_tool::StateEnv& env)
{
    env.editor.animator().tickForTest (16.0);
}

void setupBoomBap (tt::ui_tool::StateEnv& env)
{
    env.editor.context().post (cmd::SetStyle { "boom bap" });
    settle (env);
}

void setupTrap (tt::ui_tool::StateEnv& env)
{
    auto& ctx = env.editor.context();
    ctx.post (cmd::SetStyle { "trap" });
    ctx.post (cmd::SetParam { Param::rolls, 0.7 });
    settle (env);
}

// Drill: the hat triplets between the 16th lines and the rolls.
void setupDrill (tt::ui_tool::StateEnv& env)
{
    auto& ctx = env.editor.context();
    ctx.post (cmd::SetStyle { "drill" });
    ctx.post (cmd::SetParam { Param::rolls, 0.9 });
    settle (env);
}

void setupBars1 (tt::ui_tool::StateEnv& env)
{
    env.editor.context().post (cmd::SetParam { Param::bars, 1 });
    settle (env);
}

void setupBars4 (tt::ui_tool::StateEnv& env)
{
    env.editor.context().post (cmd::SetParam { Param::bars, 4 });
    settle (env);
}

// The taps lane under a lock, the tones lane switched off (its name and hits go grey).
void setupLocked (tt::ui_tool::StateEnv& env)
{
    auto& ctx = env.editor.context();
    ctx.post (cmd::SetLaneParam { 1, LaneParam::lock, 1 });
    ctx.post (cmd::SetLaneParam { 3, LaneParam::mute, 1 });
    settle (env);
}

// Forced steps: a click on a step with a hit forces it off (x), on an empty step forces it on ([ ]).
void setupForced (tt::ui_tool::StateEnv& env)
{
    auto& ctx = env.editor.context();
    for (int lane : { 0, 1, 2 })
    {
        const auto& on = ctx.snap().current()->pat.lanes[static_cast<std::size_t> (lane)].on;
        int hit = -1, empty = -1;
        for (int s = 0; s < static_cast<int> (on.size()); ++s)
        {
            if (on[static_cast<std::size_t> (s)] != 0 && hit < 0)
                hit = s;
            if (on[static_cast<std::size_t> (s)] == 0 && empty < 0 && s >= 3)
                empty = s;
        }
        if (hit >= 0)
            ctx.post (cmd::StepClick { lane, hit, false });
        if (empty >= 0)
            ctx.post (cmd::StepClick { lane, empty, false });
    }
    settle (env);
}

// A child of the family is held: its products are on the stage and the axis says so.
void setupHearing (tt::ui_tool::StateEnv& env)
{
    auto& ctx = env.editor.context();
    ctx.post (cmd::NewLitter {});
    ctx.post (cmd::Audition { 2, true });
    settle (env);
}

const tt::ui_tool::Registrar kStates[] = {
    { "stage-boom-bap", setupBoomBap },
    { "stage-trap", setupTrap },
    { "stage-drill", setupDrill },
    { "stage-bars-1", setupBars1 },
    { "stage-bars-4", setupBars4 },
    { "stage-locked-muted", setupLocked },
    { "stage-forced", setupForced },
    { "stage-hearing-child", setupHearing },
};
} // namespace
