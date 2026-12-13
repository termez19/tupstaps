// kind grid (ref/docs/grid.md): curves, swing, hit time, snap, weight, probability, styles, the default state and
// the random arrays against the prototype (dsp.js:571-640). Values: abs 1e-12 (rel 1e-12 as well); discrete data,
// randAll and snap: exact. Grid cases must all match: no known-diffs file is used for this kind.
#include <cstddef>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/grid.h"
#include "core/json.h"
#include "core/state.h"
#include "core/state_json.h"
#include "core/styles.h"
#include "core/tables.h"
#include "core/types.h"
#include "support/fixtures_grid.h"
#include "support/golden.h"
#include "support/jsondiff.h"

namespace g = tt::test::golden;
using tt::json::Value;
using tt::test::grid::byId;
using tt::test::grid::caseFile;
using tt::test::grid::Diffs;
using tt::test::grid::kAbs12;

namespace
{
    // The case of kind grid by id; SKIP when there is no golden data, FAIL when the id is missing.
    const Value& gridCase (const std::vector<Value>& cases, const std::string& id)
    {
        if (cases.empty())
            SKIP ("no golden cases of kind grid");
        const Value* c = byId (cases, id);
        REQUIRE (c != nullptr);
        return *c;
    }

    std::vector<double> numList (const Value::Array& v)
    {
        std::vector<double> out;
        for (const auto& x : v)
            out.push_back (x.asNum());
        return out;
    }

    // The rhythm of the case grid.rhythm.json (the real sourceRhythm result of the reference).
    tt::Rhythm loadRhythm (const std::vector<Value>& cases)
    {
        const Value in = g::loadJson (caseFile (gridCase (cases, "grid-styleinfo"), "input"));
        tt::Rhythm r;
        std::string error;
        REQUIRE (tt::fromJson (in.obj ("rhythm"), r, error));
        return r;
    }

    std::vector<tt::CurvePt> curvePts (const Value::Array& arr)
    {
        std::vector<tt::CurvePt> out;
        for (const auto& p : arr)
            out.push_back ({ p.num ("x"), p.num ("y") });
        return out;
    }

    const std::vector<tt::CurvePt>& curveOf (const tt::Curves& c, const std::string& name)
    {
        return name == "density" ? c.density : name == "offbeat" ? c.offbeat : c.repeat;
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
            const bool pair = items[i].isArray();   // styleInfo keeps [x, y] pairs, styleCurves has { x, y }
            const double wx = pair ? items[i].items().at (0).asNum() : items[i].num ("x");
            const double wy = pair ? items[i].items().at (1).asNum() : items[i].num ("y");
            d.num (at + "[" + std::to_string (i) + "].x", wx, got[i].x, kAbs12);
            d.num (at + "[" + std::to_string (i) + "].y", wy, got[i].y, kAbs12);
        }
    }

    void compareTable (Diffs& d, const std::string& at, const Value::Array& items, const std::array<double, 16>& got)
    {
        if (items.size() != got.size())
        {
            d.add (at + ": expected " + std::to_string (items.size()) + " numbers, got 16");
            return;
        }
        for (std::size_t p = 0; p < 16; ++p)
            d.num (at + "[" + std::to_string (p) + "]", items[p].asNum(), got[p], kAbs12);
    }

    void compareStrings (Diffs& d, const std::string& at, const Value::Array& items, const std::vector<std::string>& got)
    {
        if (items.size() != got.size())
        {
            d.add (at + ": expected " + std::to_string (items.size()) + " strings, got " + std::to_string (got.size()));
            return;
        }
        for (std::size_t i = 0; i < got.size(); ++i)
            d.str (at + "[" + std::to_string (i) + "]", items[i].asStr(), got[i]);
    }
}

TEST_CASE ("golden grid: evalCurve on every curve of the styles, the source and the edge curves", "[golden][grid]")
{
    const auto cases = g::cases ("grid");
    const Value& c = gridCase (cases, "grid-evalcurve");
    const Value in = g::loadJson (caseFile (c, "input"));
    const auto y = g::loadF64 (caseFile (c, "result"));
    const auto xs = numList (in.arr ("xs"));
    REQUIRE (xs.size() == 261);
    const auto& curves = in.arr ("curves");
    REQUIRE (curves.size() == 105);
    const tt::Rhythm rhythm = loadRhythm (cases);

    Diffs d;
    for (const auto& cv : curves)
    {
        const std::string name = cv.str ("name");
        const auto pts = curvePts (cv.arr ("pts"));
        const std::size_t offset = static_cast<std::size_t> (cv.num ("offset")), length = static_cast<std::size_t> (cv.num ("length"));
        REQUIRE (length == xs.size());
        REQUIRE (offset + length <= y.size());
        for (std::size_t j = 0; j < xs.size(); ++j)
            d.num (name + " at x=" + std::to_string (xs[j]), y[offset + j], tt::evalCurve (pts, xs[j]), kAbs12);

        // The points themselves must be what styleCurves gives (a style, with or without the rhythm).
        const Value* style = cv.find ("style");
        if (style != nullptr && style->isString())
        {
            const auto sc = tt::styleCurves (style->asStr(), cv.boolean ("withRhythm") ? &rhythm : nullptr);
            compareCurve (d, name + " points", cv.arr ("pts"), curveOf (sc, cv.str ("curve")));
        }
    }
    d.report ("grid", "grid-evalcurve");
}

TEST_CASE ("golden grid: swingPos", "[golden][grid]")
{
    const auto cases = g::cases ("grid");
    const Value& c = gridCase (cases, "grid-swingpos");
    const auto y = g::loadF64 (caseFile (c, "result"));
    const auto swings = numList (c.obj ("params").arr ("swings"));
    const auto grids = numList (c.obj ("params").arr ("grids"));
    REQUIRE (y.size() == swings.size() * grids.size() * 64);

    Diffs d;
    std::size_t k = 0;
    for (const double swing : swings)
        for (const double grid : grids)
            for (int p = 0; p < 64; ++p, ++k)
                d.num ("swing " + std::to_string (swing) + " grid " + std::to_string (static_cast<int> (grid)) + " p " + std::to_string (p),
                       y[k], tt::swingPos (p, swing, static_cast<int> (grid)), kAbs12);
    d.report ("grid", "grid-swingpos");
}

TEST_CASE ("golden grid: hitTime, with and without a tight field", "[golden][grid]")
{
    const auto cases = g::cases ("grid");
    const Value& c = gridCase (cases, "grid-hittime");
    const auto y = g::loadF64 (caseFile (c, "result"));
    const Value& params = c.obj ("params");
    const auto bpms = numList (params.arr ("bpms")), swings = numList (params.arr ("swings")), grids = numList (params.arr ("grids")),
               hums = numList (params.arr ("hums"));
    const auto& tights = params.arr ("tights");
    REQUIRE (y.size() == bpms.size() * swings.size() * grids.size() * tights.size() * hums.size() * 64);

    Diffs d;
    std::size_t k = 0;
    for (const double bpm : bpms)
        for (const double swing : swings)
            for (const double grid : grids)
                for (const auto& tightV : tights)
                    for (const double hum : hums)
                        for (int s = 0; s < 64; ++s, ++k)
                        {
                            tt::State st;
                            st.swing = swing;
                            st.swingGrid = static_cast<int> (grid);
                            st.tight = tightV.isNull() ? 1.0 : tightV.asNum();   // null: the field is missing, tightOf is 1
                            const double sd = 60 / bpm / 4;
                            d.num ("bpm " + std::to_string (bpm) + " swing " + std::to_string (swing) + " grid " + std::to_string (static_cast<int> (grid))
                                       + " tight " + (tightV.isNull() ? std::string ("null") : std::to_string (tightV.asNum())) + " hum "
                                       + std::to_string (hum) + " s " + std::to_string (s),
                                   y[k], tt::hitTime (s, st, sd, hum), kAbs12);
                        }
    d.report ("grid", "grid-hittime");
}

TEST_CASE ("golden grid: snapUnit and snapX, exact", "[golden][grid]")
{
    const auto cases = g::cases ("grid");
    const Value& c = gridCase (cases, "grid-snap");
    const Value r = g::loadJson (caseFile (c, "result"));
    const auto xs = numList (r.arr ("xs"));
    REQUIRE (xs.size() == 76);
    REQUIRE (r.arr ("snapUnit").size() == 20);
    REQUIRE (r.arr ("snapX").size() == 20);

    Diffs d;
    for (const auto& e : r.arr ("snapUnit"))
        d.num ("snapUnit bars " + std::to_string (static_cast<int> (e.num ("bars"))) + " " + e.str ("mode"), e.num ("u"),
               tt::snapUnit (static_cast<int> (e.num ("bars")), e.str ("mode")), 0);
    for (const auto& e : r.arr ("snapX"))
    {
        const auto want = numList (e.arr ("out"));
        REQUIRE (want.size() == xs.size());
        for (std::size_t j = 0; j < xs.size(); ++j)
            d.num ("snapX bars " + std::to_string (static_cast<int> (e.num ("bars"))) + " " + e.str ("mode") + " x=" + std::to_string (xs[j]),
                   want[j], tt::snapX (xs[j], static_cast<int> (e.num ("bars")), e.str ("mode")), 0);
    }
    d.report ("grid", "grid-snap");
}

TEST_CASE ("golden grid: weight over every style table", "[golden][grid]")
{
    const auto cases = g::cases ("grid");
    const Value& c = gridCase (cases, "grid-weight");
    const auto y = g::loadF64 (caseFile (c, "result"));
    const auto& styles = c.obj ("params").arr ("styles");
    const auto os = numList (c.obj ("params").arr ("os"));
    REQUIRE (styles.size() == 31);
    REQUIRE (y.size() == styles.size() * 5 * 16 * os.size());

    Diffs d;
    std::size_t k = 0;
    for (const auto& style : styles)
    {
        const tt::Tables tb = tt::styleTables (style.asStr(), nullptr);
        for (int l = 0; l < 5; ++l)
            for (int p = 0; p < 16; ++p)
                for (const double o : os)
                    d.num (style.asStr() + " lane " + std::to_string (l) + " p " + std::to_string (p) + " o " + std::to_string (o), y[k++],
                           tt::weight (tb, l, p, o), kAbs12);
    }
    d.report ("grid", "grid-weight");
}

TEST_CASE ("golden grid: prob", "[golden][grid]")
{
    const auto cases = g::cases ("grid");
    const Value& c = gridCase (cases, "grid-prob");
    const auto y = g::loadF64 (caseFile (c, "result"));
    const auto ws = numList (c.obj ("params").arr ("ws")), ds = numList (c.obj ("params").arr ("ds"));
    REQUIRE (ws.size() == 21);
    REQUIRE (ds.size() == 41);
    REQUIRE (y.size() == 861);

    Diffs d;
    std::size_t k = 0;
    for (const double w : ws)
        for (const double dd : ds)
            d.num ("w " + std::to_string (w) + " d " + std::to_string (dd), y[k++], tt::prob (w, dd), kAbs12);
    d.report ("grid", "grid-prob");
}

TEST_CASE ("golden grid: styleInfo, styleTables and styleCurves, with and without the rhythm", "[golden][grid]")
{
    const auto cases = g::cases ("grid");
    const Value& c = gridCase (cases, "grid-styleinfo");
    const Value r = g::loadJson (caseFile (c, "result"));
    const tt::Rhythm rhythm = loadRhythm (cases);
    REQUIRE (r.size() == 66);

    Diffs d;
    for (const auto& rec : r.items())
    {
        const std::string name = rec.str ("name");
        const bool withRhythm = rec.boolean ("withRhythm");
        const std::string at = name + (withRhythm ? " (with rhythm)" : "");
        const tt::Rhythm* rp = withRhythm ? &rhythm : nullptr;
        const tt::StyleInfo info = tt::styleInfo (name, rp);
        const Value& wi = rec.obj ("styleInfo");

        d.str (at + " genre", wi.str ("genre"), info.genre);
        const auto wbpm = numList (wi.arr ("bpm"));
        REQUIRE (wbpm.size() == 2);
        d.num (at + " bpm[0]", wbpm[0], info.bpm[0], 0);
        d.num (at + " bpm[1]", wbpm[1], info.bpm[1], 0);
        d.num (at + " swing", wi.num ("swing"), info.swing, kAbs12);
        d.num (at + " rolls", wi.num ("rolls"), info.rolls, kAbs12);
        compareStrings (d, at + " hats", wi.arr ("hats"), info.hats);

        const auto& wskel = wi.arr ("skel");   // absent for loose and for the source: no variants
        d.num (at + " skel count", static_cast<double> (wskel.size()), static_cast<double> (info.skel.size()), 0);
        for (std::size_t i = 0; i < wskel.size() && i < info.skel.size(); ++i)
        {
            d.str (at + " skel[" + std::to_string (i) + "].tups", wskel[i].items().at (0).asStr(), info.skel[i].tups);
            d.str (at + " skel[" + std::to_string (i) + "].taps", wskel[i].items().at (1).asStr(), info.skel[i].taps);
        }

        const Value& wbase = wi.obj ("base");
        const auto& wtables = rec.arr ("styleTables");
        const tt::Tables tb = tt::styleTables (name, rp);
        REQUIRE (wtables.size() == 5);
        for (std::size_t l = 0; l < 5; ++l)
        {
            compareTable (d, at + " base." + tt::kLaneNames[l], wbase.arr (tt::kLaneNames[l]), info.base[l]);
            compareTable (d, at + " styleTables[" + std::to_string (l) + "]", wtables[l].items(), tb[l]);
        }

        const Value& wcurves = wi.obj ("curves");   // pairs [x, y]
        for (const char* key : { "density", "offbeat", "repeat" })
            compareCurve (d, at + " curves." + key, wcurves.arr (key), curveOf (info.curves, key));
        const tt::Curves sc = tt::styleCurves (name, rp);
        for (const char* key : { "density", "offbeat", "repeat" })
            compareCurve (d, at + " styleCurves." + key, rec.obj ("styleCurves").arr (key), curveOf (sc, key));
    }
    d.report ("grid", "grid-styleinfo");
}

TEST_CASE ("golden grid: defaultState", "[golden][grid]")
{
    const auto cases = g::cases ("grid");
    const Value& c = gridCase (cases, "grid-defaultstate");
    const Value want = g::loadJson (caseFile (c, "result"));
    const std::string diff = tt::test::jsonDiff (want, tt::toJson (tt::defaultState()), 1e-12);
    INFO (diff);
    CHECK (diff.empty());
}

TEST_CASE ("golden grid: randAll, 2880 draws per seed, exact", "[golden][grid]")
{
    const auto cases = g::cases ("grid");
    if (cases.empty())
        SKIP ("no golden cases of kind grid");
    for (const char* id : { "grid-randall-2", "grid-randall-7" })
    {
        const Value* c = byId (cases, id);
        REQUIRE (c != nullptr);
        const auto want = g::loadF64 (caseFile (*c, "result"));
        REQUIRE (want.size() == 5 * 9 * 64);
        const tt::RSet r = tt::randAll (static_cast<uint32_t> (c->obj ("params").num ("seed")));
        long first = -1;
        std::size_t k = 0;
        for (int l = 0; l < 5 && first < 0; ++l)
            for (int key = 0; key < 9 && first < 0; ++key)
                for (int s = 0; s < 64; ++s, ++k)
                    if (!(r[static_cast<std::size_t> (l)].k[static_cast<std::size_t> (key)][static_cast<std::size_t> (s)] == want[k]))
                    {
                        first = static_cast<long> (k);
                        break;
                    }
        INFO (id << ": first mismatch at draw " << first);
        CHECK (first < 0);
    }
}
