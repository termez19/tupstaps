// The base states of the editor: the frame with the demo loaded, the loop playing, a file dragged over the window
// and each of the six panels open. The engine of the editor is env.editor.context().engine (Inline: a command is
// done before post() returns); the time is moved with env.editor.animator().tickForTest (ms).
#include "tools/ui/UiStates.h"

#include "plugin/ui/PanelGroove.h"
#include "plugin/ui/PanelHost.h"
#include "plugin/ui/UiContext.h"

namespace
{
using namespace tt::plugin::ui;

void setupDefault (tt::ui_tool::StateEnv& env)
{
    env.editor.animator().tickForTest (16.0);
}

// The playhead in the middle of the loop. In the Inline mode nobody plays, so the state writes PlayView by hand.
void setupPlaying (tt::ui_tool::StateEnv& env)
{
    UiContext& ctx = env.editor.context();
    ctx.post (tt::plugin::cmd::Play { true });
    auto& view = ctx.engine.playView();
    view.lagSeconds.store (0.0f);
    view.phase.store (0.5f);
    view.playing.store (true);
    ctx.pollPlaying();
    env.editor.animator().tickForTest (16.0);
}

// A file over the window, a quarter of the way into the breath of the ring.
void setupDrop (tt::ui_tool::StateEnv& env)
{
    env.editor.fileDragEnter (juce::StringArray (juce::String ("/tmp/a sound.wav")), 640, 400);
    env.editor.animator().tickForTest (300.0);
}

// The panel open and its fade-in finished (170 ms).
void openPanel (tt::ui_tool::StateEnv& env, PanelId id)
{
    env.editor.context().setPanel (id);
    for (int i = 0; i < 12; ++i)
        env.editor.animator().tickForTest (16.0);
}

void setupPanelSource (tt::ui_tool::StateEnv& env) { openPanel (env, PanelId::source); }
void setupPanelKit (tt::ui_tool::StateEnv& env) { openPanel (env, PanelId::kit); }
void setupPanelGroove (tt::ui_tool::StateEnv& env) { openPanel (env, PanelId::groove); }
// The groove panel with the genre trap and the list of its seven styles open under the style row.
void setupPanelGrooveStylesOpen (tt::ui_tool::StateEnv& env)
{
    env.editor.context().post (tt::plugin::cmd::SetGenre { "trap" });
    openPanel (env, PanelId::groove);
    static_cast<PanelGroove&> (env.editor.panelHost().panel (PanelId::groove)).setStylesOpen (true);
    env.editor.animator().tickForTest (16.0);
}
void setupPanelFeel (tt::ui_tool::StateEnv& env) { openPanel (env, PanelId::feel); }
void setupPanelSound (tt::ui_tool::StateEnv& env) { openPanel (env, PanelId::sound); }
void setupPanelDirt (tt::ui_tool::StateEnv& env) { openPanel (env, PanelId::dirt); }

// The names have a dash, so the registrars are written out instead of TT_UI_STATE.
const tt::ui_tool::Registrar kStates[] = {
    { "default", setupDefault },
    { "playing", setupPlaying },
    { "drop-overlay", setupDrop },
    { "panel-source", setupPanelSource },
    { "panel-kit", setupPanelKit },
    { "panel-groove", setupPanelGroove },
    { "panel-groove-styles-open", setupPanelGrooveStylesOpen },
    { "panel-feel", setupPanelFeel },
    { "panel-sound", setupPanelSound },
    { "panel-dirt", setupPanelDirt },
};
} // namespace
