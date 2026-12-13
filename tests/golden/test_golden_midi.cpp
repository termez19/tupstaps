// kind bytes, names and MIDI (ref/docs/bytes.md): noteName, kitMap, midiNotes and the bytes of midiFile. All exact,
// no known-diffs: every case must match. The input is what the reference wrote (the pattern, the kit, the pools).
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/json.h"
#include "core/midi.h"
#include "support/fixtures_bytes.h"
#include "support/fixtures_grid.h"
#include "support/fixtures_kit.h"
#include "support/golden.h"

namespace g = tt::test::golden;
namespace tb = tt::test::bytes;
namespace tk = tt::test::kit;
using tt::json::Value;
using tt::test::grid::caseFile;

TEST_CASE ("golden midi: noteName of 0..127", "[golden][midi]")
{
    const auto cases = tb::casesWith ("bytes-notename");
    if (cases.empty())
        SKIP ("no golden cases of kind bytes");
    REQUIRE (cases.size() == 1);

    const Value res = g::loadJson (caseFile (cases[0], "result"));
    REQUIRE (res.size() == 128);
    for (const auto& e : res.items())
    {
        INFO ("note " << e.num ("note"));
        CHECK (tt::noteName (static_cast<int> (e.num ("note"))) == e.str ("name"));
    }
}

TEST_CASE ("golden midi: kitMap, notes and names", "[golden][midi]")
{
    const auto cases = tb::casesWith ("bytes-kitmap-");
    if (cases.empty())
        SKIP ("no golden cases of kind bytes");
    REQUIRE (cases.size() == 10);

    for (const auto& c : cases)
    {
        const std::string id = c.str ("id");
        const Value in = g::loadJson (caseFile (c, "input"));
        const Value res = g::loadJson (caseFile (c, "result"));
        const auto got = tt::kitMap (tb::loadPools (tk::member (in, "pools")), in.str ("mode") == "gm" ? tt::KitMode::Gm : tt::KitMode::Pads);
        REQUIRE (got.size() == res.size());
        REQUIRE (got.size() == static_cast<std::size_t> (c.obj ("params").num ("pads")));
        for (std::size_t i = 0; i < got.size(); ++i)
        {
            const auto& w = res.items()[i];
            INFO (id << " pad " << i);
            CHECK (got[i].slice == static_cast<int> (w.num ("slice")));
            CHECK (got[i].lane == static_cast<int> (w.num ("lane")));
            CHECK (got[i].idx == static_cast<int> (w.num ("idx")));
            CHECK (got[i].note == static_cast<int> (w.num ("note")));
            CHECK (got[i].name == w.str ("name"));
        }
    }
}

TEST_CASE ("golden midi: midiNotes and the bytes of midiFile", "[golden][midi]")
{
    const auto cases = tb::casesWith ("bytes-midi-");
    if (cases.empty())
        SKIP ("no golden cases of kind bytes");
    REQUIRE (cases.size() == 5);

    for (const auto& c : cases)
    {
        const std::string id = c.str ("id");
        const Value in = g::loadJson (caseFile (c, "input"));
        const Value want = g::loadJson (caseFile (c, "notes"));
        const auto pat = tb::loadPattern (in.obj ("pattern"));
        const auto kit = tb::loadKit (tk::member (in, "kit"));
        const int ppq = tk::member (in, "ppq").isNull() ? 480 : static_cast<int> (in.num ("ppq"));

        const tt::MidiNotes m = tt::midiNotes (pat, kit, ppq);
        REQUIRE (m.ppq == static_cast<int> (want.num ("ppq")));
        REQUIRE (m.total == static_cast<int> (want.num ("total")));
        const auto& wn = want.arr ("notes");
        REQUIRE (m.notes.size() == wn.size());
        REQUIRE (wn.size() == static_cast<std::size_t> (c.obj ("params").num ("notes")));
        for (std::size_t i = 0; i < wn.size(); ++i)
        {
            const auto& w = wn[i];
            const auto& n = m.notes[i];
            INFO (id << " note " << i);
            CHECK (n.tick == static_cast<int> (w.num ("tick")));
            CHECK (n.len == static_cast<int> (w.num ("len")));
            CHECK (n.note == static_cast<int> (w.num ("note")));
            CHECK (n.vel == static_cast<int> (w.num ("vel")));
            CHECK (n.lane == static_cast<int> (w.num ("lane")));
            CHECK (n.s == static_cast<int> (w.num ("s")));
        }

        tb::expectBytes (id, g::loadBytes (caseFile (c, "result")), tt::midiFile (m, in.num ("bpm"), in.str ("name")));
    }
}
