// FxLogic: the pure parts of the hit effects (proto/index.html:804-946) - which hits fired between two phases, what one
// hit draws (by lane), when the stage shakes, how the morph and the scan move. No JUCE, no state of the layer: FxLayer
// (the drawing, the particles, the clock) calls these and the tests call them without a window.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "core/types.h"

namespace tt::plugin::ui::fxlogic
{

inline constexpr int kMaxParticles = 450;     // the page's part() limit (:823)
inline constexpr double kShakeMin = 0.3;      // SHAKE_MIN (:857): the least thump that shakes the stage
inline constexpr int kGhostMs = 420;          // the old picture fades out (:876)
inline constexpr double kScanLife = 0.38;     // the light sweep of a morph, seconds (:877)
inline constexpr float kPlayheadGlowAlpha = 0.16f;   // the soft glow round the playhead (:922)

// A small deterministic generator (mulberry32) in place of Math.random: the same seed gives the same frames.
class Rng
{
public:
    explicit Rng (std::uint32_t seed = 0x7a5f1e3du) noexcept : s_ (seed) {}
    float next() noexcept;   // 0 <= x < 1
    void seed (std::uint32_t s) noexcept { s_ = s; }

private:
    std::uint32_t s_;
};

// ---- which hits fired -----------------------------------------------------------------------------------------

struct HitRef
{
    int lane = 0;
    int index = 0;   // the place in pattern.lanes[lane].hits
    bool operator== (const HitRef&) const = default;
};

// The time of a hit inside the loop, 0 <= t < dur (:906).
double hitTime (double t, double dur) noexcept;

// The playhead stepped back a little (the output lag is known a moment after the start): that is not the wrap of the
// loop, nothing new was passed (:900-902). prevT < 0 = no earlier phase.
bool isBackStep (double prevT, double t, double dur) noexcept;

// Does lane l sound: not muted and has a pool (:906).
std::array<bool, tt::kLanes> lanesPlaying (const tt::State&, const tt::Pools& pools) noexcept;

// The hits the playhead passed from prevT to t (seconds in the loop): ht in (prevT, t], and over the wrap ht > prevT or
// ht <= t (:906-911). Nothing for a first frame (prevT < 0), a step back, a muted lane or a hit with no slice. In the order
// of the page: by lane, then by hit.
std::vector<HitRef> firedHits (const tt::Pattern&, const std::array<bool, tt::kLanes>& playing, double prevT, double t);

// What prevT becomes after the frame: a step back keeps it (:913).
double nextPrev (double prevT, double t, bool back) noexcept;

// ---- what one hit draws ---------------------------------------------------------------------------------------

// The later notes of a hat roll and the triplet notes between the 16th lines get a small flash only (:826).
bool isLateNote (int roll, int sub) noexcept;

struct PartSpec
{
    float x = 0, y = 0, vx = 0, vy = 0;   // stage px and px/s
    float life = 0;                       // seconds
    float size = 0;                       // px of the sprite
    float drag = 0;
    bool soft = false;                    // the haze: alpha 0.22 instead of 0.9
};
struct FlashSpec
{
    float x = 0, y = 0, life = 0, gain = 0;
};
struct BeamSpec
{
    float x = 0, life = 0, alpha = 0;
};
struct TickSpec
{
    float x = 0, y = 0, life = 0, width = 0;
};

// Everything one hit gives. tups 6 dust, taps 5 sparks, percs 3 sparks that hop up, tones a thin tick, texture 2 hazes.
struct HitFx
{
    bool late = false;                   // only the small flash and up to one spark
    FlashSpec flash;
    bool hasBeam = false;
    BeamSpec beam;
    std::array<PartSpec, 6> parts {};
    int nParts = 0;
    bool hasTick = false;
    TickSpec tick;
};

struct HitIn
{
    int lane = 0;          // 0 tups, 1 taps, 2 percs, 3 tones, 4 texture
    double x = 0;          // the column of the hit (StageGeom hitMid)
    double gain = 1;       // the hit's gain, clamped here to 0..1
    int roll = 0, sub = 0;
    double f0 = 0;         // the slice's pitch (0 = unknown, 440 is taken)
    double rate = 1;       // the hit's rate
    double pitchSemis = 0; // S.snd[lane].pitch
};

// The height of the tick of a tone in its row, 0 (110 Hz) .. 1 (1760 Hz) (:848-849).
double tickLevel (double f0, double rate, double pitchSemis) noexcept;

// The effect of a hit. reduced (motion reduced): no particles and no tick, the flash and the beam stay (:829, :835).
// Draws random numbers in the order of the page.
HitFx hitFx (const HitIn&, bool reduced, Rng&);

// ---- the shake ------------------------------------------------------------------------------------------------

struct ShakeState
{
    double t = -1e9;   // ms of the last shake
    double v = 0;      // its thump
};
struct Shake
{
    double amp = 0;    // px
    double durMs = 0;
};

// shake(v, sd) of the page (:858-864): a thump under SHAKE_MIN does not shake; right after a shake (a step and a half,
// at least 160 ms) only a clearly stronger hit (1.3 times) shakes again. Updates the state when it shakes.
std::optional<Shake> shakeDecide (ShakeState&, double thump, double stepSeconds, double nowMs) noexcept;

// The offset of the stage at the eased progress u (0..1) of a shake: three keyframes (a, -0.6a), (-0.7a, 0.4a), none
// (:862). The easing (ease-out) is applied to the whole run by the caller.
struct Offset
{
    double x = 0, y = 0;
};
Offset shakeOffsetAt (double amp, double easedU) noexcept;

// ---- morph, rain, scan ----------------------------------------------------------------------------------------

// The old picture over the new one: its opacity and the share of the blurred copy (blur(8px) at the end, :875).
struct Ghost
{
    float alpha = 0;
    float blur = 0;   // 0..1
};
// ms since the morph, easedU = the ease-out of ms / 420. Reduced motion: a plain fade, no blur.
Ghost ghostAt (double ms, double easedU, bool reduced) noexcept;

// The light sweep: x of its centre and its opacity at u = t / life (:871-878, :939-941). x runs from TL to TR, quick first.
struct Scan
{
    double x = 0;
    float alpha = 0;
};
Scan scanAt (double u) noexcept;

// Where the new-sound blink stands: the playhead column while playing, the left edge when stopped (:882).
double rainX (bool playing, double prevT, double dur) noexcept;
// The blink of lane l is later by l * 0.04 s (:885): its age starts below zero.
inline double rainDelay (int lane) noexcept { return -lane * 0.04; }

} // namespace tt::plugin::ui::fxlogic
