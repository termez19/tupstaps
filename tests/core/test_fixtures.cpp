#include <cmath>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/json.h"
#include "core/state_json.h"
#include "support/fixtures.h"
#include "support/golden.h"
#include "support/jsondiff.h"

namespace g = tt::test::golden;
using tt::json::Value;

namespace {

bool startsWith(const std::string& s, const char* p) { return s.rfind(p, 0) == 0; }

// analysis-<name>-<sr>-s<sens> (the slice cases): not analysis-bands-* and not analysis-env.
std::vector<Value> sliceCases() {
    std::vector<Value> out;
    for (const auto& c : g::cases("analysis")) {
        const std::string id = c.str("id");
        if (startsWith(id, "analysis-") && !startsWith(id, "analysis-bands-") && id != "analysis-env") out.push_back(c);
    }
    return out;
}

}  // namespace

// ------------------------------------------------------------------------------------------------ jsonDiff

TEST_CASE("jsondiff: equal values give an empty string", "[jsondiff]")
{
    std::string err;
    const Value a = tt::json::parse(R"({"a":[1,2.5,{"b":"x","c":null,"d":true}],"e":0})", err);
    const Value b = tt::json::parse(R"({"e":0,"a":[1,2.5,{"d":true,"c":null,"b":"x"}]})", err);  // key order does not matter
    CHECK(tt::test::jsonDiff(a, a, 0) == "");
    CHECK(tt::test::jsonDiff(a, b, 0) == "");
}

TEST_CASE("jsondiff: the path of the first difference", "[jsondiff]")
{
    std::string err;
    auto p = [&](const char* s) { return tt::json::parse(s, err); };
    auto d = [&](const char* a, const char* b, double tol = 1e-9) { return tt::test::jsonDiff(p(a), p(b), tol); };
    CHECK(d(R"({"a":[1,2,3]})", R"({"a":[1,2,4]})").find("a[2]") == 0);
    CHECK(d(R"({"a":{"b":[{"c":1}]}})", R"({"a":{"b":[{"c":2}]}})").find("a.b[0].c") == 0);
    CHECK(d(R"([1,[2,3]])", R"([1,[2,4]])").find("[1][1]") == 0);
    CHECK(d("1", "2").find("$") == 0);                                     // the root
    CHECK(d(R"({"a":1})", R"({"a":1,"b":2})").find("b") == 0);            // extra key on the right
    CHECK(d(R"({"a":1,"b":2})", R"({"a":1})").find("b") == 0);            // extra key on the left
    CHECK(d(R"({"a":1})", R"({"c":1})").find("a") == 0);
    CHECK(d("[1,2]", "[1,2,3]").find("array length") != std::string::npos);
    CHECK(d(R"({"a":1})", R"({"a":"1"})").find("number vs string") != std::string::npos);
    CHECK(d(R"({"a":null})", R"({"a":0})").find("a") == 0);
    CHECK(d(R"({"a":"x"})", R"({"a":"y"})").find("a") == 0);
    CHECK(d(R"({"a":true})", R"({"a":false})").find("a") == 0);
    CHECK(d("[]", "{}").find("array vs object") != std::string::npos);
}

TEST_CASE("jsondiff: numbers use a relative tolerance, the rest is exact", "[jsondiff]")
{
    using tt::json::Value;
    CHECK(tt::test::jsonDiff(Value(1.0), Value(1.0 + 1e-12), 1e-9) == "");
    CHECK(tt::test::jsonDiff(Value(1.0), Value(1.0 + 1e-6), 1e-9) != "");
    CHECK(tt::test::jsonDiff(Value(1e6), Value(1e6 + 1e-4), 1e-9) == "");   // relative, not absolute
    CHECK(tt::test::jsonDiff(Value(1e-6), Value(2e-6), 1e-9) != "");
    CHECK(tt::test::jsonDiff(Value(0.0), Value(1e-300), 1e-9) != "");       // zero against a tiny value is a difference
    CHECK(tt::test::jsonDiff(Value(0.0), Value(-0.0), 0) == "");
    CHECK(tt::test::jsonDiff(Value(1.0), Value(1.0 + 1e-12), 0) != "");     // tolerance 0 is exact
    CHECK(tt::test::jsonDiff(Value("a"), Value("a "), 1.0) != "");           // strings never use the tolerance
}

TEST_CASE("jsondiff: the State written by toJson compares with itself", "[jsondiff][state_json]")
{
    tt::State s;
    s.bpm = 101.5;
    s.forced[1][3] = 1;
    tt::State t = s;
    CHECK(tt::test::jsonDiff(tt::toJson(s), tt::toJson(t), 0) == "");
    t.forced[1][3] = 0;
    CHECK(tt::test::jsonDiff(tt::toJson(s), tt::toJson(t), 0).find("forced[1][3]") == 0);
    t = s;
    t.tape.amt += 1e-12;
    CHECK(tt::test::jsonDiff(tt::toJson(s), tt::toJson(t), 1e-9) == "");
    CHECK(tt::test::jsonDiff(tt::toJson(s), tt::toJson(t), 1e-15).find("tape.amt") == 0);
}

// ------------------------------------------------------------------------------------------------ loaders

TEST_CASE("fixtures: loadSlices reads the analysis cases of the reference", "[fixtures][golden]")
{
    const auto cases = sliceCases();
    if (cases.empty()) SKIP("no golden cases of kind analysis");
    CHECK(cases.size() == 15);
    for (const auto& c : cases) {
        const std::string id = c.str("id");
        INFO(id);
        const auto slices = tt::test::loadSlices(c);
        const Value result = g::loadJson(c.obj("files").str("result"));
        REQUIRE(slices.size() == result.arr("slices").size());
        CHECK_FALSE(slices.empty());
        const auto data = g::loadF32(g::goldenDir() / c.obj("files").str("data"));
        std::size_t total = 0;
        for (std::size_t i = 0; i < slices.size(); ++i) {
            const auto& s = slices[i];
            const auto& sj = result.arr("slices")[i];
            INFO("slice " << i);
            CHECK(s.id == static_cast<int>(i));  // id == index
            CHECK(s.id == static_cast<int>(sj.num("id")));
            CHECK(s.start == static_cast<int>(sj.num("start")));
            CHECK(s.end == static_cast<int>(sj.num("end")));
            CHECK(s.end > s.start);
            CHECK(s.autoLane == tt::laneIndex(sj.str("auto")));
            CHECK(s.cls == -1);
            CHECK_FALSE(s.off);
            CHECK_FALSE(s.fav);
            CHECK(s.strength == sj.num("strength"));
            CHECK(s.pre == sj.num("pre"));
            CHECK(s.feat.centroid == sj.obj("feat").num("centroid"));
            CHECK(s.feat.low[8] == sj.obj("feat").arr("low")[8].asNum());
            REQUIRE(s.data.size() == static_cast<std::size_t>(sj.num("dataLength")));
            REQUIRE(s.rev.size() == s.data.size());
            for (std::size_t k = 0; k < s.data.size(); ++k)
                if (s.rev[k] != s.data[s.data.size() - 1 - k]) { FAIL("rev is not data reversed, slice " << i << " index " << k); }
            // data comes from the right place of the .f32
            const std::size_t off = static_cast<std::size_t>(sj.num("dataOffset"));
            CHECK(s.data.front() == data[off]);
            CHECK(s.data.back() == data[off + s.data.size() - 1]);
            total += s.data.size();
        }
        CHECK(total == data.size());  // the slices make up the whole data file
        CHECK(tt::test::jsonDiff(tt::toJson(slices[0]).obj("feat"), result.arr("slices")[0].obj("feat"), 0) == "");
    }
}

TEST_CASE("fixtures: loadSlices of an analysis-bands case reads the slices of its source case", "[fixtures][golden]")
{
    std::vector<Value> bands;
    for (const auto& c : g::cases("analysis"))
        if (startsWith(c.str("id"), "analysis-bands-")) bands.push_back(c);
    if (bands.empty()) SKIP("no golden cases analysis-bands");
    CHECK(bands.size() == 5);
    for (const auto& c : bands) {
        INFO(c.str("id"));
        const auto slices = tt::test::loadSlices(c);
        const Value from = g::loadJson(c.obj("files").str("slicesFrom"));
        CHECK(slices.size() == from.arr("slices").size());
        for (const auto& pair : c.obj("params").arr("slices")) {
            const std::size_t idx = static_cast<std::size_t>(pair.asNum());
            REQUIRE(idx < slices.size());
            CHECK_FALSE(slices[idx].data.empty());
        }
    }
}

TEST_CASE("fixtures: loadSignal reads the input of analysis, demo and source cases", "[fixtures][golden]")
{
    const auto cases = sliceCases();
    if (cases.empty()) SKIP("no golden cases of kind analysis");
    for (const auto& c : cases) {
        INFO(c.str("id"));
        const auto sig = tt::test::loadSignal(c);
        CHECK(sig.sr == static_cast<int>(c.obj("params").num("sr")));
        CHECK(sig.x.size() == static_cast<std::size_t>(c.obj("params").num("length")));
        bool finite = true;
        float peak = 0;
        for (float v : sig.x) { finite = finite && std::isfinite(v); peak = std::fmax(peak, std::fabs(v)); }
        CHECK(finite);
        CHECK(peak > 0.1f);
    }
    for (const char* kind : {"demo", "source"})
        for (const auto& c : g::cases(kind)) {
            INFO(c.str("id"));
            const auto sig = tt::test::loadSignal(c);
            CHECK(sig.sr == static_cast<int>(c.obj("params").num("sr")));
            CHECK(sig.x.size() == static_cast<std::size_t>(c.obj("params").num("length")));
        }
}

TEST_CASE("fixtures: loaders report a broken case instead of crashing", "[fixtures]")
{
    std::string err;
    std::vector<tt::Slice> slices;
    tt::test::Signal sig;
    CHECK_FALSE(tt::test::tryLoadSlices(Value::object(), slices, err));
    CHECK_FALSE(err.empty());
    CHECK_FALSE(tt::test::tryLoadSignal(Value::object(), sig, err));
    CHECK_FALSE(err.empty());
    Value c = Value::object();
    Value files = Value::object();
    files.set("input", "no-such-file.f32");
    c.set("files", files);
    Value params = Value::object();
    params.set("sr", 48000);
    c.set("params", params);
    CHECK_FALSE(tt::test::tryLoadSignal(c, sig, err));
    CHECK(err.find("no-such-file.f32") != std::string::npos);
    files.set("result", "no-such.json");
    files.set("data", "no-such.f32");
    c.set("files", files);
    CHECK_FALSE(tt::test::tryLoadSlices(c, slices, err));
    CHECK(err.find("no-such.json") != std::string::npos);
}
