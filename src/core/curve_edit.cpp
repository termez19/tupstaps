#include "core/curve_edit.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "core/grid.h"
#include "core/jsmath.h"

namespace tt
{

namespace
{
    // clamp of index.html:273: v < a ? a : v > b ? b : v
    double clampJs (double v, double a, double b) noexcept
    {
        return v < a ? a : v > b ? b : v;
    }

    // `(d) || 1` of JS: zero and NaN become 1
    double orOne (double d) noexcept
    {
        return (d == 0 || d != d) ? 1.0 : d;
    }

    void sortByX (std::vector<CurvePt>& pts)
    {
        std::stable_sort (pts.begin(), pts.end(), [] (const CurvePt& a, const CurvePt& b) { return a.x < b.x; });
    }
}

// index.html:667-679
std::vector<CurvePt> simplify (std::vector<CurvePt> pts, std::size_t max)
{
    while (pts.size() > max)
    {
        std::size_t bi = 1;
        double bd = std::numeric_limits<double>::infinity();
        for (std::size_t i = 1; i + 1 < pts.size(); ++i)
        {
            const CurvePt& a = pts[i - 1];
            const CurvePt& b = pts[i + 1];
            const double u = (pts[i].x - a.x) / orOne (b.x - a.x);
            const double d = std::fabs (a.y + (b.y - a.y) * u - pts[i].y);
            if (d < bd)
            {
                bd = d;
                bi = i;
            }
        }
        pts.erase (pts.begin() + static_cast<std::ptrdiff_t> (bi));
    }
    return pts;
}

// index.html:680-699
std::optional<std::vector<CurvePt>> applySketch (const Sketch& sketch, int bars, std::string_view snap)
{
    std::vector<CurvePt> raw = sketch.raw;
    sortByX (raw);
    if (raw.size() < 2)
        return std::nullopt;

    double x0 = raw.front().x, x1 = raw.back().x;
    const double su = sketch.free ? 0.0 : snapUnit (bars, snap);
    const double l0 = su != 0 ? jsRound (x0 / su) : 0.0;
    const double l1 = su != 0 ? jsRound (x1 / su) : 0.0;
    if (su != 0)
    {
        x0 = l0 * su;
        x1 = l1 * su;
    }

    std::vector<CurvePt> keep;
    for (const CurvePt& p : sketch.orig)
        if (p.x < x0 - 0.01 || p.x > x1 + 0.01)
            keep.push_back (p);

    const double nd = clampJs (8.0 - static_cast<double> (keep.size()), 2.0, 6.0);
    const int n = static_cast<int> (nd);
    std::vector<double> xs;
    for (int j = 0; j < n; ++j)
    {
        const double dj = j, dn1 = n - 1;
        xs.push_back (su != 0 ? (l0 + jsRound ((l1 - l0) * dj / dn1)) * su : x0 + (x1 - x0) * dj / dn1);
    }

    std::vector<CurvePt> add;
    std::vector<double> seen;  // [...new Set(xs)]: the first of equal values stays
    for (const double x : xs)
    {
        if (std::find (seen.begin(), seen.end(), x) != seen.end())
            continue;
        seen.push_back (x);
        std::size_t k = 0;
        while (k + 1 < raw.size() && raw[k + 1].x < x)
            ++k;
        const CurvePt& a = raw[k];
        const CurvePt& b = raw[std::min (raw.size() - 1, k + 1)];
        const double u = (x - a.x) / orOne (b.x - a.x);
        add.push_back ({ x, clampJs (a.y + (b.y - a.y) * clampJs (u, 0, 1), 0, 1) });
    }

    std::vector<CurvePt> pts = keep;
    pts.insert (pts.end(), add.begin(), add.end());
    sortByX (pts);
    if (pts.front().x > 0)
        pts.insert (pts.begin(), CurvePt { 0, pts.front().y });
    else
        pts.front().x = 0;
    if (pts.back().x < 1)
        pts.push_back ({ 1, pts.back().y });
    else
        pts.back().x = 1;
    return simplify (std::move (pts), kMaxCurvePoints);
}

// index.html:741-742
DragState dragStart (const std::vector<CurvePt>& pts, int i, double x, double y)
{
    const CurvePt& p = pts[static_cast<std::size_t> (i)];
    return { i, x, y, p.x, p.y, false };
}

// index.html:705-711
void dragMove (std::vector<CurvePt>& pts, DragState& drag, double x, double y, int bars, std::string_view snap, bool shift)
{
    const auto i = static_cast<std::size_t> (drag.i);
    CurvePt& p = pts[i];
    const double f = shift ? 0.2 : 1.0;
    const bool inner = drag.i > 0 && i + 1 < pts.size();
    drag.rx = clampJs (drag.rx + (x - drag.lx) * f, 0, 1);
    drag.ry = clampJs (drag.ry + (y - drag.ly) * f, 0, 1);
    drag.lx = x;
    drag.ly = y;
    drag.snapped = inner && snapOn (snap, shift);
    if (inner)
        p.x = clampJs (drag.snapped ? snapX (drag.rx, bars, snap) : drag.rx, pts[i - 1].x + 0.005, pts[i + 1].x - 0.005);
    p.y = drag.ry;
}

// index.html:788-790
bool removePoint (std::vector<CurvePt>& pts, int i)
{
    if (i <= 0 || static_cast<std::size_t> (i) + 1 >= pts.size())
        return false;
    pts.erase (pts.begin() + i);
    return true;
}

// index.html:795-797. The walk of the prototype ends at once in every case but a cluster at the right edge
// (0.98, 0.985, 0.99, 1: 0.985 -> 0.99 -> 0.98 -> 0.985 ...), so it is cut at 40 steps and then the nearest free x
// on a 0.001 grid is taken.
bool freeX (const std::vector<CurvePt>& pts, double& nx)
{
    const auto taken = [&] (double v)
    {
        return std::any_of (pts.begin(), pts.end(), [v] (const CurvePt& q) { return std::fabs (q.x - v) < 0.004; });
    };
    double v = nx;
    for (int i = 0; i < 40; ++i)
    {
        if (! taken (v))
        {
            nx = v;
            return true;
        }
        v += v < 0.99 ? 0.005 : -0.01;
    }
    double best = 0.0;
    double bestDist = std::numeric_limits<double>::infinity();
    for (int k = 0; k <= 1000; ++k)
    {
        const double c = k / 1000.0;
        const double d = std::fabs (c - nx);
        if (d < bestDist && ! taken (c))
        {
            best = c;
            bestDist = d;
        }
    }
    if (! std::isfinite (bestDist))
        return false;
    nx = best;
    return true;
}

// index.html:793-798
bool addPoint (std::vector<CurvePt>& pts, double x, double y, int bars, std::string_view snap, bool shift)
{
    if (pts.size() >= kMaxCurvePoints)
        return false;
    double nx = snapOn (snap, shift) ? snapX (x, bars, snap) : x;
    if (! freeX (pts, nx))
        return false;
    pts.push_back ({ nx, y });
    sortByX (pts);
    return true;
}

// index.html:1149-1156
std::vector<CurvePt> curveShape (std::string_view name)
{
    if (name == "flat")
        return { { 0, .5 }, { 1, .5 } };
    if (name == "rise")
        return { { 0, .15 }, { 1, .9 } };
    if (name == "fall")
        return { { 0, .9 }, { 1, .15 } };
    if (name == "arc")
        return { { 0, .2 }, { .5, .85 }, { 1, .2 } };
    if (name == "break")
        return { { 0, .55 }, { .7, .6 }, { .74, .08 }, { .86, .08 }, { .9, .95 }, { 1, .95 } };
    if (name == "steps")
        return { { 0, .3 }, { .24, .3 }, { .26, .55 }, { .49, .55 }, { .51, .75 }, { .74, .75 }, { .76, .95 }, { 1, .95 } };
    return {};
}

} // namespace tt
