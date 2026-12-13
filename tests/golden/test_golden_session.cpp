// kind session (ref/docs/session.md): the scenarios of user actions that the reference ran through ref/session.mjs
// are played here through tt::Session, and after every action the state is compared with the record of that step:
// S (exact, numbers rel 1e-12), the hash of R, the kit, kitSeed, the flags of the slices, the children of the
// family, the depth of both stacks, the number of random calls, and the slices and the rhythm of the source where
// the step has them. The source is the signal of the reference as it is. A scenario that differs and is listed in
// tests/golden/known-diffs/session.txt prints WARN instead of failing (the whole scenario is one case).
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/json.h"
#include "core/session.h"
#include "core/state_json.h"
#include "core/types.h"
#include "support/fixtures_grid.h"
#include "support/golden.h"
#include "support/jsondiff.h"
#include "support/sha256.h"

namespace g = tt::test::golden;
using tt::json::Value;
using tt::test::grid::Diffs;
using tt::test::grid::caseFile;

namespace
{
    // R[l][k][s] as float64 little-endian, 5 x 9 x 64 numbers: RSet is exactly that block of memory.
    static_assert (sizeof (tt::RSet) == sizeof (double) * tt::kLanes * tt::kRKeys * tt::kMaxSteps);

    std::string hashR (const tt::RSet& r)
    {
        return tt::test::sha256Hex (&r, sizeof (r));
    }

    int intArg (const Value::Array& a, std::size_t i, int def = 0)
    {
        return i < a.size() && a[i].isNumber() ? static_cast<int> (a[i].asNum()) : def;
    }

    struct Ret
    {
        bool has = false, value = false;
    };

    // One action of a scenario. Returns false for a method this test does not know.
    bool play (tt::Session& s, const std::string& m, const Value::Array& a, const std::map<std::string, std::vector<float>>& signals, Ret& ret)
    {
        const auto yes = [&ret] (bool v) { ret.has = true; ret.value = v; return true; };
        if (m == "setSource")
        {
            const std::string name = a.empty() ? std::string() : a[0].asStr();
            const auto it = signals.find (name);
            if (it == signals.end()) return false;
            s.setSource (it->second, name + " demo");                   // loadDemo (index.html:1515)
            return true;
        }
        if (m == "chip")                                                // index.html:1144, :1252
        {
            const std::string field = a.empty() ? std::string() : a[0].asStr();
            s.before();
            if (field == "tempoLock") { s.state().tempoLock = a[1].asBool(); return true; }
            if (field == "bars") s.state().bars = intArg (a, 1);
            else if (field == "swingGrid") s.state().swingGrid = intArg (a, 1);
            else return false;
            s.dirtyP();
            return true;
        }
        if (m == "setHostTempo") { s.setHostTempo (! a.empty() && a[0].asBool()); return true; }
        if (m == "dice") { s.dice(); return true; }
        if (m == "kitDice") { s.kitDice(); return true; }
        if (m == "grooveDice") { s.grooveDice(); return true; }
        if (m == "soundDiceBtn") { s.soundDiceBtn(); return true; }
        if (m == "nudge") { s.nudge(); return true; }
        if (m == "freeSteps") { s.freeSteps(); return true; }
        if (m == "doUndo") return yes (s.undo());
        if (m == "doRedo") return yes (s.redo());
        if (m == "hatStep") { s.hatStep (intArg (a, 0)); return true; }
        if (m == "setGenre") { s.setGenre (a.empty() ? std::string() : a[0].asStr()); return true; }
        if (m == "setStyle") return yes (s.setStyle (a.empty() ? std::string() : a[0].asStr()));
        if (m == "setKitSize") { s.setKitSize (intArg (a, 0)); return true; }
        if (m == "setLock") return yes (s.setLock (intArg (a, 0), a.size() > 1 && a[1].asBool()));
        if (m == "toggleLock") { s.toggleLock (intArg (a, 0)); return true; }
        if (m == "toggleMute") { s.toggleMute (intArg (a, 0)); return true; }
        if (m == "sliceFav") return yes (s.sliceFav (intArg (a, 0)));
        if (m == "sliceOff") return yes (s.sliceOff (intArg (a, 0)));
        if (m == "sliceKind") return yes (s.sliceKind (intArg (a, 0)));
        if (m == "sliceKindSource") return yes (s.sliceKindSource (intArg (a, 0)));
        if (m == "stepClick") return yes (s.stepClick (intArg (a, 0), intArg (a, 1), a.size() > 2 && a[2].asBool()));
        if (m == "takeChild") return yes (s.takeChild (intArg (a, 0)));
        if (m == "reslice")
        {
            if (! a.empty() && a[0].isNumber()) s.reslice (a[0].asNum());
            else s.reslice();
            return true;
        }
        return false;
    }

    std::string laneName (int l)
    {
        return l >= 0 && l < tt::kLanes ? std::string (tt::kLaneNames[static_cast<std::size_t> (l)]) : std::string ("null");
    }

    std::string nameOrNull (const Value& v)
    {
        return v.isString() ? v.asStr() : std::string ("null");
    }

    // A string field of an object, "null" when it is null or missing.
    std::string fieldOrNull (const Value& o, const char* key)
    {
        const Value* v = o.find (key);
        return v != nullptr ? nameOrNull (*v) : std::string ("null");
    }

    // The record of one step against the session.
    void compareStep (Diffs& d, const std::string& at, const Value& w, const Ret& ret, const tt::Session& s)
    {
        const Value* wret = w.find ("ret");
        const Value wr = wret != nullptr ? *wret : Value();
        if (wr.isBool() != ret.has) d.add (at + " ret: " + (wr.isBool() ? "a boolean expected" : "no result expected"));
        else if (ret.has) d.flag (at + " ret", wr.asBool(), ret.value);

        const std::string sd = tt::test::jsonDiff (w.obj ("S"), tt::toJson (s.state()), 1e-12);
        if (! sd.empty()) d.add (at + " S." + sd);

        d.str (at + " Rsha", w.str ("Rsha"), hashR (s.rset()));

        const auto& wk = w.arr ("kit");
        if (wk.size() != tt::kLanes) d.add (at + " kit: 5 lanes expected in the reference");
        else
            for (std::size_t l = 0; l < tt::kLanes; ++l)
            {
                std::vector<int> want;
                for (const Value& v : wk[l].items()) want.push_back (static_cast<int> (v.asNum()));
                if (want != s.state().kit[l]) d.add (at + " kit lane " + std::to_string (l) + " differs");
            }

        d.num (at + " kitSeed", w.num ("kitSeed"), static_cast<double> (s.kitSeed()), 0.0);

        const auto& wsl = w.arr ("sl");
        if (wsl.size() != s.slices().size())
            d.add (at + " sl: expected " + std::to_string (wsl.size()) + " slices, got " + std::to_string (s.slices().size()));
        else
            for (std::size_t i = 0; i < wsl.size(); ++i)
            {
                const auto& f = wsl[i].items();
                const tt::SliceFlags got = s.sliceFlags (i);
                const std::string p = at + " sl[" + std::to_string (i) + "]";
                if (f.size() != 3) { d.add (p + ": 3 values expected in the reference"); continue; }
                d.str (p + " cls", nameOrNull (f[0]), laneName (got.cls));
                d.flag (p + " off", f[1].asBool(), got.off);
                d.flag (p + " fav", f[2].asBool(), got.fav);
            }

        const auto& wf = w.arr ("family");
        if (wf.size() != s.family().size())
            d.add (at + " family: expected " + std::to_string (wf.size()) + " children, got " + std::to_string (s.family().size()));
        else
            for (std::size_t i = 0; i < wf.size(); ++i)
                d.str (at + " family[" + std::to_string (i) + "]", nameOrNull (wf[i]), s.family()[i] ? hashR (*s.family()[i]) : std::string ("null"));

        d.num (at + " undo", w.num ("undo", -1), static_cast<double> (s.undoDepth()), 0.0);
        d.num (at + " redo", w.num ("redo", -1), static_cast<double> (s.redoDepth()), 0.0);
        d.num (at + " randCalls", w.num ("randCalls", -1), static_cast<double> (s.randCalls()), 0.0);
        d.flag (at + " hostTempo", w.boolean ("hostTempo"), s.hostTempo());

        if (const Value* src = w.find ("src"); src != nullptr)
        {
            const auto& ws = src->arr ("slices");
            if (ws.size() != s.slices().size())
                d.add (at + " src.slices: expected " + std::to_string (ws.size()) + ", got " + std::to_string (s.slices().size()));
            else
                for (std::size_t i = 0; i < ws.size(); ++i)
                {
                    const tt::Slice& got = s.slices()[i];
                    const std::string p = at + " src.slices[" + std::to_string (i) + "]";
                    d.num (p + " id", ws[i].num ("id", -1), got.id, 0.0);
                    d.num (p + " start", ws[i].num ("start", -1), got.start, 0.0);
                    d.num (p + " end", ws[i].num ("end", -1), got.end, 0.0);
                    d.str (p + " auto", fieldOrNull (ws[i], "auto"), laneName (got.autoLane));
                    d.str (p + " cls", fieldOrNull (ws[i], "cls"), laneName (got.cls));
                    d.flag (p + " off", ws[i].boolean ("off"), got.off);
                    d.flag (p + " fav", ws[i].boolean ("fav"), got.fav);
                }
            const Value& wrh = src->obj ("srcRhythm");
            if (wrh.isNull() != (s.rhythm() == nullptr))
                d.add (at + " src.srcRhythm: " + (wrh.isNull() ? "none expected" : "a rhythm expected"));
            else if (s.rhythm() != nullptr)
            {
                const std::string rd = tt::test::jsonDiff (wrh, tt::toJson (*s.rhythm()), 1e-9);
                if (! rd.empty()) d.add (at + " src.srcRhythm." + rd);
            }
            d.str (at + " src.srcName", src->str ("srcName"), s.sourceName());
            d.num (at + " src.srcLength", src->num ("srcLength", -1), static_cast<double> (s.source().size()), 0.0);
        }
    }
}

TEST_CASE ("golden session: the scenarios of the reference step by step", "[golden][session]")
{
    const auto cases = g::cases ("session");
    if (cases.empty())
        SKIP ("no golden cases of kind session");
    REQUIRE (cases.size() == 15);

    bool fresh = false;
    std::size_t stepsPlayed = 0;
    for (const auto& c : cases)
    {
        const std::string id = c.str ("id");
        const Value& params = c.obj ("params");
        const Value input = g::loadJson (caseFile (c, "input"));
        const Value result = g::loadJson (caseFile (c, "result"));
        const auto& actions = input.arr ("actions");
        const auto& steps = result.arr ("steps");
        REQUIRE (actions.size() == steps.size());
        REQUIRE (actions.size() == static_cast<std::size_t> (params.num ("steps")));

        // the sources by name: the first is files.src, the second files.src2
        std::map<std::string, std::vector<float>> signals;
        const auto& names = params.arr ("sources");
        REQUIRE (! names.empty());
        REQUIRE (names.size() <= 2);
        for (std::size_t i = 0; i < names.size(); ++i)
            signals[names[i].asStr()] = g::loadF32 (caseFile (c, i == 0 ? "src" : "src2"));

        tt::Session s (static_cast<uint32_t> (params.num ("seed")), params.num ("sr"), params.boolean ("hostTempo"));
        Diffs d;
        for (std::size_t i = 0; i < actions.size(); ++i)
        {
            const auto& act = actions[i].items();
            REQUIRE (! act.empty());
            const std::string m = act[0].asStr();
            const Value::Array args (act.begin() + 1, act.end());
            Ret ret;
            const bool known = play (s, m, args, signals, ret);
            if (! known) { d.add (id + " step " + std::to_string (i) + ": unknown action " + m); break; }
            compareStep (d, id + " step " + std::to_string (i) + " " + m, steps[i], ret, s);
            ++stepsPlayed;
            if (d.total != 0) break;                                    // what follows a wrong step is noise
        }

        if (d.total == 0)
        {
            // R as a whole on the last step
            const std::vector<double> want = g::loadF64 (caseFile (c, "R"));
            const std::size_t n = static_cast<std::size_t> (tt::kLanes) * tt::kRKeys * tt::kMaxSteps;
            if (want.size() != n) d.add (id + " R: 2880 numbers expected in the reference");
            else
            {
                std::size_t p = 0;
                for (const tt::RLane& lane : s.rset())
                    for (const auto& row : lane.k)
                        for (const double v : row)
                            d.num (id + " R[" + std::to_string (p) + "]", want[p], v, 0.0), ++p;
            }
            if (id == "session-fresh-kitchen-1") fresh = true;
        }
        d.report ("session", id);
    }
    // the scenario the CLI test stands on is never a known difference (ref/docs/session.md)
    CHECK (fresh);
    CHECK_FALSE (g::isKnownDiff ("session", "session-fresh-kitchen-1"));
    INFO ("steps played: " << stepsPlayed);
    CHECK (stepsPlayed > 0);
}
