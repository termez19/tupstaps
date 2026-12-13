// The states of the top line: as it opens, right after a dice (the line, the hot button, the dice icon on its way),
// while it plays, with undo greyed and redo ready, and the help box open. The engine is the editor's Inline one with the
// demo; the time is moved with tickForTest.
#include "tools/ui/UiStates.h"

#include "plugin/ui/TopBar.h"
#include "plugin/ui/UiContext.h"

namespace
{
using namespace tt::plugin::ui;

void tick (tt::ui_tool::StateEnv& env, int times)
{
    for (int i = 0; i < times; ++i)
        env.editor.animator().tickForTest (16.0);
}

// Nothing done yet: undo and redo grey, no line.
void setupNormal (tt::ui_tool::StateEnv& env)
{
    tick (env, 1);
}

// D pressed 112 ms ago: the line is fully there, the dice is hot and half way round, undo is open.
void setupDice (tt::ui_tool::StateEnv& env)
{
    env.editor.topBar().press (TopBar::Btn::dice);
    tick (env, 7);
}

// The loop plays: the play button in its green.
void setupPlay (tt::ui_tool::StateEnv& env)
{
    UiContext& ctx = env.editor.context();
    env.editor.topBar().press (TopBar::Btn::play);
    auto& view = ctx.engine.playView();
    view.lagSeconds.store (0.0f);
    view.phase.store (0.3f);
    view.playing.store (true);
    ctx.pollPlaying();
    tick (env, 1);
}

// A step made and taken back: undo is grey again, redo is ready, the line says undo.
void setupUndoOff (tt::ui_tool::StateEnv& env)
{
    env.editor.topBar().press (TopBar::Btn::kit);
    tick (env, 14);   // the first line and the flash are over
    env.editor.topBar().press (TopBar::Btn::undo);
    tick (env, 8);
}

// The help box over the panels.
void setupHelp (tt::ui_tool::StateEnv& env)
{
    env.editor.context().setHelpOpen (true);
    tick (env, 2);
}

// The mouse over a point of the bar, as JUCE would send it.
void hover (TopBar& bar, juce::Point<int> at)
{
    const auto p = at.toFloat();
    const auto now = juce::Time::getCurrentTime();
    bar.mouseMove (juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), p, juce::ModifierKeys(), 1.0f, 0.0f, 0.0f,
                                     0.0f, 0.0f, &bar, &bar, now, p, now, 0, false));
}

// The mouse over the tempo: bright, with the up and down cue.
void setupTempoHover (tt::ui_tool::StateEnv& env)
{
    tick (env, 1);
    hover (env.editor.topBar(), env.editor.topBar().bpmBounds().getCentre());
    tick (env, 1);
}

// The field to type the tempo in.
void setupTempoEdit (tt::ui_tool::StateEnv& env)
{
    tick (env, 1);
    env.editor.topBar().startBpmEdit();
    tick (env, 1);
}

// In a host at 140 with sync on: the tempo is the host's (green), the switch is lit.
void setupHostSync (tt::ui_tool::StateEnv& env)
{
    env.editor.context().post (tt::plugin::cmd::SetHostTempo { 140.0 });
    tick (env, 1);
}

// Sync switched off: the own tempo, the switch grey.
void setupSyncOff (tt::ui_tool::StateEnv& env)
{
    env.editor.context().post (tt::plugin::cmd::SetHostTempo { 140.0 });
    env.editor.topBar().toggleSync();
    tick (env, 2);
}

const tt::ui_tool::Registrar kStates[] = {
    { "topbar-normal", setupNormal },
    { "topbar-dice", setupDice },
    { "topbar-play", setupPlay },
    { "topbar-undo-off", setupUndoOff },
    { "topbar-help", setupHelp },
    { "topbar-tempo-hover", setupTempoHover },
    { "topbar-tempo-edit", setupTempoEdit },
    { "topbar-host-sync", setupHostSync },
    { "topbar-sync-off", setupSyncOff },
};
} // namespace
