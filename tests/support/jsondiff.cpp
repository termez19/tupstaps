#include "support/jsondiff.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace tt::test {

namespace {

const char* typeName(const json::Value& v) {
    switch (v.type()) {
        case json::Value::Type::Null: return "null";
        case json::Value::Type::Bool: return "bool";
        case json::Value::Type::Number: return "number";
        case json::Value::Type::String: return "string";
        case json::Value::Type::Array: return "array";
        case json::Value::Type::Object: return "object";
    }
    return "?";
}

std::string shortText(const json::Value& v) {
    std::string s;
    if (!json::tryWrite(v, s)) return "<non-finite>";
    if (s.size() > 40) s = s.substr(0, 37) + "...";
    return s;
}

std::string at(const std::string& path, const std::string& msg) { return (path.empty() ? "$" : path) + ": " + msg; }

std::string diff(const json::Value& a, const json::Value& b, double relTol, const std::string& path) {
    if (a.type() != b.type()) return at(path, std::string(typeName(a)) + " vs " + typeName(b));
    switch (a.type()) {
        case json::Value::Type::Null: return {};
        case json::Value::Type::Bool:
            return a.asBool() == b.asBool() ? std::string() : at(path, shortText(a) + " vs " + shortText(b));
        case json::Value::Type::String:
            return a.asStr() == b.asStr() ? std::string() : at(path, shortText(a) + " vs " + shortText(b));
        case json::Value::Type::Number: {
            const double x = a.asNum(), y = b.asNum();
            if (x == y) return {};
            if (std::fabs(x - y) <= relTol * std::fmax(std::fabs(x), std::fabs(y))) return {};
            return at(path, shortText(a) + " vs " + shortText(b));
        }
        case json::Value::Type::Array: {
            const auto& x = a.items();
            const auto& y = b.items();
            const std::size_t n = std::min(x.size(), y.size());
            for (std::size_t i = 0; i < n; ++i) {
                std::string d = diff(x[i], y[i], relTol, path + "[" + std::to_string(i) + "]");
                if (!d.empty()) return d;
            }
            if (x.size() != y.size()) return at(path, "array length " + std::to_string(x.size()) + " vs " + std::to_string(y.size()));
            return {};
        }
        case json::Value::Type::Object: {
            for (const auto& [key, va] : a.members()) {
                const std::string p = path.empty() ? key : path + "." + key;
                const json::Value* vb = b.find(key);
                if (!vb) return at(p, "key missing on the right");
                std::string d = diff(va, *vb, relTol, p);
                if (!d.empty()) return d;
            }
            for (const auto& m : b.members())
                if (!a.has(m.first)) return at(path.empty() ? m.first : path + "." + m.first, "key missing on the left");
            return {};
        }
    }
    return {};
}

}  // namespace

std::string jsonDiff(const json::Value& a, const json::Value& b, double relTol) { return diff(a, b, relTol, ""); }

}  // namespace tt::test
