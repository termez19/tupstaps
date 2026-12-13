# kind export

Stage `ref/stages/export.mjs`. The contents of an export without audio: file names, which lanes are live, tile counters, the meta text. The reference was captured through
`ref/session.mjs` (`exportPlan`, `baseName`, `fileName`, `sourceName`, `takeText`, `metaText`), that is `index.html:969-995`, `1008-1018`, `1055-1056` in the original browser prototype (not part of this repository).
The comparison is exact: strings, integers and flags verbatim. The time in the `wav` tile (`M.pat.dur.toFixed(2)`) is already a string. The lock hashes all `.json` files. 6 cases.

The source in all states: the `kitchen` demo, session seed 1, rate 48000 (`loadDemo`), source name `kitchen demo`, 14 slices, `bpm` 141, 4 bars.
There are no bytes (wav, zip, mid): the page assembles them, and they are checked by the bytes stage and the audio stages.

## States (cases `export-<name>`)
For each one `files.input`: `export.<name>.input.json`, `files.result`: `export.<name>.json`. In `params`: `state` (description), `live` (live lanes), `hits` (number of hits per lane).
| id | state |
|---|---|
| `export-normal` | a fresh source: five lanes are live, 5 files in the stems |
| `export-muted` | lane 1 (taps) is muted: it is live, but it is not in the stems zip (4 files, `4 lanes`) |
| `export-nohits` | lane 3 (tones) has slices in its pool, but all steps are forced off (`forced = 0`): no hits, the lane is not live |
| `export-1bar` | `bars = 1`: `1 bar · 1.70 s`, `1 bar` in meta; lane 4 (texture) has no hits left, not live |
| `export-name` | source name `My Loop. v2.1 (take 3).final` (from the file `My Loop. v2.1 (take 3).final.wav` through `sourceName`): spaces, dots, brackets |

### input
`{ srcName, sliceCount, S, pat, pools }`.
- `srcName`: the source name as the page stores it (the file name without the last extension).
- `sliceCount`: the number of slices of the source (`meta` writes it as `hits`, `index.html:1056`).
- `S`: the whole state (`JSON.stringify(S)` after the actions). The export reads `bpm`, `bars` and `lanes[l].mute` from it.
- `pat`: the pattern `{ steps, sd, dur, lanes: [ { on, rep, hits } ] }`. Every hit has all the fields of the prototype (`s`, `t`, `rep`, `forced`, `gain`, `rev`, `rat`, `rate`, `semis`),
  `slice` is replaced by the slice id (`null` if there is no slice). `pat.lanes[l].hits.length` is the hit counter for `live`; `midiNotes` reads `t`, `s`, `gain`, `rat`, `slice`.
- `pools`: `[ [ slice id, ... ] x 5 ]`, the pool of each lane (`T.pools`), in the same order as in the prototype. The kit is built from it (`T.kitMap(pools, 'pads')`: notes from 36 in pad order).

### result
`{ plan, takeText, metaText }`.
- `plan` = `exportPlan(T, srcName, S, M)` (`index.html:987-995`, `1009-1018`):
  - `base`: `tupstaps-<name>-<bpm>bpm`, the name comes from `srcName`: everything except Latin letters and digits is replaced by a hyphen (a run of them becomes one hyphen), hyphens at the edges are removed, lower case;
  - `live[l]`: the lane is live: the pool has slices and the pattern has hits (mute has no effect);
  - `beat`: `{ name: '<base>.wav', mime: 'audio/wav' }`;
  - `stems`: `{ name: '<base>-stems.zip', mime: 'application/zip', files, n }`, `files`: `{ name: '<base>-<l+1>-<lane>.wav', mime, lane }` only for live lanes without mute;
  - `kit`: `{ name: '<base>-kit.zip', mime, files, n }`, `files`: one per kit pad `{ name: '<NN> <lane> <hint> <note>.wav', mime, lane, note, slice }`, the last one is `{ name: '<base>.mid', mime: 'audio/midi' }`; `n` counts it too;
  - `midi`: `{ name: '<base>.mid', mime: 'audio/midi' }`;
  - `tiles`: four tiles `wav`, `stems`, `kit`, `midi` with fields `id`, `file`, `sub`: `4 bars · 6.81 s`, `5 lanes · zip`, `8 hits + mid`, `102 notes`
    (the number of notes is the length of `midiNotes(pat, kit).notes`; `1 bar`, `1 lane`, `1 hit` without `s`).
- `takeText`: the label above the logo: the source name, or `tupstaps` if the name is empty.
- `metaText`: `141 bpm · 4 bars · 14 hits` (`S.bpm`, `S.bars`, `sliceCount`).

## export-names (names)
`files.result`: `export.names.json`, an array of rows `{ file, bpm, srcName, baseName, fileName, takeText }`. File names (including one without an extension, one with only an extension,
with Cyrillic, with a tab and a line feed) at `bpm` 92 and 140: `srcName = sourceName(file)` (removes the last extension `/\.[^.]+$/`), `baseName` and
`fileName` (`<base>.wav`) from `{ bpm }`, `takeText(srcName)`. The last two rows for each bpm have `file: null` and an empty name: then `baseName` contains `beat`.
A name made only of non-Latin characters (`Бит.wav`, `---.wav`) gives an empty middle part: `tupstaps--92bpm` (this is how the prototype behaves, `index.html:969`). The comparison is exact.
Note: in JS the regular expression works on UTF-16 characters, in C++ on UTF-8 bytes; a run of non-ASCII characters gives one hyphen in both cases.
