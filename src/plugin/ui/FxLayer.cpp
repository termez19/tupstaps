#include "plugin/ui/FxLayer.h"

#include <algorithm>
#include <cmath>

#include "core/pattern.h"
#include "plugin/ui/LaneGlyphs.h"
#include "plugin/ui/MotionPrefs.h"
#include "plugin/ui/Playhead.h"
#include "plugin/ui/StageGeom.h"
#include "plugin/ui/StageView.h"
#include "plugin/ui/Theme.h"

namespace tt::plugin::ui
{
namespace sg = tt::plugin::ui::stage;
namespace
{
    constexpr std::uint32_t kFxSeed = 0x7a5f1e3du;   // fixed, so the snapshots of the tool repeat (as Editor::kFxSeed in Badoom)
    constexpr double kPicEveryMs = 250.0;            // the picture of the stage is taken again at most this often
    constexpr double kBlurDown = 6.0;                // the blurred ghost is the picture shrunk this many times and stretched back

    bool sameR (const RSet* a, const RSet* b) noexcept
    {
        if (a == nullptr || b == nullptr)
            return a == b;
        for (std::size_t l = 0; l < a->size(); ++l)
            if (! ((*a)[l].k == (*b)[l].k))
                return false;
        return true;
    }

    bool differs (double a, double b) noexcept { return std::abs (a - b) > 1e-9; }

    float flashSize (const float gain, const float u) noexcept
    {
        return 14.0f + 30.0f * gain * (1.0f - u * 0.5f);   // :935
    }
}

FxLayer::FxLayer (UiContext& c) : UiPart (c), rng_ (kFxSeed)
{
    setInterceptsMouseClicks (false, false);   // the mouse goes through to what is under it
    parts_.reserve (fxlogic::kMaxParticles);
    ctx.animator.addOnFrame (this);
    subs += ctx.onSnapshot.connect ([this] { onNewSnapshot(); });
    subs += ctx.onPlaying.connect ([this] (bool on) { setPlaying (on); });
    subs += ctx.onStrokePoint.connect ([this] (juce::Point<float> p, juce::Colour hue) { sparkle (p, hue); });

    const auto& snap = ctx.snap();   // what is there already: the next snapshot is compared with it
    lastHadMain_ = snap.current() != nullptr;
    lastR_ = snap.R;
    lastSource_ = snap.sourceName;
    lastStyle_ = snap.S.style;
    lastKit_ = snap.S.kit;
    lastSnd_ = snap.S.snd;
    if (ctx.playing())
        setPlaying (true);
}

FxLayer::~FxLayer()
{
    stopTimer();
    ctx.animator.want (this, false);
    ctx.animator.removeOnFrame (this);
    if (shaking_)
        ctx.setStageShift ({});
}

bool FxLayer::handleKey (const juce::KeyPress&)
{
    return false;
}

juce::Rectangle<int> FxLayer::zone() const noexcept
{
    return getLocalBounds();
}

// ---- snapshots: morph and rain ---------------------------------------------------------------------------------

void FxLayer::onNewSnapshot()
{
    const auto& snap = ctx.snap();
    const tt::Products* cur = snap.current();
    const bool hasMain = cur != nullptr;

    if (hasMain && lastHadMain_)
    {
        const bool newSource = snap.sourceName != lastSource_;   // a file or a demo was loaded (a re-cut is not a new source)
        bool snd = false;
        {
            int changed = 0;
            for (std::size_t l = 0; l < lastSnd_.size(); ++l)
            {
                const auto& a = lastSnd_[l];
                const auto& b = snap.S.snd[l];
                changed += (differs (a.pitch, b.pitch) || differs (a.decay, b.decay) || differs (a.tone, b.tone) || differs (a.space, b.space)) ? 1 : 0;
            }
            snd = changed >= 2;   // a sound dice moves every lane; a slider moves one
        }
        // Dice, style, a child taken, a new source (:1223, 1414, 1463-1478, 1508). A drag (a gesture) is not a morph.
        const bool morph = newSource || ! sameR (lastR_.get(), snap.R.get()) || snap.S.style != lastStyle_
                           || (! snap.inGesture && (snd || snap.S.kit != lastKit_));
        if (morph)
            startMorph (ctx.animator.nowMs());
        if (newSource)
            startRain (*cur);
    }
    else if (hasMain && ! lastHadMain_ && snap.sourceName != lastSource_)
        startRain (*cur);   // the first source: the lanes blink, no old picture to fade

    lastHadMain_ = hasMain;
    lastR_ = snap.R;
    lastSource_ = snap.sourceName;
    lastStyle_ = snap.S.style;
    lastKit_ = snap.S.kit;
    lastSnd_ = snap.S.snd;
    picDue_ = true;
    updateWants();
    repaint();   // the stage repaints; the layer takes the picture of it after that (capture)
}

void FxLayer::startMorph (double nowMs)
{
    if (! pic_.isValid())
        return;   // no picture was taken yet: nothing to fade, the sweep is the morph
    ghost_ = pic_;
    ghostBlur_ = {};
    ghostOn_ = true;
    ghostStartMs_ = nowMs;
    if (! motionReduced())
    {
        scanOn_ = true;
        scanT_ = 0.0f;
    }
}

// rain: each lane that got hits blinks once in the playhead column (:880-887)
void FxLayer::startRain (const tt::Products& V)
{
    if (motionReduced())
        return;
    const double x = fxlogic::rainX (ctx.playing(), prevT_, V.pat.dur);
    for (int l = 0; l < tt::kLanes; ++l)
    {
        const auto ul = static_cast<std::size_t> (l);
        if (! V.pools[ul].empty() && ! V.pat.lanes[ul].hits.empty())
            flashes_.push_back ({ static_cast<float> (x), static_cast<float> (sg::laneMidY (l)),
                                  static_cast<float> (fxlogic::rainDelay (l)), 0.3f, 0.5f, laneColour (l) });
    }
}

float FxLayer::ghostU (double nowMs) const noexcept
{
    return easeOut (static_cast<float> (std::clamp ((nowMs - ghostStartMs_) / fxlogic::kGhostMs, 0.0, 1.0)));
}

float FxLayer::ghostAlphaForTest() const noexcept
{
    if (! ghostOn_)
        return 0.0f;
    const double now = ctx.animator.nowMs();
    return fxlogic::ghostAt (now - ghostStartMs_, ghostU (now), motionReduced()).alpha;
}

// ---- the stroke ---------------------------------------------------------------------------------------------------

void FxLayer::sparkle (juce::Point<float> p, juce::Colour hue)
{
    if (motionReduced())
        return;
    for (int i = 0; i < 2; ++i)   // :865-869
    {
        fxlogic::PartSpec s;
        s.x = p.x;
        s.y = p.y;
        s.vx = (rng_.next() - 0.5f) * 60;
        s.vy = (rng_.next() - 0.5f) * 60;
        s.life = 0.35f + rng_.next() * 0.2f;
        s.size = 3 + rng_.next() * 3;
        s.drag = 3;
        addPart (s, hue);
    }
    updateWants();
}

// ---- the playhead ----------------------------------------------------------------------------------------------------

void FxLayer::setPlaying (bool on)
{
    if (! on)
    {
        prevT_ = -1.0;
        lastProducts_ = nullptr;
        headX_ = -1.0f;
    }
    updateWants();
    repaint();
}

void FxLayer::scanHits (double nowMs)
{
    const auto& snap = ctx.snap();
    const tt::Products* V = snap.current();
    if (! ctx.playing() || V == nullptr)
    {
        prevT_ = -1.0;
        headX_ = -1.0f;
        lastProducts_ = nullptr;
        return;
    }
    const auto& view = ctx.engine.playView();
    const float x = Playhead::xFor (view.phase.load (std::memory_order_relaxed), view.lagSeconds.load (std::memory_order_relaxed), V->pat.dur);
    headX_ = x;
    const double dur = V->pat.dur;
    if (! (dur > 0.0))
        return;
    const double t = sg::xToLoop (x) * dur;
    const bool back = fxlogic::isBackStep (prevT_, t, dur);
    if (prevT_ >= 0.0 && lastProducts_ == V && ! back)
        for (const auto& ref : fxlogic::firedHits (V->pat, fxlogic::lanesPlaying (snap.S, V->pools), prevT_, t))
            fire (snap, *V, ref.lane, V->pat.lanes[static_cast<std::size_t> (ref.lane)].hits[static_cast<std::size_t> (ref.index)], nowMs);
    if (! back)
        prevT_ = t;
    lastProducts_ = V;
}

void FxLayer::addPart (const fxlogic::PartSpec& s, juce::Colour hue)
{
    if (static_cast<int> (parts_.size()) >= fxlogic::kMaxParticles)
        return;
    parts_.push_back ({ s.x, s.y, s.vx, s.vy, 0.0f, s.life, s.size, s.drag, s.soft, hue });
}

// trigger() of the page (:824-854)
void FxLayer::fire (const UiSnapshot& snap, const tt::Products& V, int lane, const tt::Hit& h, double nowMs)
{
    ++fired_;
    const bool reduced = motionReduced();
    const auto hue = laneColour (lane);
    fxlogic::HitIn in;
    in.lane = lane;
    in.x = sg::hitMid (h, V.pat);
    in.gain = h.gain;
    in.roll = h.roll;
    in.sub = h.sub;
    in.rate = h.rate;
    in.pitchSemis = snap.S.snd[static_cast<std::size_t> (lane)].pitch;
    if (h.slice >= 0 && snap.slices != nullptr && static_cast<std::size_t> (h.slice) < snap.slices->size())
        in.f0 = (*snap.slices)[static_cast<std::size_t> (h.slice)].feat.f0;

    const auto fx = fxlogic::hitFx (in, reduced, rng_);
    flashes_.push_back ({ fx.flash.x, fx.flash.y, 0.0f, fx.flash.life, fx.flash.gain, hue });
    if (fx.hasBeam)
        beams_.push_back ({ fx.beam.x, 0.0f, fx.beam.life, fx.beam.alpha, hue });
    if (fx.late || reduced)
        return;

    ctx.emitHit (lane, static_cast<float> (std::clamp (h.gain, 0.0, 1.0)));   // MixPanel (the row pops) and Logo (tups)
    const double th = tt::thump (h, lane, snap.S, *snap.slices);
    if (const auto s = fxlogic::shakeDecide (shakeState_, th, V.pat.sd, nowMs))
    {
        shake_ = *s;
        shakeStartMs_ = nowMs;
        shaking_ = true;
    }
    for (int i = 0; i < fx.nParts; ++i)
        addPart (fx.parts[static_cast<std::size_t> (i)], hue);
    if (fx.hasTick)
        ticks_.push_back ({ fx.tick.x, fx.tick.y, 0.0f, fx.tick.life, fx.tick.width, hue });
}

// ---- frames -------------------------------------------------------------------------------------------------------

void FxLayer::step (float dt)
{
    const auto age = [dt] (auto& v)
    {
        for (std::size_t i = v.size(); i-- > 0;)
        {
            v[i].t += dt;
            if (v[i].t >= v[i].life)
                v.erase (v.begin() + static_cast<std::ptrdiff_t> (i));
        }
    };
    age (beams_);
    age (flashes_);
    age (ticks_);
    for (std::size_t i = parts_.size(); i-- > 0;)
    {
        auto& p = parts_[i];
        p.t += dt;
        if (p.t >= p.life)
        {
            parts_.erase (parts_.begin() + static_cast<std::ptrdiff_t> (i));
            continue;
        }
        const float k = std::max (0.0f, 1.0f - p.drag * dt);
        p.vx *= k;
        p.vy *= k;
        p.x += p.vx * dt;
        p.y += p.vy * dt;
    }
    if (scanOn_)
    {
        scanT_ += dt;
        if (scanT_ >= static_cast<float> (fxlogic::kScanLife))
            scanOn_ = false;
    }
}

void FxLayer::endShake()
{
    shaking_ = false;
    ctx.setStageShift ({});
}

void FxLayer::updateShake (double nowMs)
{
    if (! shaking_)
        return;
    const double el = nowMs - shakeStartMs_;
    if (el >= shake_.durMs || motionReduced())
    {
        endShake();
        return;
    }
    const auto off = fxlogic::shakeOffsetAt (shake_.amp, easeOut (static_cast<float> (el / shake_.durMs)));   // 'ease-out' over the run (:862)
    ctx.setStageShift ({ static_cast<float> (off.x), static_cast<float> (off.y) });
}

void FxLayer::onFrame (double nowMs)
{
    const float dt = haveFrame_ ? static_cast<float> (std::clamp ((nowMs - lastFrameMs_) / 1000.0, 0.0, 0.05)) : 0.0f;
    lastFrameMs_ = nowMs;
    haveFrame_ = true;

    if (motionReduced())
    {
        parts_.clear();   // nothing that moves for its own sake; the flashes and beams stay
        ticks_.clear();
        scanOn_ = false;
    }

    scanHits (nowMs);
    step (dt);
    updateShake (nowMs);
    if (ghostOn_ && nowMs - ghostStartMs_ >= fxlogic::kGhostMs)
        ghostOn_ = false;

    flushRects();
    updateWants();
}

bool FxLayer::alive() const noexcept
{
    return ! parts_.empty() || ! flashes_.empty() || ! beams_.empty() || ! ticks_.empty() || scanOn_ || ghostOn_ || shaking_;
}

void FxLayer::updateWants()
{
    const bool on = ctx.playing() || alive();
    if (on == wanted_)
        return;
    wanted_ = on;
    ctx.animator.want (this, on);
    if (! on)
    {
        haveFrame_ = false;
        flushRects();   // the last frame is gone: the old places are cleared
    }
}

// ---- the dirty places ---------------------------------------------------------------------------------------------

void FxLayer::collectRects (std::vector<juce::Rectangle<int>>& out) const
{
    const auto add = [&out] (float x, float y, float w, float h)
    {
        out.push_back (juce::Rectangle<float> (x - 1.0f, y - 1.0f, w + 2.0f, h + 2.0f).getSmallestIntegerContainer());
    };
    if (ghostOn_)
        out.push_back (zone());
    if (headX_ >= 0.0f)
        add (headX_ - 34.0f, static_cast<float> (sg::WY0 - 10), 68.0f, static_cast<float> (sg::WY1 - sg::WY0 + 20));
    for (const auto& b : beams_)
        add (b.x - 9.0f, static_cast<float> (sg::WY0), 18.0f, static_cast<float> (sg::WY1 - sg::WY0));
    for (const auto& f : flashes_)
        if (f.t >= 0.0f)
        {
            const float s = flashSize (f.gain, 1.0f - f.t / f.life);
            add (f.x - s / 2, f.y - s / 2, s, s);
        }
    for (const auto& k : ticks_)
        add (k.x - k.width / 2, k.y - 0.5f, k.width, 1.0f);
    for (const auto& p : parts_)
        add (p.x - p.size / 2, p.y - p.size / 2, p.size, p.size);
    if (scanOn_)
    {
        const auto s = fxlogic::scanAt (scanT_ / fxlogic::kScanLife);
        add (static_cast<float> (s.x) - 30.0f, static_cast<float> (sg::WY0 - 20), 60.0f, static_cast<float> (sg::LAST - sg::WY0 + 20));
    }
}

// Repaints where something was and where it is now (never the whole stage, except under the ghost).
void FxLayer::flushRects()
{
    std::vector<juce::Rectangle<int>> now;
    collectRects (now);
    for (const auto& r : prevRects_)
        repaint (r);
    for (const auto& r : now)
        repaint (r);
    prevRects_ = std::move (now);
}

void FxLayer::timerCallback()
{
    stopTimer();
    repaint();   // a picture of the stage is due and was held back (capture)
}

// ---- the picture of the stage --------------------------------------------------------------------------------------

juce::Component* FxLayer::findStage()
{
    if (stage_ == nullptr)
        if (auto* parent = getParentComponent())
            for (auto* c : parent->getChildren())
                if (dynamic_cast<StageView*> (c) != nullptr)
                {
                    stage_ = c;
                    break;
                }
    return stage_.getComponent();
}

// The page fades the old picture of the stage (cvBase). The picture is not there any more once the stage paints the
// new snapshot, so the layer keeps a copy of it, taken right after the stage painted a snapshot (here, painted after it)
// and at most every 250 ms (a slider drag makes many snapshots).
void FxLayer::capture (float scale, double nowMs)
{
    if (! picDue_ || ghostOn_)
        return;
    if (pic_.isValid() && nowMs - picMs_ < kPicEveryMs)
    {
        startTimerHz (4);   // paint again a little later, when the picture is allowed
        return;
    }
    auto* stage = findStage();
    if (stage == nullptr)
        return;
    pic_ = stage->createComponentSnapshot (stage->getLocalBounds(), true, scale);
    picBytes_.set (pic_.isValid() ? static_cast<std::size_t> (pic_.getWidth()) * static_cast<std::size_t> (pic_.getHeight()) * 4 : 0);
    picMs_ = nowMs;
    picDue_ = false;
}

// ---- paint -----------------------------------------------------------------------------------------------------------

void FxLayer::paint (juce::Graphics& g)
{
    const double now = ctx.animator.nowMs();
    const float scale = std::max (0.01f, g.getInternalContext().getPhysicalPixelScaleFactor());
    capture (scale, now);

    g.reduceClipRegion (1, 1, static_cast<int> (sg::SW) - 2, static_cast<int> (sg::SH) - 2);   // clip to the frame (:924)

    if (ghostOn_ && ghost_.isValid())
    {
        const auto gh = fxlogic::ghostAt (now - ghostStartMs_, ghostU (now), motionReduced());
        const juce::Rectangle<float> dest (0.0f, 0.0f, static_cast<float> (sg::SW), static_cast<float> (sg::SH));
        if (gh.blur > 0.0f && ghostBlur_.isNull())   // blur(8px): the picture shrunk and stretched back is as soft
            ghostBlur_ = ghost_.rescaled (std::max (1, static_cast<int> (ghost_.getWidth() / kBlurDown)),
                                          std::max (1, static_cast<int> (ghost_.getHeight() / kBlurDown)), juce::Graphics::highResamplingQuality);
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.setOpacity (gh.alpha * (1.0f - gh.blur));
        g.drawImage (ghost_, dest);
        if (gh.blur > 0.0f && ghostBlur_.isValid())
        {
            g.setOpacity (gh.alpha * gh.blur);
            g.drawImage (ghostBlur_, dest);
        }
    }

    if (headX_ >= 0.0f)   // the soft glow round the playhead (:922)
        sprites_.draw (g, accent::play, { headX_ - 34.0f, static_cast<float> (sg::WY0 - 10), 68.0f, static_cast<float> (sg::WY1 - sg::WY0 + 20) },
                       fxlogic::kPlayheadGlowAlpha);

    for (const auto& b : beams_)
    {
        const float u = 1.0f - b.t / b.life;
        sprites_.draw (g, b.hue, { b.x - 9.0f, static_cast<float> (sg::WY0), 18.0f, static_cast<float> (sg::WY1 - sg::WY0) }, b.alpha * u * u);
    }
    for (const auto& f : flashes_)
    {
        if (f.t < 0.0f)
            continue;
        const float u = 1.0f - f.t / f.life, s = flashSize (f.gain, u);
        sprites_.draw (g, f.hue, { f.x - s / 2, f.y - s / 2, s, s }, u);
    }
    for (const auto& k : ticks_)
    {
        const float u = 1.0f - k.t / k.life;
        g.setColour (k.hue.withAlpha (0.75f * u * u));
        g.fillRect (juce::Rectangle<float> (k.x - k.width / 2, k.y - 0.5f, k.width, 1.0f));
    }
    for (const auto& p : parts_)
    {
        if (p.t < 0.0f)
            continue;
        const float u = 1.0f - p.t / p.life;
        sprites_.draw (g, p.hue, { p.x - p.size / 2, p.y - p.size / 2, p.size, p.size }, (p.soft ? 0.22f : 0.9f) * u);
    }
    if (scanOn_)   // the light sweep of a morph (:939-941)
    {
        const auto s = fxlogic::scanAt (scanT_ / fxlogic::kScanLife);
        sprites_.draw (g, grey::t1, { static_cast<float> (s.x) - 30.0f, static_cast<float> (sg::WY0 - 20), 60.0f, static_cast<float> (sg::LAST - sg::WY0 + 20) }, s.alpha);
    }
}

// ---- for tests -------------------------------------------------------------------------------------------------------

FxLayer::Stats FxLayer::statsForTest() const noexcept
{
    Stats s;
    s.particles = static_cast<int> (parts_.size());
    s.flashes = static_cast<int> (flashes_.size());
    s.beams = static_cast<int> (beams_.size());
    s.ticks = static_cast<int> (ticks_.size());
    s.scan = scanOn_;
    s.ghost = ghostOn_;
    s.shaking = shaking_;
    return s;
}

std::vector<FxLayer::PartInfo> FxLayer::particlesForTest() const
{
    std::vector<PartInfo> out;
    for (const auto& p : parts_)
        out.push_back ({ p.x, p.y, p.size, p.soft });
    return out;
}

} // namespace tt::plugin::ui
