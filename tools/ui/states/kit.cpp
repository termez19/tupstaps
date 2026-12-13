// The state of the kit panel (PanelKit): open, with a favourite and a skipped slice; the mouse rests on a third one. The demo is already
// loaded by the tool; the flags are set with the commands of the clicks.
#include "tools/ui/UiStates.h"

#include "plugin/ui/PanelHost.h"
#include "plugin/ui/PanelKit.h"
#include "plugin/ui/UiContext.h"

namespace
{
using namespace tt::plugin;
using namespace tt::plugin::ui;

void open (tt::ui_tool::StateEnv& env)
{
    env.editor.context().setPanel (PanelId::kit);
    for (int i = 0; i < 12; ++i)
        env.editor.animator().tickForTest (16.0);
}

PanelKit& kit (tt::ui_tool::StateEnv& env)
{
    return static_cast<PanelKit&> (env.editor.panelHost().panel (PanelId::kit));
}

void setupKit (tt::ui_tool::StateEnv& env)
{
    open (env);
}

// A favourite in the first lane with slices, a skipped one in the next, the mouse on the second mini of the third lane.
void setupKitFlags (tt::ui_tool::StateEnv& env)
{
    UiContext& ctx = env.editor.context();
    int placed = 0;
    for (int l = 0; l < 5 && placed < 2; ++l)
    {
        const auto row = kit (env).bestOfLane (l);
        if (row.size() < 2)
            continue;
        ctx.post (cmd::SliceFlag { row[1], placed == 0 ? SliceAction::fav : SliceAction::off });
        ++placed;
    }
    open (env);
    for (int l = 4; l >= 0; --l)
        if (kit (env).bestOfLane (l).size() >= 2)
        {
            kit (env).setHover (PanelKit::MiniRef { l, 0, kit (env).bestOfLane (l)[0] });
            break;
        }
}

const tt::ui_tool::Registrar kStates[] = {
    { "kit-panel", setupKit },
    { "kit-panel-flags", setupKitFlags },
};
} // namespace
