#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/json.h"
#include "core/rng.h"
#include "core/state_json.h"
#include "core/types.h"
#include "support/jsondiff.h"

using namespace tt;
using tt::json::Value;

namespace {

uint64_t bits(double d) { return std::bit_cast<uint64_t>(d); }

std::string text(const Value& v) { return json::write(v); }

Value parseOk(const std::string& s) {
    std::string err;
    Value v = json::parse(s, err);
    REQUIRE(err.empty());
    return v;
}

// A State built by hand: every field away from the default, awkward doubles on purpose.
State handState() {
    State s;
    s.bpm = 97.3;
    s.bars = 2;
    s.swing = 1.0 / 3.0;
    s.swingGrid = 8;
    s.tight = 0.1;
    s.sens = 0.7;
    s.push = 5e-324;                       // the smallest subnormal
    s.style = "trap \"quoted\" \\ \xD0\xB6";  // quotes, backslash, UTF-8
    s.skel = 1.7976931348623157e308;       // DBL_MAX
    s.hat = "free";
    s.rolls = 0.30000000000000004;
    s.tempoLock = true;
    s.kitSize = 5;
    s.kit[0] = {3, 1, 4};
    s.kit[1] = {};
    s.kit[2] = {0};
    s.kit[3] = {15, 9, 2, 6};
    s.kit[4] = {5};
    for (int l = 0; l < kLanes; ++l) {
        s.snd[l] = Snd{l - 2.5, 1.0 + l / 7.0, -0.25 * l, 0.125 * l};
        s.lanes[l] = LaneState{-3.0 * l + 0.1, l % 2 == 0, l == 3, 1.0 / (l + 1)};
    }
    s.tape = Tape{0.42, 0.11, 0.13, 2.5, {true, false, true, false, true}};
    s.dirt = Dirt{0.33, "fold"};
    s.curves.density = {{0, 0.5}, {0.25, 0.8}, {1, 0.1}};
    s.curves.offbeat = {{0, 0}, {1, 1}};
    s.curves.repeat = {{0, 1e-9}, {0.5, 0.5}, {0.75, 0.9}, {1, 1}};
    s.forced[0][0] = 1;
    s.forced[0][5] = 0;
    s.forced[2][63] = 1;
    s.forced[4][32] = 0;
    return s;
}

Pattern handPattern() {
    Pattern p;
    p.steps = 32;
    p.sd = 60.0 / 92 / 4;
    p.dur = p.steps * p.sd;
    for (int l = 0; l < kLanes; ++l) {
        auto& lp = p.lanes[l];
        lp.on.assign(p.steps, 0);
        lp.rep.assign(p.steps, 0);
        for (int s = 0; s < p.steps; ++s) {
            lp.on[s] = (s * (l + 3)) % 5 == 0;
            lp.rep[s] = s >= 16 && lp.on[s];
        }
    }
    auto& h = p.lanes[2].hits;
    Hit a;
    a.s = 0; a.t = 0.0; a.slice = 7; a.gain = 0.85; a.rate = 1; a.forced = true;
    Hit b;
    b.s = 5; b.t = 0.4 / 3; b.rep = true; b.slice = -1; b.gain = 0.2; b.rev = true; b.rat = 3;
    b.rate = std::pow(2.0, -5.0 / 12); b.semis = -5;
    Hit c;
    c.s = 31; c.t = 2.7; c.slice = 0; c.gain = 0.15; c.rat = 2; c.rate = 1.5; c.semis = 7; c.roll = 3; c.of = 4;
    Hit d;
    d.s = 12; d.t = 0.01 + 1e-17; d.slice = 123456; d.gain = 0.6; d.sub = 2;
    h = {a, b, c, d};
    p.lanes[0].hits = {a};
    return p;
}

void checkPatternEqual(const Pattern& a, const Pattern& b) {
    CHECK(a.steps == b.steps);
    CHECK(bits(a.sd) == bits(b.sd));
    CHECK(bits(a.dur) == bits(b.dur));
    for (int l = 0; l < kLanes; ++l) {
        CHECK(a.lanes[l].on == b.lanes[l].on);
        CHECK(a.lanes[l].rep == b.lanes[l].rep);
        REQUIRE(a.lanes[l].hits.size() == b.lanes[l].hits.size());
        for (std::size_t i = 0; i < a.lanes[l].hits.size(); ++i) {
            const Hit& x = a.lanes[l].hits[i];
            const Hit& y = b.lanes[l].hits[i];
            CHECK(x.s == y.s);
            CHECK(bits(x.t) == bits(y.t));
            CHECK(x.rep == y.rep);
            CHECK(x.forced == y.forced);
            CHECK(x.slice == y.slice);
            CHECK(bits(x.gain) == bits(y.gain));
            CHECK(x.rev == y.rev);
            CHECK(x.rat == y.rat);
            CHECK(bits(x.rate) == bits(y.rate));
            CHECK(x.semis == y.semis);
            CHECK(x.roll == y.roll);
            CHECK(x.of == y.of);
            CHECK(x.sub == y.sub);
        }
    }
}

// Copy of v where the node number `target` (depth first, the root is 0) is replaced by repl.
Value replaceNode(const Value& v, std::size_t& counter, std::size_t target, const Value& repl) {
    if (counter++ == target) return repl;
    if (v.isArray()) {
        Value out = Value::array();
        for (const Value& e : v.items()) out.push(replaceNode(e, counter, target, repl));
        return out;
    }
    if (v.isObject()) {
        Value out = Value::object();
        for (const auto& m : v.members()) out.set(m.first, replaceNode(m.second, counter, target, repl));
        return out;
    }
    return v;
}

std::size_t countNodes(const Value& v) {
    std::size_t n = 1;
    if (v.isArray()) for (const Value& e : v.items()) n += countNodes(e);
    if (v.isObject()) for (const auto& m : v.members()) n += countNodes(m.second);
    return n;
}

// Every node of `good` replaced in turn by values of another type and by a few edge values: the reader must give a
// result (true or false) and never crash; under ASan this also catches reads outside of the arrays.
template <typename T>
void mutateAll(const Value& good) {
    Value arr = Value::array();
    arr.push(Value(1));
    Value obj = Value::object();
    obj.set("x", Value("y"));
    const Value repls[] = {Value(),          Value(true),   Value("text"),  Value(-1),
                           Value(0.5),       Value(1e300),  Value(2147483648.0), Value(-2147483649.0),
                           Value::array(),   arr,           Value::object(), obj};
    const std::size_t n = countNodes(good);
    for (std::size_t i = 0; i < n; ++i) {
        for (const Value& r : repls) {
            std::size_t c = 0;
            const Value bad = replaceNode(good, c, i, r);
            T out{};
            std::string err;
            const bool ok = fromJson(bad, out, err);
            if (!ok) REQUIRE_FALSE(err.empty());
        }
    }
}

}  // namespace

// ---------------------------------------------------------------------------------------------------- round trips

TEST_CASE("state_json: numbers survive write and read bit for bit", "[state_json]")
{
    Rng r(42);
    std::vector<double> samples = {0.1, 1.0 / 3.0, 5e-324, 2.2250738585072014e-308, 1.7976931348623157e308, 123456789.123456789,
                                   9007199254740993.0, 4503599627370497.5, 0.30000000000000004, 1e21, 1e-7, 100.0, -2.5e-12};
    for (int i = 0; i < 20000; ++i) {
        uint64_t u = (static_cast<uint64_t>(r() * 4294967296.0) << 32) | static_cast<uint64_t>(r() * 4294967296.0);
        const double d = std::bit_cast<double>(u);
        if (std::isfinite(d)) samples.push_back(d);                       // random bit patterns
        samples.push_back(r() * 1e3);                                    // typical values
    }
    for (double d : samples) {
        const std::string t = json::write(Value(d));
        std::string err;
        const Value v = json::parse(t, err);
        REQUIRE(err.empty());
        if (d == 0) REQUIRE(v.asNum() == 0);  // -0 is written as 0 (JSON.stringify does the same)
        else REQUIRE(bits(v.asNum()) == bits(d));
    }
}

TEST_CASE("state_json: State round trip is exact", "[state_json]")
{
    const State s = handState();
    const Value j = toJson(s);
    const std::string t = text(j);
    State back;
    std::string err;
    REQUIRE(fromJson(parseOk(t), back, err));
    CHECK(err.empty());
    CHECK(text(toJson(back)) == t);
    CHECK(back.bpm == 97.3);
    CHECK(bits(back.swing) == bits(1.0 / 3.0));
    CHECK(bits(back.push) == bits(5e-324));
    CHECK(bits(back.skel) == bits(1.7976931348623157e308));
    CHECK(back.style == s.style);
    CHECK(back.kit[3] == std::vector<int>{15, 9, 2, 6});
    CHECK(back.kit[1].empty());
    CHECK(back.tape.lanes == s.tape.lanes);
    CHECK(back.dirt.ch == "fold");
    CHECK(back.lanes[3].lock);
    CHECK(back.curves.repeat.size() == 4);
    CHECK(bits(back.curves.repeat[0].y) == bits(1e-9));
    CHECK(back.forced == s.forced);
    CHECK(back.forced[0][1] == -1);
    CHECK(back.forced[2][63] == 1);
}

TEST_CASE("state_json: State JS field names and forced null", "[state_json]")
{
    const Value j = toJson(handState());
    for (const char* k : {"bpm", "bars", "swing", "swingGrid", "tight", "sens", "push", "style", "skel", "hat", "rolls",
                          "tempoLock", "kitSize", "kit", "snd", "tape", "dirt", "lanes", "curves", "forced"})
        CHECK(j.has(k));
    CHECK(j.arr("forced").size() == 5);
    CHECK(j.arr("forced")[0].items().size() == 64);
    CHECK(j.arr("forced")[0].items()[0].asNum(-9) == 1);
    CHECK(j.arr("forced")[0].items()[1].isNull());   // forced null = -1
    CHECK(j.arr("forced")[0].items()[5].asNum(-9) == 0);
    CHECK(j.obj("tape").arr("lanes").size() == 5);
    CHECK(j.obj("curves").has("density"));
}

TEST_CASE("state_json: default State round trip, absent fields keep the defaults", "[state_json]")
{
    const State def;
    State back;
    std::string err;
    // An absent field keeps the value `out` had, so an empty object leaves a default State as it is.
    REQUIRE(fromJson(parseOk("{}"), back, err));
    CHECK(text(toJson(back)) == text(toJson(def)));
    REQUIRE(fromJson(toJson(def), back, err));
    CHECK(text(toJson(back)) == text(toJson(def)));
    // only some fields
    CHECK_FALSE(fromJson(parseOk(R"({"bpm":120,"style":"trap","forced":[[null,1],null,null,null,null]})"), back, err));
    CHECK(err.find("forced[0]") == 0);  // forced[0] has 2 elements, 64 are required
    State part;
    REQUIRE(fromJson(parseOk(R"({"bpm":120,"style":"trap","tape":{"amt":0.9}})"), part, err));
    CHECK(part.bpm == 120);
    CHECK(part.style == "trap");
    CHECK(part.tape.amt == 0.9);
    CHECK(part.tape.rev == 0.12);  // the rest of tape stays default
    CHECK(part.swingGrid == 16);
}

TEST_CASE("state_json: RSet filled from Rng(2) round trip is exact", "[state_json]")
{
    RSet r{};
    Rng rng(2);
    for (int l = 0; l < kLanes; ++l)
        for (int k = 0; k < kRKeys; ++k)
            for (int s = 0; s < kMaxSteps; ++s) r[l].k[k][s] = rng();  // lane, key, step (dsp.js:584-589)
    const Value j = toJson(r);
    REQUIRE(j.isArray());
    CHECK(j.size() == 5);
    CHECK(j.items()[0].has("hit"));
    CHECK(j.items()[4].has("rol"));
    RSet back{};
    std::string err;
    REQUIRE(fromJson(parseOk(text(j)), back, err));
    for (int l = 0; l < kLanes; ++l)
        for (int k = 0; k < kRKeys; ++k)
            for (int s = 0; s < kMaxSteps; ++s) REQUIRE(bits(back[l].k[k][s]) == bits(r[l].k[k][s]));
}

TEST_CASE("state_json: Rhythm round trip is exact", "[state_json]")
{
    Rhythm r;
    r.bpm = 87;
    r.fit = 0.7123456789012345;
    Rng rng(9);
    for (auto& row : r.base)
        for (auto& v : row) v = rng();
    const Value j = toJson(r);
    CHECK(j.obj("base").has("texture"));  // an object keyed by lane names
    Rhythm back;
    std::string err;
    REQUIRE(fromJson(parseOk(text(j)), back, err));
    CHECK(back.bpm == 87);
    CHECK(bits(back.fit) == bits(r.fit));
    for (int l = 0; l < kLanes; ++l)
        for (int p = 0; p < 16; ++p) REQUIRE(bits(back.base[l][p]) == bits(r.base[l][p]));
}

TEST_CASE("state_json: Pattern with hits round trip is exact", "[state_json]")
{
    const Pattern p = handPattern();
    const Value j = toJson(p);
    const auto& hv = j.arr("lanes")[2].arr("hits");
    REQUIRE(hv.size() == 4);
    CHECK(hv[0].num("slice", -9) == 7);
    REQUIRE(hv[1].has("slice"));
    CHECK(hv[1].find("slice")->isNull());            // slice null = -1
    CHECK_FALSE(hv[0].has("roll"));                  // absent roll, of, sub = 0
    CHECK_FALSE(hv[0].has("sub"));
    CHECK(hv[2].num("roll") == 3);
    CHECK(hv[2].num("of") == 4);
    CHECK(hv[3].num("sub") == 2);
    Pattern back;
    std::string err;
    REQUIRE(fromJson(parseOk(text(j)), back, err));
    checkPatternEqual(p, back);
}

TEST_CASE("state_json: Slice metadata and Feat round trip, NaN is null", "[state_json]")
{
    Slice s;
    s.id = 4; s.start = 1234; s.end = 50000; s.autoLane = 2; s.cls = 0; s.off = true; s.fav = true;
    s.strength = 0.9573220610618591; s.pre = 0.0011550655888922115; s.score = 1.5;
    s.feat.lowR = 5.39175003358748e-06; s.feat.centroid = 15441.575399464413; s.feat.f0 = 94.48818897637796;
    s.feat.flat = std::numeric_limits<double>::quiet_NaN();    // a JS non-number
    for (int i = 0; i < 9; ++i) s.feat.low[i] = 0.1 * (i + 1) / 3;
    for (int i = 0; i < 5; ++i) { s.feat.nb[i] = 1.0 / (i + 2); s.fv[i] = i * 0.25; }
    s.data = {0.5f, -0.25f};
    s.rev = {-0.25f, 0.5f};
    const Value j = toJson(s);
    CHECK(j.str("auto") == "percs");
    CHECK(j.str("cls") == "tups");
    REQUIRE(j.obj("feat").has("flat"));
    CHECK(j.obj("feat").obj("flat").isNull());
    CHECK_FALSE(j.has("data"));
    Slice back;
    back.data = {1.0f};        // data and rev are left as they are
    back.rev = {2.0f};
    std::string err;
    REQUIRE(fromJson(parseOk(text(j)), back, err));
    CHECK(back.id == 4);
    CHECK(back.start == 1234);
    CHECK(back.end == 50000);
    CHECK(back.autoLane == 2);
    CHECK(back.cls == 0);
    CHECK(back.off);
    CHECK(back.fav);
    CHECK(bits(back.strength) == bits(s.strength));
    CHECK(bits(back.pre) == bits(s.pre));
    CHECK(std::isnan(back.feat.flat));
    CHECK(bits(back.feat.centroid) == bits(s.feat.centroid));
    for (int i = 0; i < 9; ++i) CHECK(bits(back.feat.low[i]) == bits(s.feat.low[i]));
    for (int i = 0; i < 5; ++i) { CHECK(bits(back.feat.nb[i]) == bits(s.feat.nb[i])); CHECK(back.fv[i] == s.fv[i]); }
    CHECK(back.score == 1.5);
    CHECK(back.data == std::vector<float>{1.0f});
    CHECK(back.rev == std::vector<float>{2.0f});

    Slice manual;  // cls null = -1, a golden slice has no fv and score
    REQUIRE(fromJson(parseOk(R"({"id":0,"start":7152,"end":28608,"auto":"tones","cls":null,"feat":{"lowNew":0.5}})"), manual, err));
    CHECK(manual.cls == -1);
    CHECK(manual.autoLane == 3);
    CHECK(manual.feat.lowNew == 0.5);
    CHECK(manual.score == 0);
}

// ---------------------------------------------------------------------------------------------------- broken input

TEST_CASE("state_json: wrong types and sizes give an error with a path, out stays as it was", "[state_json][robust]")
{
    State s = handState();
    const std::string before = text(toJson(s));
    std::string err;
    auto bad = [&](const char* json, const char* where) {
        INFO(json);
        CHECK_FALSE(fromJson(parseOk(json), s, err));
        CHECK(err.find(where) == 0);
        CHECK(text(toJson(s)) == before);
    };
    bad(R"({"bpm":"fast"})", "bpm: expected a number");
    bad(R"({"bpm":0})", "bpm");
    bad(R"({"bpm":-3})", "bpm");
    bad(R"({"bars":2.5})", "bars");
    bad(R"({"bars":5})", "bars");
    bad(R"({"bars":0})", "bars");
    bad(R"({"swingGrid":null})", "swingGrid");
    bad(R"({"style":5})", "style: expected a string");
    bad(R"({"tempoLock":1})", "tempoLock: expected true or false");
    bad(R"({"kit":[[1],[2]]})", "kit: expected an array of 5");
    bad(R"({"kit":[[1],[2],[3],[4],["x"]]})", "kit[4][0]");
    bad(R"({"kit":[[1],[2],[3],[4],[-1]]})", "kit[4][0]");
    bad(R"({"kit":[[1],[2],[3],[4],5]})", "kit[4]");
    bad(R"({"snd":[{},{},{},{},{"pitch":"x"}]})", "snd[4].pitch");
    bad(R"({"tape":{"lanes":[true,false]}})", "tape.lanes");
    bad(R"({"tape":{"lanes":[true,false,true,false,1]}})", "tape.lanes[4]");
    bad(R"({"dirt":{"ch":"loud"}})", "dirt.ch");
    bad(R"({"lanes":{}})", "lanes");
    bad(R"({"curves":{"density":[{"x":0,"y":"a"}]}})", "curves.density[0].y");
    bad(R"({"curves":{"repeat":[1]}})", "curves.repeat[0]");
    bad(R"({"forced":[[],[],[],[],[]]})", "forced[0]");
    bad(R"([])", "value: expected an object");
    bad(R"("state")", "value: expected an object");
    bad(R"(null)", "value: expected an object");
    // forced with a wrong element
    std::string t = text(toJson(State{}));
    const std::string needle = "[null,null";
    t.replace(t.find(needle) + 1, 4, "7");  // the first forced element becomes 7
    CHECK_FALSE(fromJson(parseOk(t), s, err));
    CHECK(err.find("forced[0][0]") == 0);
    CHECK(text(toJson(s)) == before);
}

TEST_CASE("state_json: RSet, Rhythm, Pattern and Slice reject wrong input", "[state_json][robust]")
{
    std::string err;
    RSet r{};
    CHECK_FALSE(fromJson(parseOk("[]"), r, err));
    CHECK(err.find("expected an array of 5") != std::string::npos);
    CHECK_FALSE(fromJson(parseOk(R"([{},{},{},{},{"hit":[1,2,3]}])"), r, err));
    CHECK(err.find("[4].hit") == 0);
    CHECK_FALSE(fromJson(parseOk(R"({"hit":1})"), r, err));

    Rhythm rh;
    CHECK_FALSE(fromJson(parseOk(R"({"bpm":"x"})"), rh, err));
    CHECK_FALSE(fromJson(parseOk(R"({"base":{"tups":[1,2]}})"), rh, err));
    CHECK(err.find("base.tups") == 0);
    CHECK_FALSE(fromJson(parseOk(R"({"bpm":88.5})"), rh, err));

    Pattern p;
    CHECK_FALSE(fromJson(parseOk(R"({"steps":65})"), p, err));
    CHECK_FALSE(fromJson(parseOk(R"({"steps":-1})"), p, err));
    CHECK_FALSE(fromJson(parseOk(R"({"steps":16,"lanes":[{"on":[true]},{},{},{},{}]})"), p, err));
    CHECK(err.find("lanes[0].on") == 0);
    // a hit outside of the steps, a wrong rat, a wrong sub
    const std::string head = R"({"steps":16,"lanes":[{"hits":[)";
    const std::string tail = R"(]},{},{},{},{}]})";
    CHECK_FALSE(fromJson(parseOk(head + R"({"s":16})" + tail), p, err));
    CHECK(err.find("lanes[0].hits[0].s") == 0);
    CHECK_FALSE(fromJson(parseOk(head + R"({"s":-1})" + tail), p, err));
    CHECK_FALSE(fromJson(parseOk(head + R"({"s":1,"rat":4})" + tail), p, err));
    CHECK_FALSE(fromJson(parseOk(head + R"({"s":1,"sub":3})" + tail), p, err));
    CHECK_FALSE(fromJson(parseOk(head + R"({"s":1,"slice":-2})" + tail), p, err));
    CHECK(fromJson(parseOk(head + R"({"s":15,"slice":null})" + tail), p, err));
    CHECK(p.lanes[0].on.size() == 16);  // on and rep come out as long as steps even when absent
    CHECK(p.lanes[4].rep.size() == 16);

    Slice s;
    CHECK_FALSE(fromJson(parseOk(R"({"auto":"drums"})"), s, err));
    CHECK(err.find("auto") == 0);
    CHECK_FALSE(fromJson(parseOk(R"({"auto":null})"), s, err));
    CHECK_FALSE(fromJson(parseOk(R"({"cls":"x"})"), s, err));
    CHECK_FALSE(fromJson(parseOk(R"({"start":-1})"), s, err));
    CHECK_FALSE(fromJson(parseOk(R"({"end":1e12})"), s, err));
    CHECK_FALSE(fromJson(parseOk(R"({"feat":{"low":[1,2,3]}})"), s, err));
    CHECK_FALSE(fromJson(parseOk(R"({"feat":{"centroid":"x"}})"), s, err));
    CHECK_FALSE(fromJson(parseOk(R"({"fv":[1,null,3,4,5]})"), s, err));
}

TEST_CASE("state_json: a truncated JSON text never gets through to a crash", "[state_json][robust]")
{
    // every prefix of a written State, Pattern and RSet: either the parser refuses it or fromJson gives a result
    const std::string texts[] = {text(toJson(handState())), text(toJson(handPattern()))};
    for (const std::string& full : texts) {
        for (std::size_t n = 0; n < full.size(); n += 7) {
            std::string perr;
            const Value v = json::parse(std::string_view(full).substr(0, n), perr);
            if (!perr.empty()) continue;
            State s;
            Pattern p;
            std::string err;
            (void)fromJson(v, s, err);
            (void)fromJson(v, p, err);
        }
        std::string perr;
        (void)json::parse(std::string_view(full).substr(0, full.size() - 1), perr);
        CHECK_FALSE(perr.empty());
    }
}

TEST_CASE("state_json: replacing any node by another type never crashes", "[state_json][robust]")
{
    mutateAll<State>(toJson(handState()));
    mutateAll<Pattern>(toJson(handPattern()));
    mutateAll<Rhythm>(toJson(Rhythm{}));
    Slice s;
    s.autoLane = 1;
    mutateAll<Slice>(toJson(s));
    mutateAll<Feat>(toJson(Feat{}));
}

TEST_CASE("state_json: a mutated RSet never crashes", "[state_json][robust]")
{
    RSet r{};
    // 5 * 9 arrays of 64: the mutation of every node would be 2900 nodes x 12 copies; replace the 5 + 45 containers and
    // some elements only
    const Value good = toJson(r);
    const std::size_t n = countNodes(good);
    for (std::size_t i = 0; i < n; i += (i < 60 ? 1 : 37)) {
        for (const Value& rep : {Value(), Value("x"), Value::array(), Value::object(), Value(true)}) {
            std::size_t c = 0;
            RSet out{};
            std::string err;
            (void)fromJson(replaceNode(good, c, i, rep), out, err);
        }
    }
}

TEST_CASE("state_json: laneIndex", "[state_json]")
{
    CHECK(laneIndex("tups") == 0);
    CHECK(laneIndex("texture") == 4);
    CHECK(laneIndex("") == -1);
    CHECK(laneIndex("Tups") == -1);
}
