#include "support/fixtures.h"

#include <algorithm>
#include <fstream>
#include <iterator>

#include <catch2/catch_test_macros.hpp>

#include "core/state_json.h"
#include "support/golden.h"

namespace tt::test {

namespace {

bool readJsonFile(const std::string& name, json::Value& out, std::string& error) {
    const auto path = golden::goldenDir() / name;
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        error = "cannot open " + path.string() + " (build with tools/check.sh core or golden first)";
        return false;
    }
    const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    std::string perr;
    out = json::parse(text, perr);
    if (!perr.empty()) {
        error = path.string() + ": " + perr;
        return false;
    }
    return true;
}

// Name of a file of the case (files.<role>), empty when there is none.
std::string fileOf(const json::Value& c, const char* role) { return c.obj("files").str(role); }

}  // namespace

bool tryLoadSlices(const json::Value& c, std::vector<Slice>& out, std::string& error) {
    const std::string id = c.str("id");
    std::string resultName = fileOf(c, "slicesFrom");
    if (resultName.empty()) resultName = fileOf(c, "result");
    const std::string dataName = fileOf(c, "data");
    if (resultName.empty() || dataName.empty()) {
        error = "case " + id + ": no files.result (or slicesFrom) and files.data";
        return false;
    }
    json::Value result;
    if (!readJsonFile(resultName, result, error)) return false;
    const json::Value* list = result.find("slices");
    if (!list || !list->isArray()) {
        error = "case " + id + ": " + resultName + " has no slices array";
        return false;
    }
    std::vector<float> data;
    if (!golden::tryLoadF32(golden::goldenDir() / dataName, data, error)) return false;

    std::vector<Slice> slices;
    for (const auto& sj : list->items()) {
        Slice s;
        if (!fromJson(sj, s, error)) {
            error = "case " + id + ", slice " + std::to_string(slices.size()) + ": " + error;
            return false;
        }
        const double off = sj.num("dataOffset", -1), len = sj.num("dataLength", -1);
        if (!(off >= 0) || !(len >= 0) || off != static_cast<double>(static_cast<std::size_t>(off)) ||
            len != static_cast<double>(static_cast<std::size_t>(len)) ||
            static_cast<std::size_t>(off) + static_cast<std::size_t>(len) > data.size()) {
            error = "case " + id + ", slice " + std::to_string(slices.size()) + ": dataOffset/dataLength outside " + dataName;
            return false;
        }
        const auto b = data.begin() + static_cast<std::ptrdiff_t>(off);
        s.data.assign(b, b + static_cast<std::ptrdiff_t>(len));
        s.rev.assign(s.data.rbegin(), s.data.rend());
        slices.push_back(std::move(s));
    }
    out = std::move(slices);
    error.clear();
    return true;
}

std::vector<Slice> loadSlices(const json::Value& c) {
    std::vector<Slice> out;
    std::string error;
    if (!tryLoadSlices(c, out, error)) FAIL(error);
    return out;
}

bool tryLoadSignal(const json::Value& c, Signal& out, std::string& error) {
    std::string name = fileOf(c, "input");
    if (name.empty()) name = fileOf(c, "signal");
    if (name.empty()) {
        error = "case " + c.str("id") + ": no files.input or files.signal";
        return false;
    }
    const double sr = c.obj("params").num("sr", 0);
    if (!(sr >= 1 && sr <= 1e6) || sr != static_cast<double>(static_cast<int>(sr))) {
        error = "case " + c.str("id") + ": params.sr is missing or not an integer";
        return false;
    }
    Signal s;
    if (!golden::tryLoadF32(golden::goldenDir() / name, s.x, error)) return false;
    s.sr = static_cast<int>(sr);
    out = std::move(s);
    error.clear();
    return true;
}

Signal loadSignal(const json::Value& c) {
    Signal out;
    std::string error;
    if (!tryLoadSignal(c, out, error)) FAIL(error);
    return out;
}

}  // namespace tt::test
