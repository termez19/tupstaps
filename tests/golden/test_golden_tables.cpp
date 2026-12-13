// kind tables (ref/docs/tables.md): the C++ tables of src/core/tables.h (written by tools/gen-tables.mjs) against
// tables.json of the reference: every style, hat figure, demo and constant, exact (no tolerance).
// Not compared, because C++ has no public table for them: BAND, LOWB, GROW (private constants of analysis.cpp,
// checked by the analysis tests) and KIT_HINT (dsp.js:1108, not in tables.h).
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/grid.h"
#include "core/json.h"
#include "core/state_json.h"
#include "core/tables.h"
#include "core/types.h"
#include "support/fixtures_grid.h"
#include "support/golden.h"

namespace g = tt::test::golden;
using tt::json::Value;
using tt::test::grid::Diffs;

namespace
{
    std::string idx (const std::string& at, std::size_t i) { return at + "[" + std::to_string (i) + "]"; }

    void compareNums (Diffs& d, const std::string& at, const Value::Array& items, const double* got, std::size_t n)
    {
        if (items.size() != n)
        {
            d.add (at + ": expected " + std::to_string (items.size()) + " numbers, got " + std::to_string (n));
            return;
        }
        for (std::size_t i = 0; i < n; ++i)
            d.num (idx (at, i), items[i].asNum(), got[i], 0);
    }

    // A list of strings, with the length checked.
    template <class Container>
    void compareStrs (Diffs& d, const std::string& at, const Value::Array& items, const Container& got)
    {
        if (items.size() != got.size())
        {
            d.add (at + ": expected " + std::to_string (items.size()) + " strings, got " + std::to_string (got.size()));
            return;
        }
        std::size_t i = 0;
        for (const auto& s : got)
            d.str (idx (at, i), items[i].asStr(), std::string (s)), ++i;
    }

    // An object keyed by the lane names with one string per lane (HUE, HINT, BLURB).
    void compareLaneStrs (Diffs& d, const std::string& at, const Value& want, const std::array<std::string_view, 5>& got)
    {
        if (want.size() != 5)
            d.add (at + ": expected 5 lanes, got " + std::to_string (want.size()));
        for (std::size_t l = 0; l < 5; ++l)
        {
            const Value* v = want.find (tt::kLaneNames[l]);
            if (v == nullptr)
                d.add (at + "." + tt::kLaneNames[l] + ": missing in the reference");
            else
                d.str (at + "." + tt::kLaneNames[l], v->asStr(), std::string (got[l]));
        }
    }

    void comparePair (Diffs& d, const std::string& at, const Value::Array& want, const std::array<double, 2>& got)
    {
        compareNums (d, at, want, got.data(), 2);
    }

    void compareCurve (Diffs& d, const std::string& at, const Value::Array& items, const std::vector<tt::CurvePt>& got)
    {
        if (items.size() != got.size())
        {
            d.add (at + ": expected " + std::to_string (items.size()) + " points, got " + std::to_string (got.size()));
            return;
        }
        for (std::size_t i = 0; i < got.size(); ++i)
        {
            const auto& pt = items[i].items();   // [x, y]
            d.num (idx (at, i) + ".x", pt.size() == 2 ? pt[0].asNum() : -1e300, got[i].x, 0);
            d.num (idx (at, i) + ".y", pt.size() == 2 ? pt[1].asNum() : -1e300, got[i].y, 0);
        }
    }

    void compareStyleCurves (Diffs& d, const std::string& at, const Value& want, const tt::StyleCurves& got)
    {
        compareCurve (d, at + ".density", want.arr ("density"), got.density);
        compareCurve (d, at + ".offbeat", want.arr ("offbeat"), got.offbeat);
        compareCurve (d, at + ".repeat", want.arr ("repeat"), got.repeat);
    }

    void compareStyle (Diffs& d, const std::string& at, const Value& want, const tt::StyleDef& s)
    {
        d.str (at + ".genre", want.str ("genre"), s.genre);
        comparePair (d, at + ".bpm", want.arr ("bpm"), s.bpm);
        d.num (at + ".swing", want.num ("swing", -1), s.swing, 0);
        d.num (at + ".rolls", want.num ("rolls", -1), s.rolls, 0);
        d.num (at + ".swingGrid", 16, s.swingGrid, 0);   // not in STYLES: the prototype takes 16 (index.html:1447)
        compareStrs (d, at + ".hats", want.arr ("hats"), s.hats);

        const auto& skel = want.arr ("skel");   // absent for loose
        d.num (at + ".skel count", static_cast<double> (skel.size()), static_cast<double> (s.skel.size()), 0);
        for (std::size_t i = 0; i < skel.size() && i < s.skel.size(); ++i)
        {
            d.str (idx (at + ".skel", i) + ".tups", skel[i].items().at (0).asStr(), s.skel[i].tups);
            d.str (idx (at + ".skel", i) + ".taps", skel[i].items().at (1).asStr(), s.skel[i].taps);
        }

        for (std::size_t l = 0; l < 5; ++l)
            compareNums (d, at + ".base." + tt::kLaneNames[l], want.obj ("base").arr (tt::kLaneNames[l]), s.base[l].data(), s.base[l].size());
        compareStyleCurves (d, at + ".curves", want.obj ("curves"), s.curves);
    }

    void compareHat (Diffs& d, const std::string& at, const Value& want, const tt::HatDef& h)
    {
        d.str (at + ".line", want.str ("line"), h.line);
        // cyc is written only when the figure sets it; otherwise the prototype takes 16 (dsp.js:764)
        d.num (at + ".cyc", want.num ("cyc", 16), h.cyc, 0);

        const auto& rolls = want.arr ("rolls");
        d.num (at + ".rolls count", static_cast<double> (rolls.size()), static_cast<double> (h.rolls.size()), 0);
        for (std::size_t i = 0; i < rolls.size() && i < h.rolls.size(); ++i)
        {
            const Value& w = rolls[i];
            const tt::RollDef& r = h.rolls[i];
            const std::string rat = idx (at + ".rolls", i);
            const bool into = w.has ("to");
            d.flag (rat + " is into", into, r.isInto());
            if (into)
                d.str (rat + ".to", w.str ("to"), r.to);
            else
                d.num (rat + ".at", w.num ("at", -1), r.at, 0);
            d.num (rat + ".len", w.num ("len", -1), r.len, 0);
            d.num (rat + ".n", w.num ("n", -1), r.n, 0);
            const Value* p = w.find ("p");   // a number is a list of one
            std::vector<double> wp;
            if (p != nullptr && p->isNumber())
                wp.push_back (p->asNum());
            else if (p != nullptr)
                for (const auto& x : p->items())
                    wp.push_back (x.asNum());
            d.num (rat + ".p count", static_cast<double> (wp.size()), static_cast<double> (r.p.size()), 0);
            for (std::size_t k = 0; k < wp.size() && k < r.p.size(); ++k)
                d.num (idx (rat + ".p", k), wp[k], r.p[k], 0);
            comparePair (d, rat + ".vel", w.arr ("vel"), r.vel);
            comparePair (d, rat + ".pit", w.arr ("pit"), r.pit);
        }

        const auto& grid = want.arr ("grid");   // absent for most figures
        d.num (at + ".grid count", static_cast<double> (grid.size()), static_cast<double> (h.grid.size()), 0);
        for (std::size_t i = 0; i < grid.size() && i < h.grid.size(); ++i)
        {
            const Value& w = grid[i];
            const tt::GridSeg& s = h.grid[i];
            const std::string gat = idx (at + ".grid", i);
            d.num (gat + ".at", w.num ("at", -1), s.at, 0);
            d.num (gat + ".len", w.num ("len", -1), s.len, 0);
            d.str (gat + ".pat", w.str ("pat"), s.pat);
            const Value* pit = w.find ("pit");
            const bool has = pit != nullptr && pit->isArray();
            d.flag (gat + " has pit", has, s.hasPit);
            if (has)
                comparePair (d, gat + ".pit", pit->items(), s.pit);
        }
    }
}

TEST_CASE ("golden tables: styles, hats, demos and constants of tables.h equal tables.json", "[golden][tables]")
{
    const auto cases = g::cases ("tables");
    if (cases.empty())
        SKIP ("no golden cases of kind tables");
    REQUIRE (cases.size() == 1);
    const Value t = g::loadJson (g::goldenDir() / cases[0].obj ("files").str ("tables"));
    const auto& counts = cases[0].obj ("params").obj ("counts");

    Diffs d;
    // counts
    d.num ("styles count", counts.num ("styles"), static_cast<double> (tt::styles().size()), 0);
    d.num ("hats count (without free)", counts.num ("hats") - 1, static_cast<double> (tt::hats().size()), 0);
    d.num ("genres count", counts.num ("genres"), static_cast<double> (tt::genres().size()), 0);
    d.num ("lanes count", counts.num ("lanes"), static_cast<double> (tt::kNumLanes), 0);

    // lanes and their texts
    compareStrs (d, "LANES", t.arr ("LANES"), tt::kLaneNameViews);
    compareLaneStrs (d, "HUE", t.obj ("HUE"), tt::kHue);
    compareLaneStrs (d, "HINT", t.obj ("HINT"), tt::kHint);
    compareLaneStrs (d, "BLURB", t.obj ("BLURB"), tt::kBlurb);
    compareStrs (d, "GENRES", t.arr ("GENRES"), tt::genres());
    d.str ("SOURCE", t.str ("SOURCE"), std::string (tt::kSource));

    // styles: names in the order of Object.keys(STYLES), then each one
    {
        std::vector<std::string> names;
        for (const tt::StyleDef& s : tt::styles())
            names.push_back (s.name);
        compareStrs (d, "STYLE_NAMES", t.arr ("STYLE_NAMES"), names);
        for (const tt::StyleDef& s : tt::styles())
        {
            const Value* w = t.obj ("STYLES").find (s.name);
            if (w == nullptr)
                d.add ("STYLES." + s.name + ": missing in the reference");
            else
                compareStyle (d, "STYLES[" + s.name + "]", *w, s);
        }
        d.num ("STYLES size", static_cast<double> (t.obj ("STYLES").size()), static_cast<double> (tt::styles().size()), 0);
    }

    // hat figures: HAT_NAMES starts with 'free' (null in HATS), then the figures in declaration order
    {
        std::vector<std::string> names { "free" };
        for (const tt::HatDef& h : tt::hats())
            names.push_back (h.name);
        compareStrs (d, "HAT_NAMES", t.arr ("HAT_NAMES"), names);
        const Value* freeHat = t.obj ("HATS").find ("free");
        d.flag ("HATS.free is null", true, freeHat != nullptr && freeHat->isNull());
        for (const tt::HatDef& h : tt::hats())
        {
            const Value* w = t.obj ("HATS").find (h.name);
            if (w == nullptr)
                d.add ("HATS." + h.name + ": missing in the reference");
            else
                compareHat (d, "HATS[" + h.name + "]", *w, h);
        }
        d.num ("HATS size", static_cast<double> (t.obj ("HATS").size()), static_cast<double> (tt::hats().size() + 1), 0);
    }

    // demo sources
    {
        std::vector<std::string> names;
        for (const tt::DemoDef& m : tt::demos())
            names.push_back (m.name);
        compareStrs (d, "DEMO_NAMES", t.arr ("DEMO_NAMES"), names);
        for (const tt::DemoDef& m : tt::demos())
        {
            const Value* w = t.obj ("DEMOS").find (m.name);
            if (w == nullptr)
            {
                d.add ("DEMOS." + m.name + ": missing in the reference");
                continue;
            }
            d.num ("DEMOS[" + m.name + "].seed", w->num ("seed", -1), m.seed, 0);
            for (std::size_t l = 0; l < 5; ++l)
                d.num ("DEMOS[" + m.name + "].w." + tt::kLaneNames[l], w->obj ("w").num (tt::kLaneNames[l], -1), m.w[l], 0);
        }
        d.num ("DEMOS size", static_cast<double> (t.obj ("DEMOS").size()), static_cast<double> (tt::demos().size()), 0);
    }

    // constants
    for (const tt::AccEntry& e : tt::kAccTable)
        d.num (std::string ("ACC.") + e.c, t.obj ("ACC").num (std::string (1, e.c), -999), e.w, 0);
    d.num ("ACC size", static_cast<double> (t.obj ("ACC").size()), static_cast<double> (tt::kAccTable.size()), 0);
    for (std::size_t l = 0; l < 5; ++l)
    {
        compareNums (d, std::string ("LEN.") + tt::kLaneNames[l], t.obj ("LEN").arr (tt::kLaneNames[l]), tt::kLen[l].data(), 2);
        std::vector<double> gm (tt::kGm[l].begin(), tt::kGm[l].end());
        compareNums (d, std::string ("GM.") + tt::kLaneNames[l], t.obj ("GM").arr (tt::kLaneNames[l]), gm.data(), gm.size());
    }
    compareNums (d, "LOWF", t.arr ("LOWF"), tt::kLowF.data(), tt::kLowF.size());
    compareStrs (d, "NOTE_NAMES", t.arr ("NOTE_NAMES"), tt::kNoteNames);
    compareStrs (d, "SNAPS", t.arr ("SNAPS"), tt::kSnaps);
    compareStyleCurves (d, "SOURCE_CURVES", t.obj ("SOURCE_CURVES"), tt::sourceCurves());
    d.num ("LOOSE_MS", t.num ("LOOSE_MS", -1), tt::kLooseMs, 0);
    d.num ("MAXSTEPS", t.num ("MAXSTEPS", -1), tt::kMaxSteps, 0);
    d.num ("PERC", t.num ("PERC", -1), tt::kPerc, 0);
    compareStrs (d, "RK", t.arr ("RK"), tt::kRKeyNames);
    {
        const tt::Snd neutral;   // NEUTRAL (dsp.js:630) is the default of Snd
        d.num ("NEUTRAL.pitch", t.obj ("NEUTRAL").num ("pitch", -1), neutral.pitch, 0);
        d.num ("NEUTRAL.decay", t.obj ("NEUTRAL").num ("decay", -1), neutral.decay, 0);
        d.num ("NEUTRAL.tone", t.obj ("NEUTRAL").num ("tone", -1), neutral.tone, 0);
        d.num ("NEUTRAL.space", t.obj ("NEUTRAL").num ("space", -1), neutral.space, 0);
    }

    d.report ("tables", cases[0].str ("id"));
}
