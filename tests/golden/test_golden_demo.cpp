// kind demo (ref/docs/sources.md): demoSource of 'kitchen' and 'junk drawer' against the prototype.
// Length exactly; signal within the audio tolerance (maxAbs <= 1e-5, residual <= -100 dB); truth exactly.
// A case listed in tests/golden/known-diffs/demo.txt prints WARN instead of failing.
#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/demo.h"
#include "core/state_json.h"
#include "support/fixtures.h"
#include "support/golden.h"

namespace g = tt::test::golden;

TEST_CASE ("golden demo: demoSource matches the prototype", "[golden][demo]")
{
    const auto list = g::cases ("demo");
    if (list.empty())
        SKIP ("no golden cases of kind demo");

    int ran = 0;
    for (const auto& c : list)
    {
        const std::string id = c.str ("id");
        ran++;
        INFO ("case " << id);
        const auto& params = c.obj ("params");
        const auto& files = c.obj ("files");
        const std::string name = params.str ("name");
        const double sr = params.num ("sr");
        const std::vector<float> want = g::loadF32 (g::goldenDir() / files.str ("signal"));
        const auto truth = g::loadJson (files.str ("truth"));
        REQUIRE (static_cast<double> (want.size()) == params.num ("length"));

        const tt::DemoSource got = tt::demoSource (name, sr);
        std::vector<std::string> diffs;
        const g::Result r = g::compareAudio (want, got.x);
        if (! r.pass)
        {
            std::ostringstream o;
            if (r.lengthMismatch)
                o << "length " << got.x.size() << ", expected " << want.size();
            else
                o << "signal: maxAbs " << r.maxAbs << ", residual " << r.residualDb << " dB, first bad sample " << r.firstBadIndex;
            diffs.push_back (o.str());
        }
        const auto& wt = truth.arr ("truth");
        if (wt.size() != got.truth.size())
            diffs.push_back ("truth length " + std::to_string (got.truth.size()) + ", expected " + std::to_string (wt.size()));
        else
            for (std::size_t i = 0; i < wt.size(); i++)
            {
                const std::string type = wt[i].str ("type");
                const int lane = tt::laneIndex (type);
                if (wt[i].num ("t") != got.truth[i].t || lane != got.truth[i].type)
                {
                    std::ostringstream o;
                    o.precision (17);
                    o << "truth[" << i << "]: expected t " << wt[i].num ("t") << " " << type << ", got t " << got.truth[i].t << " lane "
                      << got.truth[i].type;
                    diffs.push_back (o.str());
                }
            }
        if (diffs.empty())
            continue;
        std::string text;
        for (const auto& l : diffs)
            text += "\n  " + l;
        if (g::isKnownDiff ("demo", id))
        {
            WARN ("known diff " << id << text);
            std::printf ("WARN known-diff demo %s\n", id.c_str());
            continue;
        }
        FAIL ("case " << id << ": " << diffs.size() << " differences" << text);
    }
    CHECK (ran == 3);
}
