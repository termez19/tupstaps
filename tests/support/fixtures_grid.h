// Helpers of the golden tests of kinds grid, tables and rhythm (header only): a collector of differences that
// tells FAIL from WARN (known diff), the number tolerances, and the loader of the slices of a rhythm case.
// The shared fixtures.* are not touched on purpose: their loaders are for analysis cases.
#pragma once

#include <cmath>
#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/json.h"
#include "core/state_json.h"
#include "core/types.h"
#include "support/golden.h"

namespace tt::test::grid
{

inline constexpr double kAbs12 = 1e-12;   // grid: values of the tables, abs 1e-12
inline constexpr double kRel9 = 1e-9;     // rhythm: fit and base, rel 1e-9

// Collects the differences of one case; report() decides between FAIL and WARN (known diff).
struct Diffs
{
    std::vector<std::string> lines;
    std::size_t total = 0;

    void add (const std::string& line)
    {
        total++;
        if (lines.size() < 20)
            lines.push_back (line);
    }

    // tol: relative tolerance, plus the same absolute one near zero; 0 = exact.
    void num (const std::string& what, double want, double got, double tol)
    {
        if (want == got)
            return;
        if (tol > 0 && (golden::relEq (want, got, tol) || std::fabs (want - got) <= tol))
            return;
        std::ostringstream o;
        o.precision (17);
        o << what << ": expected " << want << ", got " << got;
        add (o.str());
    }

    void str (const std::string& what, const std::string& want, const std::string& got)
    {
        if (want != got)
            add (what + ": expected \"" + want + "\", got \"" + got + "\"");
    }

    void flag (const std::string& what, bool want, bool got)
    {
        if (want != got)
            add (what + ": expected " + (want ? "true" : "false") + ", got " + (got ? "true" : "false"));
    }

    std::string text() const
    {
        std::string s;
        for (const auto& l : lines)
            s += "\n  " + l;
        if (total > lines.size())
            s += "\n  ... " + std::to_string (total - lines.size()) + " more";
        return s;
    }

    // FAIL for a case with differences, WARN (and a line for check.sh) when the case is a recorded known difference.
    void report (const std::string& kind, const std::string& id) const
    {
        if (total == 0)
            return;
        if (golden::isKnownDiff (kind, id))
        {
            WARN ("known diff " << id << ": " << total << " differences" << text());
            std::printf ("WARN known-diff %s %s\n", kind.c_str(), id.c_str());
            std::fflush (stdout);
            return;
        }
        FAIL_CHECK (id << ": " << total << " differences" << text());
    }
};

// The case of the manifest list with this id, nullptr if there is none.
inline const json::Value* byId (const std::vector<json::Value>& cases, const std::string& id)
{
    for (const auto& c : cases)
        if (c.str ("id") == id)
            return &c;
    return nullptr;
}

// A case file of the golden directory (files.<key>).
inline std::filesystem::path caseFile (const json::Value& c, const char* key)
{
    return golden::goldenDir() / c.obj ("files").str (key);
}

// Slices from the input of a rhythm case: `{ sr, slices: [ { id, start, strength, auto, cls, off } ] }`. Only the
// fields that sourceRhythm reads matter (ref/docs/rhythm.md). false and `error` on a wrong file.
inline bool slicesFromRhythmInput (const json::Value& in, std::vector<Slice>& out, double& sr, std::string& error)
{
    out.clear();
    sr = in.num ("sr", 0);
    if (!(sr > 0))
    {
        error = "sr is missing";
        return false;
    }
    for (const auto& s : in.arr ("slices"))
    {
        Slice sl;
        sl.id = static_cast<int> (s.num ("id", static_cast<double> (out.size())));
        sl.start = static_cast<int> (s.num ("start", 0));
        sl.strength = s.num ("strength", 0);
        sl.autoLane = laneIndex (s.str ("auto"));
        if (sl.autoLane < 0)
        {
            error = "slice " + std::to_string (out.size()) + ": auto is not a lane";
            return false;
        }
        const json::Value* cls = s.find ("cls");
        sl.cls = (cls == nullptr || cls->isNull()) ? -1 : laneIndex (cls->asStr());
        if (cls != nullptr && !cls->isNull() && sl.cls < 0)
        {
            error = "slice " + std::to_string (out.size()) + ": cls is not a lane";
            return false;
        }
        sl.off = s.boolean ("off", false);
        out.push_back (std::move (sl));
    }
    return true;
}

}  // namespace tt::test::grid
