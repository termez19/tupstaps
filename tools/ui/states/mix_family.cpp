// The states of the right panel (mix) and of the family block: as it opens, a lane switched off, a lane under a lock, a
// level in the middle of a drag, a hit that makes a glyph grow, a slot held (its child is on the stage), a slot taken
// and a new litter on its way in. The demo is already loaded by the tool; the time is moved with tickForTest.
#include "tools/ui/UiStates.h"

#include "plugin/ui/FamilyPanel.h"
#include "plugin/ui/MixPanel.h"
#include "plugin/ui/UiContext.h"

namespace
{
using namespace tt::plugin;
using namespace tt::plugin::ui;

void tick (tt::ui_tool::StateEnv& env, int times, double ms = 16.0)
{
    for (int i = 0; i < times; ++i)
        env.editor.animator().tickForTest (ms);
}

// A pointer on one component: the MouseEvents JUCE would send.
struct Pointer
{
    explicit Pointer (juce::Component& comp) : c (comp) {}
    juce::Component& c;
    juce::Point<float> downPos;
    juce::Time t = juce::Time::getCurrentTime();

    juce::MouseEvent ev (juce::Point<float> p, int clicks, bool dragged) const
    {
        return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), p, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier),
                                 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, t, downPos, t, clicks, dragged);
    }
    void down (juce::Point<float> p) { downPos = p; c.mouseDown (ev (p, 1, false)); }
    void drag (juce::Point<float> p) { c.mouseDrag (ev (p, 1, true)); }
    void up (juce::Point<float> p) { c.mouseUp (ev (p, 1, false)); }
    void doubleClick (juce::Point<float> p)
    {
        down (p);
        up (p);
        down (p);
        c.mouseDoubleClick (ev (p, 2, false));
        up (p);
    }
};

void setupNormal (tt::ui_tool::StateEnv& env)
{
    tick (env, 20);   // the litter of the demo is there and at rest
}

// The taps lane switched off: its glyph and name go grey, its stem is grey.
void setupMuted (tt::ui_tool::StateEnv& env)
{
    env.editor.context().post (cmd::SetLaneParam { 1, LaneParam::mute, 1 });
    tick (env, 20);
}

// The percs lane under a lock: the lock is white; the dice leave the lane alone.
void setupLocked (tt::ui_tool::StateEnv& env)
{
    env.editor.context().post (cmd::SetLaneParam { 2, LaneParam::lock, 1 });
    tick (env, 20);
}

// The level of the taps lane in the middle of a drag: -4.5 dB, the mouse still down.
void setupLevelDrag (tt::ui_tool::StateEnv& env)
{
    MixPanel& mix = env.editor.mixPanel();
    Pointer m (mix);
    const auto at = MixPanel::dbRect (1).getCentre();
    m.down (at);
    m.drag (at + juce::Point<float> (-30.0f, 0.0f));
    m.drag (at + juce::Point<float> (-45.0f, 0.0f));
    tick (env, 20);
}

// The mouse over the wave of the tones lane: the handle at its level.
void setupWaveHover (tt::ui_tool::StateEnv& env)
{
    MixPanel& mix = env.editor.mixPanel();
    tick (env, 20);
    mix.mouseMove (Pointer (mix).ev (MixPanel::stemRect (3).getCentre(), 0, false));
    tick (env, 1);
}

// The wave of the tups lane dragged 12 px up: +3.6 dB, the handle went up with it.
void setupWaveDrag (tt::ui_tool::StateEnv& env)
{
    MixPanel& mix = env.editor.mixPanel();
    Pointer m (mix);
    const auto at = MixPanel::stemRect (0).getCentre();
    m.down (at);
    m.drag (at + juce::Point<float> (0.0f, -6.0f));
    m.drag (at + juce::Point<float> (0.0f, -12.0f));
    tick (env, 20);
}

// A tups hit at full volume 48 ms ago: its glyph is big and falling back.
void setupHit (tt::ui_tool::StateEnv& env)
{
    tick (env, 20);
    env.editor.context().emitHit (0, 1.0f);
    env.editor.context().emitHit (1, 0.6f);
    tick (env, 3);
}

// The third slot is held: the child is on the stage and in the mix, the slot has the green outline.
void setupHeld (tt::ui_tool::StateEnv& env)
{
    tick (env, 20);
    FamilyPanel& fam = env.editor.familyPanel();
    Pointer m (fam);
    m.down (FamilyPanel::slotRect (2).getCentre());
    tick (env, 4);
}

// The third slot taken by a double click: it says 'taken', the beat is the child.
void setupTaken (tt::ui_tool::StateEnv& env)
{
    tick (env, 20);
    FamilyPanel& fam = env.editor.familyPanel();
    Pointer m (fam);
    m.doubleClick (FamilyPanel::slotRect (2).getCentre());
    tick (env, 20);
}

// 'new litter' pressed 100 ms ago: the first slots are there, the last ones are on their way.
void setupLitter (tt::ui_tool::StateEnv& env)
{
    tick (env, 20);
    FamilyPanel& fam = env.editor.familyPanel();
    Pointer m (fam);
    m.down (FamilyPanel::litterRect().getCentre());
    m.up (FamilyPanel::litterRect().getCentre());
    tick (env, 1, 100.0);
}

const tt::ui_tool::Registrar kStates[] = {
    { "mix-family-normal", setupNormal },
    { "mix-lane-muted", setupMuted },
    { "mix-lane-locked", setupLocked },
    { "mix-level-drag", setupLevelDrag },
    { "mix-wave-hover", setupWaveHover },
    { "mix-wave-drag", setupWaveDrag },
    { "mix-hit-glyph", setupHit },
    { "family-slot-held", setupHeld },
    { "family-slot-taken", setupTaken },
    { "family-new-litter", setupLitter },
};
} // namespace
