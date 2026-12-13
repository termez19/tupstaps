#pragma once

// Editing of the groove curves with the pointer (index.html:667-733, 735-801, 1149-1156), as pure functions over
// vectors of points. x and y are curve units 0..1 (what ix(px) and iy(py) of the page return); pixels and the hit
// tests stay in the UI. The first and the last dot always sit at x = 0 and x = 1.

#include <optional>
#include <string_view>
#include <vector>

#include "core/types.h"

namespace tt
{

inline constexpr std::size_t kMaxCurvePoints = 8;

// index.html:582: the dots land on the lines of the snap unless snap is off or shift is held
inline bool snapOn (std::string_view snap, bool shift) noexcept
{
    return snap != "off" && ! shift;
}

// index.html:667-679: the dot that lies closest to the line between its neighbours goes, until `max` dots are left
std::vector<CurvePt> simplify (std::vector<CurvePt> pts, std::size_t max);

struct Sketch
{
    std::vector<CurvePt> raw;   // the points of the stroke in the order they were taken, the first is the press
    std::vector<CurvePt> orig;  // the curve before the stroke
    bool free = false;          // no snap: !snapOn(snap, shift)
};

// index.html:680-699: the new curve (at most 8 dots), or nullopt where the page returns early (fewer than 2 points).
// On the page a stroke of fewer than 3 points is cancelled at the release: the curve stays sketch.orig (index.html:777).
std::optional<std::vector<CurvePt>> applySketch (const Sketch& sketch, int bars, std::string_view snap);

// index.html:741-742: the state of a drag of dot i
struct DragState
{
    int i = 0;
    double lx = 0, ly = 0;      // the last place of the pointer
    double rx = 0, ry = 0;      // where the dot would be without snap
    bool snapped = false;
};

DragState dragStart (const std::vector<CurvePt>& pts, int i, double x, double y);

// index.html:705-711: one pointer move of a drag. Changes the drag and pts[drag.i]; the end dots move only up and down.
void dragMove (std::vector<CurvePt>& pts, DragState& drag, double x, double y, int bars, std::string_view snap, bool shift);

// index.html:788-790: false = the first and the last dot stay, nothing changes
bool removePoint (std::vector<CurvePt>& pts, int i);

// index.html:793-798: false = 8 dots at most, nothing changes. A dot closer than 0.004 in x to another one is moved
// by 0.005 to the right (0.01 to the left from x >= 0.99) until there is room.
// The loop of steps is cut at a few dozen: a cluster at the right edge sends the prototype's walk back and forth
// for ever, so then the nearest free x on a 0.001 grid is taken (false only if there is none).
bool addPoint (std::vector<CurvePt>& pts, double x, double y, int bars, std::string_view snap, bool shift);

// index.html:795-797: the x where a new dot lands when asked for nx (same walk as addPoint). false = no room.
bool freeX (const std::vector<CurvePt>& pts, double& nx);

// index.html:1149-1156: flat, rise, fall, arc, break, steps. An unknown name gives an empty curve.
std::vector<CurvePt> curveShape (std::string_view name);

} // namespace tt
