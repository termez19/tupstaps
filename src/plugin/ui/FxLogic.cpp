#include "plugin/ui/FxLogic.h"

#include <algorithm>
#include <cmath>

#include "core/jsmath.h"
#include "plugin/ui/StageGeom.h"

namespace tt::plugin::ui::fxlogic
{

float Rng::next() noexcept
{
    s_ += 0x6d2b79f5u;
    std::uint32_t z = s_;
    z = (z ^ (z >> 15)) * (z | 1u);
    z ^= z + (z ^ (z >> 7)) * (z | 61u);
    z ^= z >> 14;
    return static_cast<float> (z) / 4294967296.0f;
}

// ---- which hits fired -----------------------------------------------------------------------------------------

double hitTime (double t, double dur) noexcept
{
    return dur > 0.0 ? std::fmod (std::fmod (t, dur) + dur, dur) : 0.0;   // ((h.t % dur) + dur) % dur (:906)
}

bool isBackStep (double prevT, double t, double dur) noexcept
{
    return prevT >= 0.0 && t < prevT && prevT - t < dur / 2;   // :902
}

std::array<bool, tt::kLanes> lanesPlaying (const tt::State& S, const tt::Pools& pools) noexcept
{
    std::array<bool, tt::kLanes> out {};
    for (std::size_t l = 0; l < out.size(); ++l)
        out[l] = ! S.lanes[l].mute && ! pools[l].empty();
    return out;
}

std::vector<HitRef> firedHits (const tt::Pattern& pat, const std::array<bool, tt::kLanes>& playing, double prevT, double t)
{
    std::vector<HitRef> out;
    const double dur = pat.dur;
    if (prevT < 0.0 || ! (dur > 0.0) || isBackStep (prevT, t, dur))
        return out;
    for (int l = 0; l < tt::kLanes; ++l)
    {
        const auto ul = static_cast<std::size_t> (l);
        if (! playing[ul])
            continue;
        const auto& hits = pat.lanes[ul].hits;
        for (int i = 0; i < static_cast<int> (hits.size()); ++i)
        {
            const auto& h = hits[static_cast<std::size_t> (i)];
            if (h.slice < 0)
                continue;
            const double ht = hitTime (h.t, dur);
            if (prevT <= t ? (ht > prevT && ht <= t) : (ht > prevT || ht <= t))
                out.push_back ({ l, i });
        }
    }
    return out;
}

double nextPrev (double prevT, double t, bool back) noexcept
{
    return back ? prevT : t;
}

// ---- what one hit draws ---------------------------------------------------------------------------------------

bool isLateNote (int roll, int sub) noexcept
{
    return roll > 1 || sub == 2;
}

double tickLevel (double f0, double rate, double pitchSemis) noexcept
{
    const double base = f0 != 0.0 ? f0 : 440.0;   // feat.f0 || 440
    const double f = base * rate * std::pow (2.0, pitchSemis / 12.0);
    return std::clamp (std::log2 (f / 110.0) / 4.0, 0.0, 1.0);
}

HitFx hitFx (const HitIn& in, bool reduced, Rng& rng)
{
    namespace sg = tt::plugin::ui::stage;
    HitFx fx;
    const float x = static_cast<float> (in.x);
    const float ym = static_cast<float> (sg::laneMidY (in.lane));
    const float g = static_cast<float> (std::clamp (in.gain, 0.0, 1.0));
    const auto r = [&rng] { return rng.next(); };

    if (isLateNote (in.roll, in.sub))
    {
        fx.late = true;
        fx.flash = { x, ym, in.sub != 0 ? 0.18f : 0.14f, g * (in.sub != 0 ? 0.85f : 0.7f) };
        if (! reduced && (in.sub != 0 || in.roll % 2 != 0))
        {
            PartSpec p;
            p.x = x;
            p.y = ym - 4;
            p.vx = (r() - 0.5f) * 24;
            p.vy = -(120 + r() * 120);
            p.life = 0.16f;
            p.size = 2;
            p.drag = 1.5f;
            fx.parts[0] = p;
            fx.nParts = 1;
        }
        return fx;
    }

    fx.flash = { x, ym, 0.24f, g };
    fx.hasBeam = true;
    fx.beam = { x, 0.32f, 0.2f + 0.35f * g };
    if (reduced)
        return fx;

    const float half = static_cast<float> (sg::LH / 2 - 3);
    const auto add = [&fx] (const PartSpec& p) { fx.parts[static_cast<std::size_t> (fx.nParts++)] = p; };
    switch (in.lane)
    {
        case 0:   // tups: dust (:832-834)
            for (int i = 0; i < 6; ++i)
            {
                PartSpec p;
                p.x = x + (r() - 0.5f) * 8;
                p.y = ym + (r() - 0.5f) * 2 * half;
                p.vx = (r() - 0.5f) * 14;
                p.vy = (r() - 0.5f) * 10;
                p.life = 0.16f + r() * 0.12f;
                p.size = 3 + r() * 3 * g;
                p.drag = 4;
                add (p);
            }
            break;
        case 1:   // taps: sparks (:836-838)
            for (int i = 0; i < 5; ++i)
            {
                PartSpec p;
                p.x = x + (r() - 0.5f) * 6;
                p.y = ym + (r() - 0.5f) * 2 * half;
                p.vx = (r() - 0.5f) * 28;
                p.vy = (r() - 0.5f) * 12;
                p.life = 0.12f + r() * 0.1f;
                p.size = 2.5f + r() * 2;
                p.drag = 5;
                add (p);
            }
            break;
        case 2:   // percs: sparks that hop up (:839-841)
            for (int i = 0; i < 3; ++i)
            {
                PartSpec p;
                p.x = x + (r() - 0.5f) * 4;
                p.y = ym + 4;
                p.vx = (r() - 0.5f) * 8;
                p.vy = -(35 + r() * 25);
                p.life = 0.12f + r() * 0.06f;
                p.size = 2 + r() * 1.5f;
                p.drag = 2;
                add (p);
            }
            break;
        case 3:   // tones: a thin tick, higher in the row for a higher note (:846-851)
        {
            const double u = tickLevel (in.f0, in.rate, in.pitchSemis);
            fx.hasTick = true;
            fx.tick = { x, static_cast<float> (tt::jsRound (ym + half - 2 * half * u) + 0.5), 0.26f, 9 + 5 * g };
            break;
        }
        default:   // texture: two soft hazes (:851-853)
            for (int i = 0; i < 2; ++i)
            {
                PartSpec p;
                p.x = x + (r() - 0.5f) * 6;
                p.y = ym + (r() - 0.5f) * half;
                p.vx = 0;
                p.vy = -3;
                p.life = 0.24f + r() * 0.1f;
                p.size = 11 + r() * 5;
                p.drag = 0;
                p.soft = true;
                add (p);
            }
            break;
    }
    return fx;
}

// ---- the shake ------------------------------------------------------------------------------------------------

std::optional<Shake> shakeDecide (ShakeState& st, double thump, double stepSeconds, double nowMs) noexcept
{
    if (! (thump >= kShakeMin))
        return std::nullopt;
    if (nowMs - st.t < std::max (160.0, stepSeconds * 1500.0) && thump < st.v * 1.3)
        return std::nullopt;
    st.t = nowMs;
    st.v = thump;
    return Shake { 0.8 + 2.8 * thump, 85.0 + 45.0 * thump };
}

Offset shakeOffsetAt (double a, double u) noexcept
{
    u = std::clamp (u, 0.0, 1.0);
    if (u < 0.5)
    {
        const double k = u * 2;
        return { a + (-0.7 * a - a) * k, -0.6 * a + (0.4 * a + 0.6 * a) * k };
    }
    const double k = (u - 0.5) * 2;
    return { -0.7 * a * (1 - k), 0.4 * a * (1 - k) };
}

// ---- morph, rain, scan ----------------------------------------------------------------------------------------

Ghost ghostAt (double ms, double easedU, bool reduced) noexcept
{
    if (ms >= kGhostMs)
        return {};
    const float u = static_cast<float> (std::clamp (easedU, 0.0, 1.0));
    return { 1.0f - u, reduced ? 0.0f : u };
}

Scan scanAt (double u) noexcept
{
    namespace sg = tt::plugin::ui::stage;
    return { sg::TL + sg::TW * (1 - std::pow (1 - u, 2)), static_cast<float> (0.5 * (1 - u)) };
}

double rainX (bool playing, double prevT, double dur) noexcept
{
    namespace sg = tt::plugin::ui::stage;
    return sg::TL + (playing && prevT >= 0.0 && dur > 0.0 ? prevT / dur : 0.0) * sg::TW;
}

} // namespace tt::plugin::ui::fxlogic
