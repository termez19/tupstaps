// Tables of the prototype (proto/dsp.js): styles, hat figures, constants.
// The data lives in tables_gen.cpp, which tools/gen-tables.mjs writes from proto/dsp.js. Do not edit it by hand.
// Only std and core/types.h here, no JUCE. CurvePt is the one of core/types.h and the lane names are kLaneNameViews,
// so that tables.h and types.h can be included together (kLanes there is the number of lanes and kAcc a key
// of RKey, so the accent table is kAccTable).
#pragma once

#include <array>
#include <string>
#include <string_view>
#include <vector>

#include "core/types.h"

namespace tt {

// number of lanes: tups, taps, percs, tones, texture (dsp.js:7)
inline constexpr int kNumLanes = 5;
// steps in a bar of 16ths (the width of StyleDef::base)
inline constexpr int kBaseSteps = 16;

// a point of a drawn curve is CurvePt of core/types.h (dsp.js:C(), curves of STYLES)

struct StyleCurves {
    std::vector<CurvePt> density;
    std::vector<CurvePt> offbeat;
    std::vector<CurvePt> repeat;
};

// one variant of the kick and snare skeleton: strings of 16, 32 or 64 steps (x anchor, o ghost, . free)
struct SkelVariant {
    std::string tups;
    std::string taps;
};

// a style (dsp.js:338-469). loose has no skel. swingGrid is not in STYLES: the prototype takes 16 when a style
// does not say (index.html:1447 `info.swingGrid || 16`), so it is 16 for every style.
struct StyleDef {
    std::string name;
    std::string genre;
    std::array<double, 2> bpm;
    double swing;
    int swingGrid;
    std::vector<SkelVariant> skel;
    std::array<std::array<double, kBaseSteps>, kNumLanes> base;   // by lane, B() already divided by 10
    StyleCurves curves;
    std::vector<std::string> hats;   // names of figures, 'free' means no figure
    double rolls;
};

// a roll slot of a hat figure (dsp.js:489 ro() and :490 into())
//   fixed (ro): `to` is empty, `at` = the first step of the cycle
//   aimed (into): `to` = "snare" or "bar", `at` is 0 and not used
// p: the chance. A plain number is a list of one; a list cycles over the targets (dsp.js:767)
struct RollDef {
    std::string to;
    int at;
    int len;
    int n;
    std::vector<double> p;
    std::array<double, 2> vel;
    std::array<double, 2> pit;

    bool isInto() const { return !to.empty(); }
};

// a part of a hat line on another grid (dsp.js:488 tr())
struct GridSeg {
    int at;
    int len;
    std::string pat;
    bool hasPit;                 // false: pit was null
    std::array<double, 2> pit;   // semitones from the first note to the last
};

// a hat figure (dsp.js:491-526)
struct HatDef {
    std::string name;
    std::string line;   // 16, 32 or 64 steps of x a o g .
    int cyc;            // dsp.js:764 `fig.cyc || 16`
    std::vector<RollDef> rolls;
    std::vector<GridSeg> grid;
};

// a demo source (dsp.js:978)
struct DemoDef {
    std::string name;
    int seed;
    std::array<double, kNumLanes> w;   // by lane
};

// the weight of a hat line letter (dsp.js:487 ACC)
struct AccEntry {
    char c;
    double w;
};

// tables from tables_gen.cpp
const std::vector<StyleDef>& styles();   // in the order of Object.keys(STYLES)
const std::vector<HatDef>& hats();       // in the order of declaration, without 'free'
const std::vector<std::string>& genres();   // dsp.js:470 GENRES, 'free' first
const std::vector<DemoDef>& demos();     // dsp.js:978 DEMOS
const StyleCurves& sourceCurves();       // dsp.js:528 SOURCE_CURVES

extern const std::array<std::string_view, kNumLanes> kLaneNameViews;   // dsp.js:7 LANES
extern const std::array<std::string_view, kNumLanes> kHue;     // dsp.js:8 HUE, by lane
extern const std::array<std::string_view, kNumLanes> kBlurb;   // dsp.js:9 BLURB, by lane
extern const std::array<std::string_view, kNumLanes> kHint;    // dsp.js:15 HINT, by lane
extern const std::array<AccEntry, 4> kAccTable;                     // dsp.js:487 ACC
extern const std::array<std::array<double, 2>, kNumLanes> kLen;   // dsp.js:645 LEN, ms [min, max] by lane
extern const std::array<double, 9> kLowF;                      // dsp.js:152 LOWF, Hz
extern const std::array<std::string_view, 12> kNoteNames;      // dsp.js:1105 NOTE_NAMES
extern const std::array<std::string_view, 4> kSnaps;           // dsp.js:623 SNAPS
extern const std::array<std::vector<int>, kNumLanes> kGm;      // dsp.js:1107 GM, notes by lane
extern const std::string_view kSource;                         // dsp.js:527 SOURCE, a style name

// the weight of a hat line letter, 0 for an unknown letter
inline double accOf(char c) {
    for (const AccEntry& e : kAccTable)
        if (e.c == c) return e.w;
    return 0.0;
}

// a style by name, nullptr if there is none (the source itself is not in the table)
inline const StyleDef* findStyle(std::string_view name) {
    for (const StyleDef& s : styles())
        if (s.name == name) return &s;
    return nullptr;
}

// a hat figure by name, nullptr for 'free' and for an unknown name
inline const HatDef* findHat(std::string_view name) {
    for (const HatDef& h : hats())
        if (h.name == name) return &h;
    return nullptr;
}

}   // namespace tt
