// The states of the hit effects (FxLayer, proto/index.html:804-946): the frame at the moment a hit of each lane
// sounds (a flash and a beam in its column, dust / sparks / a tick / hazes in its row), the same with reduced motion
// (flashes and beams only), a new beat in the middle of the morph (the old picture fading under the new one, the light
// sweep) and the same morph with reduced motion (a plain fade). The demo is loaded by the tool, the clock is manual.
#include "tools/ui/UiStates.h"

#include <cmath>

#include "plugin/ui/FxLayer.h"
#include "plugin/ui/FxLogic.h"
#include "plugin/ui/MotionPrefs.h"
#include "plugin/ui/StageGeom.h"
#include "plugin/ui/UiContext.h"

namespace
{
using namespace tt::plugin;
using namespace tt::plugin::ui;
namespace sg = tt::plugin::ui::stage;

void frames (tt::ui_tool::StateEnv& env, double ms)
{
    for (double t = 0.0; t < ms; t += 16.0)
        env.editor.animator().tickForTest (16.0);
}

void playAt (tt::ui_tool::StateEnv& env, double seconds)
{
    UiContext& ctx = env.editor.context();
    auto& view = ctx.engine.playView();
    view.lagSeconds.store (0.0f);
    view.phase.store (static_cast<float> (seconds / ctx.snap().current()->pat.dur));
    if (! view.playing.load())
    {
        view.playing.store (true);
        ctx.pollPlaying();
    }
}

// The time of a plain hit of the lane (no roll, no triplet note) that no other lane plays at the same moment, so the
// frame shows one effect; -1 when the beat has none.
double loneHit (const tt::Products& V, int lane)
{
    const auto& pat = V.pat;
    const auto& hits = pat.lanes[static_cast<std::size_t> (lane)].hits;
    for (const auto& h : hits)
    {
        if (h.slice < 0 || h.roll != 0 || h.sub != 0)
            continue;
        const double ht = fxlogic::hitTime (h.t, pat.dur);
        if (ht < 0.2 || ht > pat.dur - 0.2)
            continue;
        bool alone = true;
        for (int l = 0; l < tt::kLanes; ++l)
            for (const auto& o : pat.lanes[static_cast<std::size_t> (l)].hits)
                if (&o != &h && std::abs (fxlogic::hitTime (o.t, pat.dur) - ht) < 0.15)
                    alone = false;
        if (alone)
            return ht;
    }
    return -1.0;
}

// The playhead runs over the hit and the frame is taken 48 ms later.
void hitFrame (tt::ui_tool::StateEnv& env, int lane)
{
    const double t = loneHit (*env.editor.context().snap().current(), lane);
    if (t < 0.0)
        return;
    playAt (env, t - 0.01);
    frames (env, 16.0);
    playAt (env, t + 0.005);
    frames (env, 48.0);
}

void setupTups (tt::ui_tool::StateEnv& env)    { hitFrame (env, 0); }
void setupTaps (tt::ui_tool::StateEnv& env)    { hitFrame (env, 1); }
void setupPercs (tt::ui_tool::StateEnv& env)   { hitFrame (env, 2); }
void setupTones (tt::ui_tool::StateEnv& env)   { hitFrame (env, 3); }
void setupTexture (tt::ui_tool::StateEnv& env) { hitFrame (env, 4); }

// The same frames with reduced motion: the flash and the beam, no particles and no tick.
void setupTupsReduced (tt::ui_tool::StateEnv& env)
{
    setMotionReducedForTest (true);
    hitFrame (env, 0);
}

void setupTonesReduced (tt::ui_tool::StateEnv& env)
{
    setMotionReducedForTest (true);
    hitFrame (env, 3);
}

// A new beat: the layer has seen the old picture once, then the groove dice, and the frame is in the middle of the fade.
void shootMorph (tt::ui_tool::StateEnv& env)
{
    juce::Image seen (juce::Image::ARGB, static_cast<int> (sg::SW), static_cast<int> (sg::SH), true);
    juce::Graphics g (seen);
    env.editor.fxLayer().paintEntireComponent (g, false);   // the layer takes the picture of the stage
    env.editor.animator().tickForTest (300.0);
    env.editor.context().post (cmd::Dice { DiceKind::groove });
    frames (env, 200.0);
}

void setupMorph (tt::ui_tool::StateEnv& env)
{
    shootMorph (env);
}

void setupMorphReduced (tt::ui_tool::StateEnv& env)
{
    setMotionReducedForTest (true);
    shootMorph (env);
}

} // namespace

TT_UI_STATE (fx_tups, setupTups);
TT_UI_STATE (fx_taps, setupTaps);
TT_UI_STATE (fx_percs, setupPercs);
TT_UI_STATE (fx_tones, setupTones);
TT_UI_STATE (fx_texture, setupTexture);
TT_UI_STATE (fx_tups_reduced, setupTupsReduced);
TT_UI_STATE (fx_tones_reduced, setupTonesReduced);
TT_UI_STATE (fx_morph, setupMorph);
TT_UI_STATE (fx_morph_reduced, setupMorphReduced);
