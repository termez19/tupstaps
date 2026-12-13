// Golden comparison harness: manifest, raw f32/f64/bytes/json files, audio comparison, known-diffs.
#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

#include "core/json.h"

namespace tt::test::golden {

// Golden directory: env TUPSTAPS_GOLDEN_DIR (if set and non-empty) overrides the TUPSTAPS_GOLDEN_DIR macro.
std::filesystem::path goldenDir();

// Manifest loading. The try- variant reports errors in `error`; loadManifest() calls Catch2 FAIL with
// the same message (it names the way to generate the data when the manifest is missing).
json::Value tryLoadManifest(std::string& error);
json::Value loadManifest();

// Case objects of the manifest with "kind" == kind (manifest order).
std::vector<json::Value> cases(const json::Value& manifest, const std::string& kind);
std::vector<json::Value> cases(const std::string& kind);  // loads the manifest, FAIL if missing

// Raw little-endian float64 file (master golden data, manifest version 2). Same contract as loadF32.
bool tryLoadF64(const std::filesystem::path& path, std::vector<double>& out, std::string& error);
std::vector<double> loadF64(const std::filesystem::path& path);

// Raw little-endian float32 file. The try- variant returns false and sets `error`; loadF32() calls FAIL.
bool tryLoadF32(const std::filesystem::path& path, std::vector<float>& out, std::string& error);
std::vector<float> loadF32(const std::filesystem::path& path);

// Raw bytes and a JSON file of the golden directory (path relative to goldenDir() or absolute). FAIL on error.
std::vector<unsigned char> loadBytes(const std::filesystem::path& path);
json::Value loadJson(const std::filesystem::path& path);

// Audio tolerance (plan section 6): maxAbs <= 1e-5 and residual <= -100 dB.
inline constexpr double kAudioMaxAbs = 1e-5;
inline constexpr double kAudioResidualDb = -100.0;

struct Result {
    double maxAbs = 0;
    double residualDb = 0;  // 10 log10(sum d^2 / sum ref^2); -inf for identical data
    std::size_t firstBadIndex = static_cast<std::size_t>(-1);  // first |d| over the limit, else npos
    bool lengthMismatch = false;
    bool pass = false;
};

Result compareAudio(const float* ref, const float* got, std::size_t n);
// A length mismatch is a fail (maxAbs and residualDb are +inf, firstBadIndex = the shorter length).
Result compareAudio(const std::vector<float>& ref, const std::vector<float>& got);
Result compareAudio(const std::vector<double>& ref, const std::vector<double>& got);

// Known differences: <repo>/tests/golden/known-diffs/<kind>.txt, lines "id; reason", '#' starts a comment.
// No file means false.
bool isKnownDiff(const std::string& kind, const std::string& id);

// |a - b| <= rel * max(|a|, |b|); equal values (including both zero) are always equal; NaN and unequal
// infinities are never equal.
bool relEq(double a, double b, double rel);

}  // namespace tt::test::golden
