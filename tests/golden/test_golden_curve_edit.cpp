// kind curve_edit (ref/docs/curve_edit.md): the strokes, drags, added and removed dots and the shape buttons of the groove
// curves against the prototype. Dots rel 1e-12 (the same doubles in practice), flags and counts exactly.
// A case listed in tests/golden/known-diffs/curve_edit.txt prints WARN instead of failing.
#include <map>
#include <optional>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/curve_edit.h"
#include "core/json.h"
#include "support/fixtures_grid.h"
#include "support/golden.h"

namespace g = tt::test::golden;
namespace tg = tt::test::grid;
using tt::CurvePt;
using tt::json::Value;

namespace
{
    constexpr double kTol = 1e-12;

    std::vector<CurvePt> curveOf (const Value::Array& v)
    {
        std::vector<CurvePt> out;
        for (const Value& p : v)
            out.push_back ({ p.num ("x"), p.num ("y") });
        return out;
    }

    void sameCurve (tg::Diffs& d, const std::string& what, const std::vector<CurvePt>& want, const std::vector<CurvePt>& got)
    {
        if (want.size() != got.size())
        {
            d.add (what + ": " + std::to_string (got.size()) + " dots, expected " + std::to_string (want.size()));
            return;
        }
        for (std::size_t i = 0; i < want.size(); ++i)
        {
            d.num (what + "[" + std::to_string (i) + "].x", want[i].x, got[i].x, kTol);
            d.num (what + "[" + std::to_string (i) + "].y", want[i].y, got[i].y, kTol);
        }
    }

    void sketchCase (tg::Diffs& d, const Value& in, const Value& res)
    {
        const std::string snap = in.str ("snap");
        tt::Sketch sk;
        sk.raw = curveOf (in.arr ("raw"));
        sk.orig = curveOf (in.arr ("orig"));
        sk.free = ! tt::snapOn (snap, in.boolean ("shift"));
        const int bars = static_cast<int> (in.num ("bars"));

        const auto applied = tt::applySketch (sk, bars, snap);
        const Value* want = res.find ("applied");
        REQUIRE (want != nullptr);
        if (want->isNull())
            d.flag ("applied is null", true, ! applied.has_value());
        else if (! applied)
            d.add ("applied: null, expected a curve");
        else
            sameCurve (d, "applied", curveOf (want->items()), *applied);

        // the release: fewer than 3 points of the stroke cancel it (index.html:777)
        const bool kept = sk.raw.size() >= 3 && applied;
        d.num ("undoDelta", res.num ("undoDelta"), kept ? 1 : 0, 0);
        sameCurve (d, "final", curveOf (res.arr ("final")), kept ? *applied : sk.orig);
    }

    void dragCase (tg::Diffs& d, const Value& in, const Value& res)
    {
        const std::string snap = in.str ("snap");
        const int bars = static_cast<int> (in.num ("bars"));
        const int i = static_cast<int> (in.num ("i"));
        std::vector<CurvePt> pts = curveOf (in.arr ("orig"));
        tt::DragState st = tt::dragStart (pts, i, in.obj ("down").num ("x"), in.obj ("down").num ("y"));

        const auto& moves = in.arr ("moves");
        const auto& trace = res.arr ("trace");
        REQUIRE (moves.size() == trace.size());
        for (std::size_t j = 0; j < moves.size(); ++j)
        {
            tt::dragMove (pts, st, moves[j].num ("x"), moves[j].num ("y"), bars, snap, moves[j].boolean ("shift"));
            const std::string at = "trace[" + std::to_string (j) + "].";
            const Value& w = trace[j];
            d.num (at + "x", w.num ("x"), pts[static_cast<std::size_t> (i)].x, kTol);
            d.num (at + "y", w.num ("y"), pts[static_cast<std::size_t> (i)].y, kTol);
            d.num (at + "rx", w.num ("rx"), st.rx, kTol);
            d.num (at + "ry", w.num ("ry"), st.ry, kTol);
            d.num (at + "lx", w.num ("lx"), st.lx, kTol);
            d.num (at + "ly", w.num ("ly"), st.ly, kTol);
            d.flag (at + "snapped", w.boolean ("snapped"), st.snapped);
        }
        sameCurve (d, "final", curveOf (res.arr ("final")), pts);
    }

    void addCase (tg::Diffs& d, const Value& in, const Value& res)
    {
        std::vector<CurvePt> pts = curveOf (in.arr ("orig"));
        const bool ok = tt::addPoint (pts, in.num ("x"), in.num ("y"), static_cast<int> (in.num ("bars")), in.str ("snap"),
                                      in.boolean ("shift"));
        d.flag ("ok", res.boolean ("ok"), ok);
        d.num ("undoDelta", res.num ("undoDelta"), ok ? 1 : 0, 0);
        sameCurve (d, "final", curveOf (res.arr ("final")), pts);
    }

    void removeCase (tg::Diffs& d, const Value& in, const Value& res)
    {
        std::vector<CurvePt> pts = curveOf (in.arr ("orig"));
        const bool ok = tt::removePoint (pts, static_cast<int> (in.num ("i")));
        d.flag ("ok", res.boolean ("ok"), ok);
        d.num ("undoDelta", res.num ("undoDelta"), ok ? 1 : 0, 0);
        sameCurve (d, "final", curveOf (res.arr ("final")), pts);
    }

    void shapesCase (tg::Diffs& d, const Value& in, const Value& res)
    {
        REQUIRE (res.size() == in.arr ("curves").size() * in.arr ("shapes").size());
        for (const Value& e : res.items())
        {
            const std::string name = e.str ("shape");
            const auto got = tt::curveShape (name);
            REQUIRE (! got.empty());
            sameCurve (d, e.str ("curve") + "/" + name, curveOf (e.arr ("result")), got);
        }
    }
}

TEST_CASE ("golden curve_edit: strokes, drags, dots and shapes match the prototype", "[golden][curve_edit]")
{
    const auto list = g::cases ("curve_edit");
    if (list.empty())
        SKIP ("no golden cases of kind curve_edit");

    std::map<std::string, int> ran;
    for (const auto& c : list)
    {
        const std::string id = c.str ("id");
        INFO ("case " << id);
        const Value file = g::loadJson (tg::caseFile (c, "case"));
        const std::string op = file.str ("op");
        REQUIRE (op == c.obj ("params").str ("op"));
        const Value& in = file.obj ("input");
        REQUIRE (file.find ("result") != nullptr);
        const Value& res = *file.find ("result");   // an object, for shapes an array

        tg::Diffs d;
        if (op == "sketch")
            sketchCase (d, in, res);
        else if (op == "drag")
            dragCase (d, in, res);
        else if (op == "add")
            addCase (d, in, res);
        else if (op == "remove")
            removeCase (d, in, res);
        else if (op == "shapes")
            shapesCase (d, in, res);
        else
            FAIL_CHECK (id << ": unknown op " << op);
        ran[op]++;
        d.report ("curve_edit", id);
    }

    // the cases of ref/docs/curve_edit.md: none may be missing
    CHECK (ran["sketch"] == 30);
    CHECK (ran["drag"] == 10);
    CHECK (ran["add"] == 11);
    CHECK (ran["remove"] == 7);
    CHECK (ran["shapes"] == 1);
}
