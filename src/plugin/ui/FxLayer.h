// FxLayer: the effects of the hits over the stage (dust, sparks, beams, the morph). It sends ctx.emitHit and ctx.setStageShift and listens to ctx.onStrokePoint and ctx.onPlaying.
// Prototype: proto/index.html:804-946. The logic (which hits fired, what one hit draws, the shake rules) is in FxLogic.
// Bounds (set once by Editor): the whole stage 1240x392 (local px = the px of StageGeom.h), over the playhead, no mouse.
//
// What it does, in the page's words:
//  - every hit lights up in its own column and its own lane row, right at the playhead: a flash and a beam, and by lane
//    dust (tups), sparks (taps), sparks that hop up (percs), a thin tick at the pitch (tones), two hazes (texture);
//  - a hit that thumps (tt::thump >= 0.3) shakes the stage through ctx.setStageShift;
//  - a new beat (dice, style, a child taken, a new source) fades the old picture out under the new one, blurred, with a
//    light sweep over it; a new source also blinks every lane that got hits in the playhead column (rain);
//  - the curve stroke sparkles (ctx.onStrokePoint);
//  - reduced motion: no particles, ticks and shake, no blur and sweep; the flashes and the beams stay, the morph is a fade.
// Frames come from the Animator only while the loop plays or something is still alive.
#pragma once

#include <cstddef>
#include <vector>

#include "plugin/ui/FxLogic.h"
#include "plugin/ui/Glow.h"
#include "plugin/ui/Sprites.h"
#include "plugin/ui/UiContext.h"

namespace tt::plugin::ui
{

class FxLayer final : public UiPart, private Animator::Subscriber, private juce::Timer
{
public:
    explicit FxLayer (UiContext&);
    ~FxLayer() override;

    bool handleKey (const juce::KeyPress&) override;
    void paint (juce::Graphics&) override;
    // No hitTest() here: the layer takes no mouse (setInterceptsMouseClicks), and an own hitTest() would undo that.

    // Where the component draws, in its own coordinates.
    juce::Rectangle<int> zone() const noexcept;

    // ---- for tests ----
    struct Stats
    {
        int particles = 0, flashes = 0, beams = 0, ticks = 0;
        bool scan = false, ghost = false, shaking = false;
    };
    Stats statsForTest() const noexcept;
    struct PartInfo
    {
        float x, y, size;
        bool soft;
    };
    std::vector<PartInfo> particlesForTest() const;
    int firedForTest() const noexcept { return fired_; }          // hits that fired since the start
    float ghostAlphaForTest() const noexcept;                     // 0 = no ghost
    bool hasPictureForTest() const noexcept { return pic_.isValid(); }

private:
    struct Part
    {
        float x, y, vx, vy, t, life, size, drag;
        bool soft;
        juce::Colour hue;
    };
    struct Flash
    {
        float x, y, t, life, gain;
        juce::Colour hue;
    };
    struct Beam
    {
        float x, t, life, alpha;
        juce::Colour hue;
    };
    struct Tick
    {
        float x, y, t, life, width;
        juce::Colour hue;
    };

    void onFrame (double nowMs) override;
    void timerCallback() override;

    void onNewSnapshot();
    void setPlaying (bool on);
    void sparkle (juce::Point<float> p, juce::Colour hue);

    void scanHits (double nowMs);
    void fire (const UiSnapshot&, const tt::Products&, int lane, const tt::Hit&, double nowMs);
    void addPart (const fxlogic::PartSpec&, juce::Colour hue);
    void step (float dt);
    void updateShake (double nowMs);
    void endShake();

    void startMorph (double nowMs);
    void startRain (const tt::Products&);
    void capture (float scale, double nowMs);
    juce::Component* findStage();

    bool alive() const noexcept;
    void updateWants();
    void collectRects (std::vector<juce::Rectangle<int>>& out) const;
    void flushRects();
    float ghostU (double nowMs) const noexcept;

    // the effects
    std::vector<Part> parts_;
    std::vector<Flash> flashes_;
    std::vector<Beam> beams_;
    std::vector<Tick> ticks_;
    bool scanOn_ = false;
    float scanT_ = 0.0f;
    fxlogic::Rng rng_;
    Sprites sprites_;
    int fired_ = 0;

    // the playhead, as the page's fx.prevT / fx.pat
    double prevT_ = -1.0;
    const tt::Products* lastProducts_ = nullptr;
    float headX_ = -1.0f;
    double lastFrameMs_ = 0.0;
    bool haveFrame_ = false;
    bool wanted_ = false;

    // the shake
    fxlogic::ShakeState shakeState_;
    bool shaking_ = false;
    double shakeStartMs_ = 0.0;
    fxlogic::Shake shake_;

    // the morph: the picture of the stage (StageView) as it was at the last snapshot, and the old one fading out
    juce::Component::SafePointer<juce::Component> stage_;
    juce::Image pic_, ghost_, ghostBlur_;
    CacheBytesToken picBytes_;
    bool picDue_ = true;
    double picMs_ = -1e9;
    bool ghostOn_ = false;
    double ghostStartMs_ = 0.0;

    // what the last snapshot was, to know what changed
    bool lastHadMain_ = false;
    std::shared_ptr<const RSet> lastR_;   // the engine copies R into every snapshot: compared by value
    std::string lastSource_;
    std::string lastStyle_;
    std::array<std::vector<int>, tt::kLanes> lastKit_;
    std::array<tt::Snd, tt::kLanes> lastSnd_ {};

    std::vector<juce::Rectangle<int>> prevRects_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FxLayer)
};

} // namespace tt::plugin::ui
