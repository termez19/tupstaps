#pragma once

// What the export of the page is made of (index.html:969-995, 1008-1018): the names, the files and the numbers of the
// four tiles (wav, stems, kit, midi). The bytes of the files are built from a Products; the plan (names and counts)
// needs no audio.

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/bytes.h"
#include "core/products.h"
#include "core/types.h"

namespace tt
{

struct ExportFile
{
    std::string name;
    std::vector<uint8_t> bytes;
};

// index.html:1587: the file name without its last extension (/\.[^.]+$/)
std::string sourceName (std::string_view fileName);

// index.html:969: tupstaps-<slug of the source>-<bpm>bpm. An empty source name gives "beat".
std::string baseName (std::string_view srcName, double bpm);
// index.html:970
std::string fileName (std::string_view srcName, double bpm);
// index.html:1055: the text over the logo
std::string takeText (std::string_view srcName);
// index.html:1056: "141 bpm . 4 bars . 14 hits"
std::string metaText (const State& S, std::size_t sliceCount);

struct PlanFile
{
    std::string name;
    int lane = -1, note = -1, slice = -1;  // the pads of the kit; -1 where it does not apply
};

struct ExportTile
{
    std::string id;    // wav, stems, kit, midi
    std::string file;
    std::string sub;   // "4 bars . 6.81 s", "5 lanes . zip", "8 hits + mid", "102 notes"
};

// exportPlan of the reference (index.html:987-995, 1009-1018), without the bytes.
struct ExportPlan
{
    std::string base;
    std::array<bool, kLanes> live{};      // the lane has slices in its pool and hits in the pattern (mute is not asked)
    std::string beatName, stemsZipName, kitZipName, midiName;
    std::vector<PlanFile> stems;          // only the live lanes that are not muted
    std::vector<PlanFile> kit;            // the pads, then the .mid last
    int notes = 0;                        // length of midiNotes
    std::array<ExportTile, 4> tiles;
};

ExportPlan exportPlan (std::string_view srcName, const State& S, const Pattern& pat, const Pools& pools);

// The same plan for a Products.
inline ExportPlan exportPlan (std::string_view srcName, const State& S, const Products& P)
{
    return exportPlan (srcName, S, P.pat, P.pools);
}

// The loop in full quality (with room), wav 24 bit, exactly the length of the loop (index.html:980-981).
ExportFile beatWav (std::string_view srcName, const State& S, const Products& P, double sr);

// laneStems of the stems, wav 24 bit, only the live lanes that are not muted: <base>-<n>-<lane>.wav (index.html:985-986).
std::vector<ExportFile> stemFiles (std::string_view srcName, const State& S, const Products& P, double sr);

// The hit of every pad of the kit (renderHit of its slice with the sound of its lane), then the .mid last (index.html:991-992).
std::vector<ExportFile> kitFiles (std::string_view srcName, const State& S, const Products& P,
                                  std::span<const Slice> slices, double sr);

// midiFile(midiNotes(pat, kit), bpm, base), 480 ppq (index.html:990).
ExportFile midiBytes (std::string_view srcName, const State& S, const Products& P);

// zipStore of the files; the name is <base>-<tag>.zip (index.html:993). The date is the caller's (the page: new Date()).
ExportFile zipOf (std::string_view tag, std::string_view srcName, const State& S, std::span<const ExportFile> files,
                  const ZipDate& when);
ExportFile stemsZip (std::string_view srcName, const State& S, const Products& P, double sr, const ZipDate& when);
ExportFile kitZip (std::string_view srcName, const State& S, const Products& P, std::span<const Slice> slices, double sr,
                   const ZipDate& when);

} // namespace tt
