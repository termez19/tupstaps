// JSON comparison for tests: numbers with a relative tolerance, everything else exactly.
#pragma once

#include <string>

#include "core/json.h"

namespace tt::test {

// Path of the first difference (like "lanes[2].hits[0].t: 0.5 vs 0.6", object keys in a's order), an empty
// string when equal. Numbers: |x - y| <= relTol * max(|x|, |y|) (equal numbers, also two zeros, always pass).
// Objects are equal when they have the same keys (any order) with equal values; arrays need the same length.
std::string jsonDiff(const json::Value& a, const json::Value& b, double relTol);

}  // namespace tt::test
