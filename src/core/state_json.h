// JSON form of the core types (tests, plugin state, undo). Field names are those of the JS prototype (dsp.js).
// Writing: toJson never fails; a non-finite number is written as null (JS has no NaN in JSON either).
// Reading: fromJson does not trust its input (it reads project files). A missing field keeps the value `out` had (pass
// a default-constructed one: the default of the type); a wrong type, a fractional or out-of-range integer, or an
// array of a wrong length is an error with a path and a message. On failure `out` is not changed. Nothing here throws, indexes past an array or asserts.
//
// Lane correspondences: State.kit/snd/lanes/forced, RSet and Pattern.lanes are arrays of 5 (as in JS), Rhythm.base is
// an object keyed by the lane names tups, taps, percs, tones, texture (kLaneNames).
// Value correspondences: forced null = -1; Slice.cls null = -1; Hit.slice null = -1; missing Hit roll, of, sub = 0;
// Slice.auto and Slice.cls are lane names; Feat numbers null = NaN (JS non-numbers).
// Curves: a missing or empty curve stays empty (defaultState() fills it in), the reader does not invent points.
#pragma once

#include <array>
#include <string>

#include "core/json.h"
#include "core/types.h"

namespace tt {

inline constexpr std::array<const char*, kLanes> kLaneNames{"tups", "taps", "percs", "tones", "texture"};
inline constexpr std::array<const char*, kRKeys> kRKeyNames{"hit", "rep", "var", "rev", "rat", "pit", "hum", "acc", "rol"};

// Lane name to index, -1 when the name is not a lane.
int laneIndex(const std::string& name);

json::Value toJson(const State& s);
json::Value toJson(const RSet& r);
json::Value toJson(const Rhythm& r);
json::Value toJson(const Pattern& p);
// Slice metadata: id, start, end, auto, cls, off, fav, strength, pre, feat, fv, score. data and rev are not written.
json::Value toJson(const Slice& s);
json::Value toJson(const Feat& f);

// Each returns false and sets `error` (text "path: message") when the input is wrong, true and an empty error otherwise.
bool fromJson(const json::Value& v, State& out, std::string& error);
bool fromJson(const json::Value& v, RSet& out, std::string& error);
bool fromJson(const json::Value& v, Rhythm& out, std::string& error);
bool fromJson(const json::Value& v, Pattern& out, std::string& error);
// Slice metadata only: data and rev stay as they are in `out`. Fields dataOffset and dataLength (golden) are ignored.
bool fromJson(const json::Value& v, Slice& out, std::string& error);
bool fromJson(const json::Value& v, Feat& out, std::string& error);

}  // namespace tt
