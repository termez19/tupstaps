# kind session

Stage `ref/stages/session.mjs`, 15 cases. Scenarios of user actions (dice, locks, family, undo, slices, steps) are run
through the ready module `ref/session.mjs` (a verbatim extract of the logic of the original prototype `index.html`, API in `ref/docs/session-api.md`) and recorded as
golden data: after each action the session state is written. The C++ port of Session is checked against it. The comparison is exact: the RNG
numbers (mulberry32) and the logic are the same, there is one `rand` per session, and the order of `rand` calls matters (the call count `randCalls` is written at every step).
The stage does not change `ref/session.mjs` itself. There are no tolerances, and a case is not written to known-diffs (scenario `fresh-kitchen-1` included:
the CLI test refers to it).

## Case

id `session-<scenario>`. `params`: `{ scenario, seed, sr: 48000, hostTempo, sources, steps }`.
- `sources`: source names in order. The source signal is taken from `ctx.source(name, 48000)` without any processing (the prototype
  demos `kitchen` and `junk drawer`, the synthetic `tempo100`); the source stage writes the same signal as `src.<name>.48000.f32`.
- `steps`: number of actions.

Files (`files`):
- `src`: signal of the first source, `src.<name>.48000.f32` (float32 LE, the name has a hyphen instead of a space: `src.junk-drawer.48000.f32`).
  A shared input, also written by the source stage (the same bytes).
- `src2`: signal of the second source (only in `locks-dice`).
- `input`: `session.<scenario>.input.json`: `{ id, seed, sr, hostTempo, sources, actions }`. `actions`: list of `[method, ...arguments]`.
- `result`: `session.<scenario>.json`: `{ steps: [...] }`, one element per action (format below).
- `R`: `session.<scenario>.R.f64`: the whole `R` at the last step, float64 LE, 5 lanes x 9 rows x 64 numbers (2880), order below.

## How to play a scenario (the C++ test does the same)

1. Create the session: `seed`, `sr = 48000`, `hostTempo` from the case (`createSession({ T, seed, sr, hostTempo })`). Initial state:
   `S = defaultState()`, `R = randAll(2)`, no slices, `kitSeed = 1`, no family (`ref/docs/session-api.md`, section "Creation").
2. Apply `actions` in order. An action is a session method with arguments (the list of methods is in `session-api.md`: dice, locks, family,
   undo, panels, steps) or one of three actions of the stage itself:
   - `setSource(name)`: `s.setSource(source signal, name + ' demo')`, like `loadDemo` of the page. The source name is taken from `sources`
     (the first one is `src`, the second one is `src2`).
   - `chip(field, value)`: a panel chip (`index.html:1144`): `before()`, `S[field] = value`, then `dirtyP()` (for `tempoLock` without
     `dirtyP()`, `index.html:1252`). The fields used are `tempoLock`, `bars`, `swingGrid`.
   - `setHostTempo(on)`: `s.hostTempo = on` (the flag is not part of undo).
3. After each action compare the record `steps[i]`.

The method return value `ret` is written if it is a boolean, number or string (`takeChild`, `doUndo`, `doRedo`, `setLock`, `setStyle`, `stepClick`
return `true` or `false`); otherwise `null` (methods without a result, `chip`, `setHostTempo`).

## Step record `steps[i]`

| Field | What it is |
|---|---|
| `i`, `m`, `a` | number, method and arguments of the action (copy from `input.actions`) |
| `ret` | return value of the method (see above) |
| `S` | the whole state `S` (deep copy, JSON), including `kit`, locks (`lanes[l]`), `forced`, curves, `snd` |
| `Rsha` | sha256 (hex) of the Float64 bytes of the vector `R` (order below) |
| `kit` | `S.kit` (5 arrays of slice ids, as in `S`) |
| `kitSeed` | seed of the last kit pick (not part of undo) |
| `sl` | slice flags `[[cls, off, fav], ...]` by slice index (the same as what goes into the undo snapshot) |
| `family` | 8 elements: sha256 of the child's `R` vector (the same order as `Rsha`) or `null` for a taken child |
| `undo`, `redo` | depth of the undo and redo stacks (up to 200) |
| `randCalls` | how many times the session `rand` has been called since the start |
| `hostTempo` | the flag at this moment |
| `src` | present only at steps where the slices, the source rhythm or the source itself changed (`setSource`, `reslice`; always at the first step): `{ slices: [{ id, start, end, auto, cls, off, fav }], srcRhythm, srcName, srcLength }` |

Byte order for `Rsha`, `family` and the file `R`: `R[l][k][s]` by lane `l = 0..4`, row `k` in the order of `T.RK`
(`hit, rep, var, rev, rat, pit, hum, acc, rol`), step `s = 0..63`; every number is float64 little-endian, 5 x 9 x 64 = 2880 numbers.
The same order for a family child (`family[i]` is an array of the same shape as `R`). A locked lane of a child is the same row as in
`R` at the moment the litter was born (a reference), so the hash of the child changes when the `R` of the locked lane has already been replaced.

## Scenarios (15)

All sources are 48000 Hz. The session seed is in parentheses.

| id | source (seed) | what it checks |
|---|---|---|
| `fresh-kitchen-1` | kitchen (1) | `setSource` only; the CLI test refers to it. 51 `rand` calls |
| `dice3` | kitchen (2) | three `dice` in a row |
| `locks-dice` | junk drawer, then kitchen (3) | lock of lanes 0 and 2 and `dice`; `setLock` with no change (`false`, no undo step); lock 4, `grooveDice`, `kitDice`; a new `setSource` clears the locks and stacks |
| `kitdice-fav-off` | kitchen (4) | `sliceFav`, `sliceOff`, `kitDice`, `sliceKind`, `setKitSize`, the kit of a locked lane stays |
| `groove10` | kitchen (5) | `grooveDice` 10 times (change of genres and styles, `pickStyle`) |
| `sound-dice-lock` | junk drawer (6) | `soundDiceBtn`, locks of lanes 1 and 3, the sound of the locked lanes stays, `dice` |
| `nudge3` | kitchen (7) | `nudge` 3 times, then with locks 0 and 3, `doUndo` |
| `take-child` | kitchen (8) | `takeChild` (empty slot `false`), `dice` (new family), a locked lane, `doUndo`, `doRedo` |
| `undo-redo` | kitchen (9) | undo and redo mixed: empty stacks, clearing redo with a new action, going back to the bottom and forward again |
| `undo-overflow-200` | kitchen (10) | 205 undo steps (`toggleMute` in a cycle, every 41st is `nudge`): the stack holds 200, the oldest drops out; then 203 `doUndo` (200 times `true`, then `false`) |
| `reslice` | kitchen (11) | `reslice` at sens 0.3 and 0.8 (slice flags are lost, locks stay), `doUndo` across a change of the slice count, `reslice()` without an argument, `setKitSize` |
| `tempo` | kitchen (12) | `tempoLock` and `hostTempo` (the tempo does not change and no `rand` call is made for the tempo), `grooveDice`, `dice`, `setStyle`, `setGenre` |
| `forced-steps` | junk drawer (13) | `stepClick` (on, off, shift-click on a free step `false`, step 200 outside the pattern `false`), `freeSteps`, undo |
| `slice-class` | kitchen (14) | `sliceKindSource` through the cycle of classes (including the return to `auto`, `cls = null`), `sliceKind` with a kit re-pick, `sliceOff`, undo |
| `panels-source-rhythm` | tempo100 (15), `hostTempo` from the start | a source with rhythm (fit > 0.6: style `the source itself`, 50 `rand` calls in `setSource`, with `hostTempo` 49), `setStyle` of the source, `setGenre`, `hatStep`, `setKitSize`, `chip` `bars` and `swingGrid`, `grooveDice`, `dice`, undo |

The source `tempo100` (synthetic, from the source stage) is added to `kitchen` and `junk drawer` to cover the "source rhythm" branch (`pickStyle` without the
second `rand` call, the source style button is enabled).

## Lock

`ref/lock/session.json`: sha256 of the `.json` and `.f64` files of the kind (`input`, `result`, `R` of all cases). The `.f32` files (signals) are not hashed.
Recompute: `node ref/make-golden.mjs --out build-golden --only session --write-lock` (with `--only` only `session.json` is written).
