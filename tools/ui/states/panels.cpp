// The states of the four settings panels: groove (the plain one and with the style drill), feel (plain, and with the tempo led by
// a host at 200 bpm: the number says 200, the fill stands at the end), sound (the first lane and percs), dirt. The engine is the
// editor's Inline one with the demo; the time is moved with tickForTest.
#include "tools/ui/UiStates.h"

#include "plugin/ui/PanelHost.h"
#include "plugin/ui/UiContext.h"

namespace
{
using namespace tt::plugin;
using namespace tt::plugin::ui;

void open (tt::ui_tool::StateEnv& env, PanelId id)
{
    env.editor.context().setPanel (id);
    for (int i = 0; i < 12; ++i)
        env.editor.animator().tickForTest (16.0);
}

void setupGroove (tt::ui_tool::StateEnv& env)
{
    open (env, PanelId::groove);
}

// The style drill: the genre trap, its three styles, the curves of the style.
void setupGrooveDrill (tt::ui_tool::StateEnv& env)
{
    env.editor.context().post (cmd::SetStyle { "drill" });
    open (env, PanelId::groove);
}

// Each genre picked by a click (SetGenre): the chosen genre and style chips must glow in green, never vanish.
void setupGrooveGenre (tt::ui_tool::StateEnv& env, const char* genre)
{
    env.editor.context().post (cmd::SetGenre { genre });
    open (env, PanelId::groove);
}
void setupGrooveTrap (tt::ui_tool::StateEnv& env) { setupGrooveGenre (env, "trap"); }
void setupGrooveBoomBap (tt::ui_tool::StateEnv& env) { setupGrooveGenre (env, "boom bap"); }
void setupGrooveEdm (tt::ui_tool::StateEnv& env) { setupGrooveGenre (env, "edm"); }

void setupFeel (tt::ui_tool::StateEnv& env)
{
    open (env, PanelId::feel);
}

// The host leads at 200 bpm (above the 60..180 of the slider): the row only shows it, the tempo chips are dim.
void setupFeelHost (tt::ui_tool::StateEnv& env)
{
    env.editor.context().post (cmd::SetHostTempo { 200.0 });
    open (env, PanelId::feel);
}

void setupSound (tt::ui_tool::StateEnv& env)
{
    open (env, PanelId::sound);
}

// The lane percs: the chips and the four sliders in its yellow; a little of each so the fills show.
void setupSoundPercs (tt::ui_tool::StateEnv& env)
{
    UiContext& ctx = env.editor.context();
    ctx.post (cmd::SetSnd { 2, SndParam::pitch, 3.0 });
    ctx.post (cmd::SetSnd { 2, SndParam::decay, 0.55 });
    ctx.post (cmd::SetSnd { 2, SndParam::tone, 0.4 });
    ctx.post (cmd::SetSnd { 2, SndParam::space, 0.3 });
    ctx.setSoundLane (2);
    open (env, PanelId::sound);
}

void setupDirt (tt::ui_tool::StateEnv& env)
{
    UiContext& ctx = env.editor.context();
    ctx.post (cmd::SetParam { Param::dirtAmt, 0.4 });
    ctx.post (cmd::SetDirtChar { "fold" });
    open (env, PanelId::dirt);
}

const tt::ui_tool::Registrar kStates[] = {
    { "settings-groove", setupGroove },
    { "settings-groove-drill", setupGrooveDrill },
    { "settings-groove-trap", setupGrooveTrap },
    { "settings-groove-boombap", setupGrooveBoomBap },
    { "settings-groove-edm", setupGrooveEdm },
    { "settings-feel", setupFeel },
    { "settings-feel-host200", setupFeelHost },
    { "settings-sound", setupSound },
    { "settings-sound-percs", setupSoundPercs },
    { "settings-dirt", setupDirt },
};
} // namespace
