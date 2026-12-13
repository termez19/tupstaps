// The geometry of the stage (proto/index.html:424, 521-531, 577-578, 642-649): pure functions, no state, no JUCE.
// Coordinates are logical px of the stage canvas (1240 x 392, its origin is the top-left of the stage at page x20 y48).
//
//   TL..TR   the time axis (the grid). A step is the cell on the RIGHT of its own line: step s covers [TL + s*sw, TL + (s+1)*sw).
//   WY0..WY1 the zone of the wave and of the three curves (a curve value 1 is at WY0, 0 is at WY1).
//   LY0 ...  five lanes, LH px each, under the wave.
//   AXY      the axis line with the numbers of the bars.
#pragma once

#include <algorithm>
#include <cmath>

#include "core/types.h"

namespace tt::plugin::ui::stage
{

inline constexpr double SW = 1240, SH = 392;                // the stage canvas (:424)
inline constexpr double TL = 74, TR = 1222, TW = TR - TL;   // the time axis
inline constexpr double WY0 = 44, WY1 = 236;                // wave and curves
inline constexpr double LY0 = 250, LH = 22, AXY = 376;      // lanes and the axis
inline constexpr int kLaneCount = 5;
inline constexpr double LAST = LY0 + kLaneCount * LH;       // the bottom of the last lane (the page's LAST)

// A hit lives inside the cell of its own step: it starts HIT_IN px after the cell's left line (:521-529).
inline constexpr double HIT_IN = 3;
// The curve hit zone is the curve zone widened by this much up and down (:730, 767, 792).
inline constexpr double CURVE_PAD = 8;

// ---- steps ---------------------------------------------------------------------------------------------------

// Width of one step.
inline double stepWidth (int steps) noexcept { return TW / steps; }

// Left line of step s (the page rounds it for the grid lines, here it is exact).
inline double stepX (int s, int steps) noexcept { return TL + s * stepWidth (steps); }

// ---- hits ----------------------------------------------------------------------------------------------------

// Width of the mark of a hit: a roll note 1.6, a triplet note (sub 2) 2.6, a reversed hit 6, a stutter (rat > 1) 8,
// otherwise 4 (:527).
inline double hitWidth (int roll, int sub, bool rev, int rat) noexcept
{
    return roll != 0 ? 1.6 : sub == 2 ? 2.6 : rev ? 6.0 : rat > 1 ? 8.0 : 4.0;
}

// Left x of a hit (:527-530): step s, real time t inside a pattern whose step lasts sd. It starts HIT_IN px after the
// cell's left line and moves right with its real time (swing, the loose hand, a roll note), never left of that start
// and never out of the cell.
inline double hitX (int s, double t, double sd, int steps, int roll, int sub, bool rev, int rat) noexcept
{
    const double sw = stepWidth (steps), w = hitWidth (roll, sub, rev, rat);
    const double hi = std::max (0.0, sw - HIT_IN - w - 0.5);
    const double v = (t / sd - s) * sw;
    return TL + s * sw + HIT_IN + (v < 0 ? 0 : v > hi ? hi : v);
}

inline double hitWidth (const tt::Hit& h) noexcept { return hitWidth (h.roll, h.sub, h.rev, h.rat); }

inline double hitX (const tt::Hit& h, const tt::Pattern& p) noexcept
{
    return hitX (h.s, h.t, p.sd, p.steps, h.roll, h.sub, h.rev, h.rat);
}

// The middle of the mark for the effects (:531): the page takes 0.8 for a roll note, 1.3 for a triplet note and 2 for
// everything else (also for a reversed hit and a stutter, as the page does).
inline double hitMid (const tt::Hit& h, const tt::Pattern& p) noexcept
{
    return hitX (h, p) + (h.roll != 0 ? 0.8 : h.sub == 2 ? 1.3 : 2.0);
}

// ---- points to cells -----------------------------------------------------------------------------------------

// Step under x, -1 outside the grid (:647-648).
inline int stepAt (double x, int steps) noexcept
{
    const int s = static_cast<int> (std::floor ((x - TL) / TW * steps));
    return s >= 0 && s < steps ? s : -1;
}

// Lane under y, -1 outside the five lanes (:644-645).
inline int laneAt (double y) noexcept
{
    if (y < LY0 || y >= LAST)
        return -1;
    return static_cast<int> (std::floor ((y - LY0) / LH));
}

// Top and middle of lane l.
inline double laneY (int l) noexcept { return LY0 + l * LH; }
inline double laneMidY (int l) noexcept { return laneY (l) + LH / 2; }

// The hover cell: lane and step, or step -1 when x is on the label side (x < TL, the click there locks the lane).
struct Cell
{
    int lane = -1;
    int step = -1;      // -1 with label = true
    bool label = false;
    explicit operator bool() const noexcept { return lane >= 0; }
};

inline Cell cellAt (double x, double y, int steps) noexcept
{
    const int l = laneAt (y);
    if (l < 0)
        return {};
    if (x < TL)
        return { l, -1, true };
    const int s = stepAt (x, steps);
    return s < 0 ? Cell {} : Cell { l, s, false };
}

// ---- time and curves -----------------------------------------------------------------------------------------

// x to the fraction of the loop and back (the curve x, :577-578). The fraction is clamped to 0..1 for a point.
inline double xToLoop (double x) noexcept { return std::clamp ((x - TL) / TW, 0.0, 1.0); }
inline double loopToX (double f) noexcept { return TL + f * TW; }

// y to the curve value (1 at WY0, 0 at WY1), clamped, and back.
inline double yToValue (double y) noexcept { return std::clamp ((WY1 - y) / (WY1 - WY0), 0.0, 1.0); }
inline double valueToY (double v) noexcept { return WY1 - v * (WY1 - WY0); }

// The zone where a pointer draws or hits a curve: x TL..TR, y WY0-8..WY1+8 (:767, 792).
inline bool inCurveZone (double x, double y) noexcept
{
    return y >= WY0 - CURVE_PAD && y <= WY1 + CURVE_PAD && x >= TL && x <= TR;
}

// The zone of the lanes with their labels: x 0..TR, y LY0..LAST.
inline bool inLaneZone (double x, double y) noexcept { return y >= LY0 && y < LAST && x >= 0 && x <= TR; }

} // namespace tt::plugin::ui::stage
