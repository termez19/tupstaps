// Fixture loaders for tests: only what the reference (ref/) already writes. Loaders for pattern, render, bytes and
// session data are not here on purpose: their formats come with their stages and each consumer writes its own.
#pragma once

#include <string>
#include <vector>

#include "core/json.h"
#include "core/types.h"

namespace tt::test {

// Slices of an analysis case (kind analysis, formats in ref/docs/analysis.md): the metadata come from the JSON
// `files.result` (for an analysis-bands case from `files.slicesFrom`), the data of slice i from `files.data`
// at [dataOffset, dataOffset + dataLength), rev = data in reverse order. Files are found in the golden directory.
bool tryLoadSlices(const json::Value& goldenCase, std::vector<Slice>& out, std::string& error);
std::vector<Slice> loadSlices(const json::Value& goldenCase);  // Catch2 FAIL on error

// The input signal of a case (`files.input`, raw float32; sample rate `params.sr`). Also works for the cases of
// kind demo and source (`files.signal`, `params.sr`).
struct Signal {
    int sr = 0;
    std::vector<float> x;
};
bool tryLoadSignal(const json::Value& goldenCase, Signal& out, std::string& error);
Signal loadSignal(const json::Value& goldenCase);  // Catch2 FAIL on error

}  // namespace tt::test
