// The export popover: open over the stage (the fade of 140 ms is over), the mouse over the stems tile (the hint shows the file
// of a click), a tile being dragged out (the tint of .xi.drag), and the popover with no source (tiles off, "drop a sound first").
// The no-source state puts the snapshot of an engine that never got a source into the context; the editor's own engine has the demo.
#include "tools/ui/UiStates.h"

#include "plugin/ExportService.h"
#include "plugin/engine/Engine.h"
#include "plugin/ui/ExportPopover.h"
#include "plugin/ui/UiContext.h"

namespace
{
using namespace tt::plugin::ui;

void openPopover (tt::ui_tool::StateEnv& env)
{
    env.editor.context().setExportOpen (true);
    for (int i = 0; i < 12; ++i)   // 192 ms: the fade (140 ms) is over
        env.editor.animator().tickForTest (16.0);
}

void setupOpen (tt::ui_tool::StateEnv& env)
{
    openPopover (env);
}

void setupHover (tt::ui_tool::StateEnv& env)
{
    openPopover (env);
    env.editor.exportPopover().hover (1);
}

// The files are made, the system takes the drag (here a stand-in that says yes and never ends it).
void setupDrag (tt::ui_tool::StateEnv& env)
{
    openPopover (env);
    auto& pop = env.editor.exportPopover();
    pop.hover (2);
    // The files go to a temporary folder, never ~/Music.
    const auto parent = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("zz_tt_ui_exports");
    parent.deleteRecursively();
    tt::plugin::ExportService::setDefaultParentForTest (parent);
    tt::plugin::ExportService::setDragOutForTest ([] (const juce::StringArray&, bool, juce::Component*) { return true; });
    pop.startDrag (2);
    tt::plugin::ExportService::setDragOutForTest ({});
    tt::plugin::ExportService::setDefaultParentForTest ({});
}

void setupEmpty (tt::ui_tool::StateEnv& env)
{
    tt::plugin::Engine bare (tt::plugin::Engine::Mode::Inline, 7);
    env.editor.context().setSnapshot (bare.snapshot());
    openPopover (env);
    env.editor.exportPopover().hover (0);
}

const tt::ui_tool::Registrar kStates[] = {
    { "export-open", setupOpen },
    { "export-hover", setupHover },
    { "export-drag", setupDrag },
    { "export-empty", setupEmpty },
};
} // namespace
