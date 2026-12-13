// tt::Session without the reference: what undo gives back, what a lock keeps, the JSON round trip, the host's tempo,
// and that a broken JSON does not get in. The scenarios of the reference are tests/golden/test_golden_session.cpp.
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/demo.h"
#include "core/json.h"
#include "core/session.h"
#include "core/state_json.h"
#include "core/tables.h"
#include "core/types.h"

using tt::Session;
using tt::json::Value;

namespace
{
    // One analysed demo for the whole file: a copy of it is a fresh session with a source.
    const Session& base()
    {
        static const Session s = []
        {
            Session x (77);
            x.setSource (tt::demoSource ("kitchen", 48000).x, "kitchen demo");
            return x;
        }();
        return s;
    }

    bool sameBits (const tt::RSet& a, const tt::RSet& b) { return std::memcmp (&a, &b, sizeof (tt::RSet)) == 0; }
    bool sameBits (const tt::RLane& a, const tt::RLane& b) { return std::memcmp (&a, &b, sizeof (tt::RLane)) == 0; }
    std::string text (const tt::State& s) { return tt::json::write (tt::toJson (s)); }

    bool sameSnd (const tt::Snd& a, const tt::Snd& b)
    {
        return a.pitch == b.pitch && a.decay == b.decay && a.tone == b.tone && a.space == b.space;
    }
}

TEST_CASE ("session: a new session is the page before the first source", "[session]")
{
    Session s (1);
    CHECK (s.slices().empty());
    CHECK_FALSE (s.hasSource());
    CHECK (s.kitSeed() == 1u);
    CHECK (s.family().empty());
    CHECK (s.undoDepth() == 0);
    CHECK (s.randCalls() == 0);
    CHECK (s.rhythm() == nullptr);
    CHECK (s.main() == nullptr);
    CHECK_FALSE (s.undo());
    CHECK_FALSE (s.redo());
    CHECK_FALSE (s.stepClick (0, 0));          // no view yet (index.html:736)
    CHECK_FALSE (s.takeChild (0));
    CHECK_FALSE (s.sliceFav (0));
    CHECK_FALSE (s.setStyle (tt::kSource));    // no rhythm: the chip is disabled
    // wrong indexes do nothing
    s.toggleLock (-1);
    s.toggleMute (5);
    CHECK_FALSE (s.setLock (9, true));
    CHECK (s.undoDepth() == 0);
}

TEST_CASE ("session: setSource makes a beat, a family and empty stacks", "[session]")
{
    Session s = base();
    CHECK (s.hasSource());
    CHECK (s.slices().size() > 5);
    CHECK (s.family().size() == Session::kFamilySize);
    CHECK (s.undoDepth() == 0);
    CHECK (s.redoDepth() == 0);
    REQUIRE (s.main() != nullptr);
    CHECK (s.main()->pat.steps == s.state().bars * 16);
    std::size_t inKit = 0;
    for (const auto& k : s.state().kit) inKit += k.size();
    CHECK (inKit > 0);
    CHECK (inKit <= static_cast<std::size_t> (s.state().kitSize));
}

TEST_CASE ("session: undo gives S and R back bit for bit, redo the other way", "[session]")
{
    Session s = base();
    const std::string s0 = text (s.state());
    const tt::RSet r0 = s.rset();

    s.dice();
    const std::string s1 = text (s.state());
    const tt::RSet r1 = s.rset();
    CHECK (s.undoDepth() == 1);
    CHECK_FALSE (sameBits (r0, r1));

    s.nudge();
    s.soundDiceBtn();
    CHECK (s.sliceFav (0));
    CHECK (s.stepClick (1, 3));
    const std::string s5 = text (s.state());
    const tt::RSet r5 = s.rset();
    CHECK (s.undoDepth() == 5);

    for (int i = 0; i < 4; ++i) CHECK (s.undo());
    CHECK (text (s.state()) == s1);
    CHECK (sameBits (s.rset(), r1));
    CHECK_FALSE (s.sliceFlags (0).fav);        // the flags of the slices come back too
    CHECK (s.undo());
    CHECK (text (s.state()) == s0);
    CHECK (sameBits (s.rset(), r0));
    CHECK_FALSE (s.undo());
    CHECK (s.redoDepth() == 5);

    for (int i = 0; i < 5; ++i) CHECK (s.redo());
    CHECK_FALSE (s.redo());
    CHECK (text (s.state()) == s5);
    CHECK (sameBits (s.rset(), r5));
    CHECK (s.sliceFlags (0).fav);

    // a new action clears redo
    CHECK (s.undo());
    CHECK (s.redoDepth() == 1);
    s.toggleMute (2);
    CHECK (s.redoDepth() == 0);
}

TEST_CASE ("session: the undo stack holds 200 steps", "[session]")
{
    Session s = base();
    for (int i = 0; i < 230; ++i) s.toggleMute (i % tt::kLanes);
    CHECK (s.undoDepth() == Session::kUndoMax);
    int undone = 0;
    while (s.undo()) ++undone;
    CHECK (undone == 200);
}

TEST_CASE ("session: a locked lane keeps its R, kit and sound through the dice", "[session]")
{
    Session s = base();
    // lane 0 (tups) and lane 2 (percs) locked; make sure the sound of a locked lane is not the neutral one
    s.soundDiceBtn();
    s.toggleLock (0);
    s.toggleLock (2);
    const tt::State before = s.state();
    const tt::RSet r = s.rset();

    for (int i = 0; i < 4; ++i)
    {
        s.dice();
        for (const std::size_t l : { std::size_t (0), std::size_t (2) })
        {
            CHECK (sameBits (s.rset()[l], r[l]));
            CHECK (sameSnd (s.state().snd[l], before.snd[l]));
            if (! before.kit[l].empty()) CHECK (s.state().kit[l] == before.kit[l]);
            CHECK (s.state().lanes[l].lock);
        }
        // the hat figure and its rolls belong to the percs lane (index.html:1450)
        CHECK (s.state().hat == before.hat);
        CHECK (s.state().rolls == before.rolls);
        // a child of the family carries the locked lanes as they are
        for (const auto& child : s.family())
        {
            REQUIRE (child.has_value());
            CHECK (sameBits ((*child)[0], r[0]));
            CHECK (sameBits ((*child)[2], r[2]));
        }
    }
    CHECK_FALSE (sameBits (s.rset()[1], r[1]));
    CHECK_FALSE (sameBits (s.rset()[3], r[3]));

    s.nudge();
    CHECK (sameBits (s.rset()[0], r[0]));
    CHECK (sameBits (s.rset()[2], r[2]));

    // a new source drops the locks (index.html:1503)
    s.setSource (tt::demoSource ("junk drawer", 48000).x, "junk drawer demo");
    for (const auto& L : s.state().lanes) CHECK_FALSE (L.lock);
    CHECK (s.undoDepth() == 0);
}

TEST_CASE ("session: with the host's tempo a style does not touch the bpm", "[session]")
{
    Session s = base();
    s.setHostTempo (true);
    s.state().bpm = 133.25;
    const uint64_t calls = s.randCalls();
    s.applyStyle ("house", false);
    CHECK (s.state().bpm == 133.25);
    CHECK (s.state().style == "house");
    CHECK (s.randCalls() - calls == 2 + 40);   // skel, the hat figure, the litter; no call for the tempo
    s.grooveDice();
    s.dice();
    CHECK (s.state().bpm == 133.25);
    CHECK (s.setStyle ("trap"));
    s.setGenre ("edm");
    CHECK (s.state().bpm == 133.25);

    // the same for the tempo lock of the page
    s.setHostTempo (false);
    s.state().tempoLock = true;
    s.grooveDice();
    CHECK (s.state().bpm == 133.25);

    // and without both the tempo is a whole number inside the range of the style
    s.state().tempoLock = false;
    s.applyStyle ("house", false);
    const tt::StyleDef* house = tt::findStyle ("house");
    REQUIRE (house != nullptr);
    CHECK (s.state().bpm >= house->bpm[0]);
    CHECK (s.state().bpm <= house->bpm[1]);
    CHECK (s.state().bpm == static_cast<double> (static_cast<int> (s.state().bpm)));
}

TEST_CASE ("session: a step click forces the opposite of what plays, shift frees it", "[session]")
{
    Session s = base();
    const bool was = s.stepOn (0, 5);
    CHECK (s.stepClick (0, 5));
    CHECK (s.state().forced[0][5] == (was ? 0 : 1));
    CHECK (s.stepOn (0, 5) != was);
    s.dice();
    CHECK (s.stepOn (0, 5) != was);            // stays through the dice
    CHECK (s.stepClick (0, 5, true));
    CHECK (s.state().forced[0][5] == -1);
    CHECK_FALSE (s.stepClick (0, 5, true));    // already free: nothing, no undo step
    CHECK_FALSE (s.stepClick (0, 200));        // outside the pattern
    CHECK_FALSE (s.stepClick (0, -1));
    CHECK_FALSE (s.stepClick (7, 0));
    CHECK (s.stepClick (3, 9));
    s.freeSteps();
    CHECK (s.state().forced == tt::kNoForced);
}

TEST_CASE ("session: the flags of a slice and the kit", "[session]")
{
    Session s = base();
    const int n = static_cast<int> (s.slices().size());
    REQUIRE (n > 3);

    CHECK (s.sliceFav (1));
    CHECK (s.sliceFlags (1).fav);
    const int lane = s.sliceFlags (1).cls >= 0 ? s.sliceFlags (1).cls : s.slices()[1].autoLane;
    // a favourite is always played by its lane
    REQUIRE (s.main() != nullptr);
    bool in = false;
    for (const int id : s.main()->pools[static_cast<std::size_t> (lane)]) in = in || id == 1;
    CHECK (in);

    CHECK (s.sliceOff (1));                    // off drops fav
    CHECK (s.sliceFlags (1).off);
    CHECK_FALSE (s.sliceFlags (1).fav);
    for (const auto& k : s.state().kit)
        for (const int id : k) CHECK (id != 1);
    CHECK (s.sliceFav (1));                    // fav drops off
    CHECK_FALSE (s.sliceFlags (1).off);

    // the class goes round the five lanes and comes back to the automatic one (cls = null)
    const uint32_t seed = s.kitSeed();
    for (int i = 0; i < tt::kLanes - 1; ++i)
    {
        CHECK (s.sliceKindSource (2));
        CHECK (s.sliceFlags (2).cls == (s.slices()[2].autoLane + 1 + i) % tt::kLanes);
    }
    CHECK (s.sliceKindSource (2));
    CHECK (s.sliceFlags (2).cls == -1);
    CHECK (s.kitSeed() == seed);               // the source panel does not pick the kit again
    CHECK (s.sliceKind (2));
    CHECK (s.kitSeed() != seed);               // the kit panel does

    CHECK_FALSE (s.sliceKind (n));
    CHECK_FALSE (s.sliceOff (-1));
}

TEST_CASE ("session: JSON round trip", "[session]")
{
    Session a = base();
    a.dice();
    a.toggleLock (3);
    CHECK (a.sliceFav (2));
    CHECK (a.sliceOff (4));
    CHECK (a.sliceKindSource (0));
    CHECK (a.stepClick (2, 7));
    a.setHostTempo (true);
    a.state().bpm = 101.5;
    const std::string json = tt::json::write (a.toJson());

    std::string err;
    const Value parsed = tt::json::parse (json, err);
    REQUIRE (err.empty());

    // the way a project is loaded: the source first, then the JSON
    Session b (5);
    b.setSource (a.source(), "something else");
    REQUIRE (b.fromJson (parsed, err));
    CHECK (err.empty());
    CHECK (tt::json::write (b.toJson()) == json);
    CHECK (text (b.state()) == text (a.state()));
    CHECK (sameBits (b.rset(), a.rset()));
    CHECK (b.kitSeed() == a.kitSeed());
    CHECK (b.rngState() == a.rngState());
    CHECK (b.sourceName() == a.sourceName());
    CHECK (b.hostTempo());
    CHECK (b.undoDepth() == 0);
    REQUIRE (b.slices().size() == a.slices().size());
    for (std::size_t i = 0; i < a.slices().size(); ++i) CHECK (b.sliceFlags (i) == a.sliceFlags (i));
    // the same random stream from here on: the next dice gives the same beat
    a.dice();
    b.dice();
    CHECK (text (b.state()) == text (a.state()));
    CHECK (sameBits (b.rset(), a.rset()));

    // the other way round: the JSON first, the source after it, no dice at all
    Session c (9);
    REQUIRE (c.fromJson (parsed, err));
    const uint32_t rng = c.rngState();
    c.restoreSource (base().source(), "kitchen demo");
    CHECK (c.rngState() == rng);
    CHECK (tt::json::write (c.toJson()) == json);

    // a session that was cut with another sensitivity is cut again before the flags are applied
    Session d (11);
    d.setSource (base().source(), "x");
    d.reslice (0.2);
    REQUIRE (d.fromJson (parsed, err));
    REQUIRE (d.slices().size() == a.slices().size());
    for (std::size_t i = 0; i < d.slices().size(); ++i)
    {
        CHECK (d.slices()[i].start == base().slices()[i].start);
        if (i == 2) CHECK (d.sliceFlags (i).fav);
    }

    // the family and the stacks are not in the JSON
    CHECK_FALSE (parsed.has ("family"));
    CHECK_FALSE (parsed.has ("undo"));
}

TEST_CASE ("session: fromJson does not trust its input", "[session]")
{
    Session a = base();
    a.dice();
    const std::string good = tt::json::write (a.toJson());
    const std::string before = good;
    std::string err;

    const auto rejected = [&] (const std::string& jsonText)
    {
        std::string perr;
        const Value v = tt::json::parse (jsonText, perr);
        if (! perr.empty()) return true;                       // not even JSON
        Session s = a;
        std::string e;
        const bool ok = s.fromJson (v, e);
        if (ok) return false;
        CHECK_FALSE (e.empty());
        CHECK (tt::json::write (s.toJson()) == before);         // a failed load changes nothing
        CHECK (s.undoDepth() == a.undoDepth());
        return true;
    };

    CHECK (rejected ("null"));
    CHECK (rejected ("[]"));
    CHECK (rejected ("42"));
    CHECK (rejected ("{}"));
    CHECK (rejected (R"({"S":{},"R":[]})"));
    CHECK (rejected (R"({"S":[],"R":{}})"));
    CHECK (rejected (R"({"version":2,"S":{},"R":[]})"));

    // one field of a good session replaced by junk
    const auto with = [&] (const char* key, const char* value)
    {
        std::string perr;
        Value v = tt::json::parse (good, perr);
        std::string verr;
        v.set (key, tt::json::parse (value, verr));
        REQUIRE (verr.empty());
        return tt::json::write (v);
    };
    CHECK (rejected (with ("kitSeed", "-1")));
    CHECK (rejected (with ("kitSeed", "1.5")));
    CHECK (rejected (with ("kitSeed", "4294967296")));
    CHECK (rejected (with ("rng", "\"x\"")));
    CHECK (rejected (with ("sl", "{}")));
    CHECK (rejected (with ("sl", "[[null,false]]")));
    CHECK (rejected (with ("sl", "[[\"drums\",false,false]]")));
    CHECK (rejected (with ("sl", "[[1,false,false]]")));
    CHECK (rejected (with ("srcName", "5")));
    CHECK (rejected (with ("hostTempo", "\"yes\"")));
    CHECK (rejected (with ("R", "[[1,2,3]]")));
    CHECK (rejected (with ("S", R"({"bpm":"fast"})")));
    CHECK (rejected (with ("S", R"({"dirt":{"amt":0,"ch":"loud"}})")));

    // every cut of the text: either not JSON, or refused, or a session that still works
    for (std::size_t n = 0; n < good.size(); n += 997)
    {
        std::string perr;
        const Value v = tt::json::parse (good.substr (0, n), perr);
        if (! perr.empty()) continue;
        Session s = a;
        std::string e;
        (void) s.fromJson (v, e);
    }

    // values outside their ranges are pulled back in, and the session goes on working
    {
        std::string perr;
        Value v = tt::json::parse (good, perr);
        std::string verr;
        const Value junkS = tt::json::parse (
            R"({"bpm":5,"bars":3,"swing":9,"swingGrid":3,"sens":-4,"kitSize":60,"style":"no such style","hat":"no such hat",
                "kit":[[99999,7],[],[],[],[]],"curves":{"density":[],"offbeat":[{"x":7,"y":-7}],"repeat":[{"x":0,"y":0.5},{"x":1,"y":0.5}]},
                "dirt":{"amt":50,"ch":"fold"}})", verr);
        REQUIRE (verr.empty());
        v.set ("S", junkS);
        Session s = a;
        std::string e;
        REQUIRE (s.fromJson (v, e));
        CHECK (s.state().bpm == 20.0);
        CHECK (s.state().bars == 4);
        CHECK (s.state().swing == 1.0);
        CHECK (s.state().swingGrid == 16);
        CHECK (s.state().sens == 0.0);
        CHECK (s.state().kitSize == 8);
        CHECK (s.state().dirt.amt == 1.0);
        CHECK (s.state().dirt.ch == "fold");
        CHECK (s.state().curves.density.size() >= 2);
        CHECK (s.state().curves.offbeat.size() >= 2);
        REQUIRE (s.main() != nullptr);
        s.dice();
        s.nudge();
        CHECK (s.undo());
        CHECK (s.main() != nullptr);
    }
}

TEST_CASE ("session: reslice keeps the locks and the stacks, drops the flags", "[session]")
{
    Session s = base();
    CHECK (s.sliceFav (0));
    s.toggleLock (1);
    const std::size_t depth = s.undoDepth();
    const uint64_t calls = s.randCalls();
    s.reslice (0.9);
    CHECK (s.state().sens == 0.9);
    CHECK (s.undoDepth() == depth + 1);
    CHECK (s.randCalls() == calls);            // the same kit seed, no random call
    CHECK (s.state().lanes[1].lock);
    for (std::size_t i = 0; i < s.slices().size(); ++i) CHECK_FALSE (s.sliceFlags (i).fav);

    Session none (3);
    none.reslice (0.4);                        // no source: only the sensitivity and the undo step
    CHECK (none.state().sens == 0.4);
    CHECK (none.undoDepth() == 1);
    CHECK (none.slices().empty());
}

TEST_CASE ("session: undo of a sensitivity change brings the old slices back", "[session]")
{
    Session s = base();
    const std::size_t n0 = s.slices().size();
    std::vector<tt::SliceFlags> flags0;
    for (std::size_t i = 0; i < n0; ++i) flags0.push_back (s.sliceFlags (i));
    const double sens0 = s.state().sens;

    for (const double sens : { 0.05, 0.95 })
    {
        Session t = s;
        t.reslice (sens);
        REQUIRE (t.undo());
        CHECK (t.state().sens == sens0);
        REQUIRE (t.slices().size() == n0);       // the cut of the slider, not of the undone change
        for (std::size_t i = 0; i < n0; ++i)
        {
            CHECK (t.sliceFlags (i).cls == flags0[i].cls);
            CHECK (t.sliceFlags (i).off == flags0[i].off);
            CHECK (t.sliceFlags (i).fav == flags0[i].fav);
        }

        // and the saved project reads back to the same cut: no second cut with other flags
        std::string err;
        const Value parsed = tt::json::parse (tt::json::write (t.toJson()), err);
        REQUIRE (err.empty());
        Session u (1);
        u.setSource (base().source(), "kitchen demo");
        REQUIRE (u.fromJson (parsed, err));
        REQUIRE (u.slices().size() == n0);
        for (std::size_t i = 0; i < n0; ++i) CHECK (u.sliceFlags (i) == flags0[i]);
    }
}

TEST_CASE ("session: a new sound starts with the stutter of a new beat", "[session]")
{
    Session s = base();
    s.state().tape.rat = 0.333;
    s.state().tape.pitch = 10;
    s.setSource (tt::demoSource ("junk drawer", 48000).x, "junk drawer demo");
    CHECK (s.state().tape.rat == tt::Tape {}.rat);
    CHECK (s.state().tape.pitch == 10);   // the rest of the tape stays as it was set
}
