# session: the prototype page logic without the page

Module `ref/session.mjs`. It is a verbatim port of the logic of the original browser prototype page `index.html` (not part of this
repository): dice, locks, family, undo, source loading, curve editing and the export contents, as a plain node module. The golden
data is recorded from it and the C++ Session is ported from it. Only the DOM, sound, drawing and messages are cut out. The quirks of
the prototype are kept (list at the end).

All references like `:NNN` below are lines of the prototype `index.html`.

## Running the self-check

```
node ref/session-selftest.mjs        # exit code 0 or 1, about 6 s; -v also prints PASS lines
```

- Part 1, the session on its own: two runs with the same seed give identical JSON; undo restores the previous `S` and `R`,
  redo restores the new ones; count of random calls; locks; `hostTempo`; pure functions.
- Part 2, the session against the page itself: the prototype `index.html` script runs in node with a DOM stub and with
  `Math.random = T.rng(seed)`. The same actions go to the page handlers (keys, pointer on the stage, panel buttons) and to the
  session. After each action these must match: `S`, `R`, slice flags, `family`, `kitSeed`, `srcRhythm`,
  the undo and redo stacks, pattern hits, export names and counters. This part is skipped if the prototype `index.html` is not present.

## Creation

```js
import { loadDsp } from './load-dsp.mjs';
import { createSession } from './session.mjs';
const s = createSession({ T: loadDsp(), seed: 1, sr: 48000, hostTempo: false });
s.loadDemo('kitchen');     // the page does this at start (:1628)
```

- `T`: the prototype from `ref/load-dsp.mjs`.
- `seed`: seed of the generator `rand = T.rng(seed)`. It replaces the page's `Math.random`. There is one generator per session.
- `sr`: sample rate. On the page it is the AudioContext rate or 48000 (:369).
- `hostTempo`: the only addition to the prototype logic, `false` by default (see `applyStyle`).

Before the first source: `S = T.defaultState()`, `R = T.randAll(2)`, no slices, `kitSeed = 1`, `family = []`,
`curveSel = 'density'`, `snap = 'beat'` (:311-316, :331, :581).

## State (properties of the session object)

`S` and `R` are replaced on undo and in the dice: read them again after every call, do not keep the reference.

| Property | What it is | Lines |
|---|---|---|
| `S` | state (`T.defaultState`), changed in place and replaced in `restore` | :311 |
| `R` | random arrays, 5 lanes | :311 |
| `slices` | source slices (`T.analyze`), with `fv` and `score` after `pickKit` | :311 |
| `srcX`, `srcName` | the source signal and its name | :311 |
| `srcRhythm` | `T.sourceRhythm` or `null` | :331 |
| `kitSeed` | seed of the last kit pick | :331 |
| `family` | 8 children: an `R` array, or `null` for a taken one | :314 |
| `undo`, `redo` | stacks of snapshots (JSON strings), up to 200 | :316 |
| `curveSel` | the selected curve | :315 |
| `snap` | `off`, `bar`, `beat`, `16th` | :581 |
| `drag`, `sketch` | the gesture in progress on a curve, or `null` | :579 |
| `dirty` | what waits for recalculation: 0, 1 (mix only), 2 (pattern) | :339 |
| `famDirty` | the family thumbnails are stale; set by `flush`, cleared by whoever draws | :333, :348, :361 |
| `hostTempo` | flag, can be changed | addition |
| `randCalls` | how many times `rand` has been called since the session start | addition |
| `sr` | sample rate | :369 |

Not part of undo: `family`, `kitSeed`, `srcRhythm`, `curveSel`, `snap`, `hostTempo`, the source itself (:318).
The session has no interface state: the open panel (`panel`), the lane of the sound panel (`soundLane`), hover.

## Methods

Column "undo": whether the method calls `before()` itself. Column "rand": how many `rand` calls (see the section on order).

### Dice, family, source

| Method | What it does | undo | rand | Lines |
|---|---|---|---|---|
| `setSource(x, name)` | analysis, rhythm, `fav = false` for all, empty kit, all locks cleared, `repickKit(true)`, `applyStyle(SOURCE if fit > 0.6, else pickStyle(null), true)`, `soundDice(0.5)`, both stacks empty, new main view | clears the stacks | 51 or 50 | :1498-1514 |
| `loadDemo(name)` | `setSource(T.demoSource(name, sr).x, name + ' demo')` | | | :1515 |
| `reslice(sens)` | with an argument: `before()`, `S.sens = sens`, then the body; without an argument only the body: analysis again, rhythm, empty kit, `repickKit(false)`. Does not touch locks and stacks; the slices are new, their `cls`, `off`, `fav` are lost. Without a source the body does nothing | with an argument | 0 | :1517-1527, :1187 |
| `repickKit(fresh)` | with `fresh` a new `kitSeed`; `S.kit = T.pickKit(...)`, the kit of a locked non-empty lane stays | no | 1 or 0 | :1438-1442 |
| `applyStyle(name, reseed)` | style, tempo (if not `tempoLock` and not `hostTempo`), swing, `swingGrid`, curves, `skel`, hat figure and rolls (if percs is not locked), with `reseed` new `R` rows for the unlocked lanes, then `makeLitter()` | no | see below | :1443-1453 |
| `pickStyle(avoid)` | style name: without `loose`, with `T.SOURCE` if `srcRhythm`, without `avoid`; in 70% of cases from the genre of `avoid` | no | 1 or 2 | :1456-1462 |
| `genreOf(name)` | genre of a style | no | 0 | :1454 |
| `dice()` | `before()`, `repickKit(true)`, `applyStyle(pickStyle(S.style), true)`, `soundDice(0.6)` | yes | see below | :1470-1476 |
| `kitDice()` | `before()`, `repickKit(true)` | yes | 1 | :1463 |
| `grooveDice()` | `before()`, `applyStyle(pickStyle(S.style), true)` | yes | see below | :1464 |
| `soundDice(amt)` | `S.snd = T.soundDice(...)`, locked lanes stay | no | 1 | :1465-1468 |
| `soundDiceBtn()` | `before()`, `soundDice(0.8)` | yes | 1 | :1469 |
| `nudge()` | `before()`; in every unlocked lane each `R` value is replaced by a new one with probability 0.12 | yes | 1 | :1477-1487 |
| `makeLitter()` | 8 new children: a locked lane is the same `R` row (the same reference), otherwise `T.randLane(T.rng(rnd32()))` | no | 8 per unlocked lane | :1383-1388 |
| `takeChild(i)` | `i` from 0 to 7. Empty slot: `false`. Otherwise `before()`, `R` = copy of the child, slot `null` | yes | 0 | :1412-1416 |
| `childPattern(i)` | pattern of the slot thumbnail, or `null` | no | 0 | :1420-1422 |
| `childView(i)` | full view of the child with sound (what plays while the slot is held), or `null` | no | 0 | :1401 |

### Undo

| Method | What it does | Lines |
|---|---|---|
| `snapshot()` | JSON string `{ S, R, sl: [[cls, off, fav], ...] }` | :318 |
| `before()` | snapshot into `undo` (at most 200, the oldest drops out), `redo` is emptied | :319 |
| `restore(js)` | `S` and `R` from the snapshot; slice flags only if the number of slices is the same | :320-325 |
| `doUndo()`, `doRedo()` | step back and forward. `false` if the stack is empty or a point drag is in progress | :326-327 |

The names `undo` and `redo` are taken by the stacks, so the methods are named as in the prototype: `doUndo`, `doRedo`.

### Stage: steps, locks, curves

The curve coordinates `x`, `y` are units 0..1: what the page's `ix(px)` and `iy(py)` return (:578, both clamp to 0..1).
Pixels, stage geometry and hit testing (`hitDot`, `nearCurve`, `laneAt`) stay in the interface.

| Method | What it does | undo | Lines |
|---|---|---|---|
| `stepClick(l, s, shift)` | click: `forced = stepOn ? 0 : 1`. Shift-click: `forced = null`; on a free step nothing happens (`false`). Step outside the pattern or no view: `false` | yes | :757-765, :647-648 |
| `stepOn(l, s)` | whether there is a hit on the step now (the step is on, or it has a roll hit or a grid piece hit) | no | :734 |
| `toggleLock(l)` | lane lock: a click on the name on the stage and the lock in the mix do the same | yes | :749, :1339 |
| `setLock(l, on)` | `toggleLock` if the lock is not yet in that state; otherwise nothing and no undo step (`false`) | yes | wrapper |
| `toggleMute(l)` | lane mute, `dirtyM` | yes | :1338 |
| `selectCurve(k)` | select a curve | no | :657 |
| `setSnap(mode)` | snap mode | no | :664 |
| `curveDown(k, i, x, y)` | press on point `i` of curve `k`: `before()`, `curveSel = k`, start of drag | yes | :739-745 |
| `sketchDown(x, y, shift)` | press in the wave area, not on a point: `before()`, start of a stroke on `curveSel` | yes | :767-773 |
| `curveMove(x, y, shift)` | move: during a drag moves the point, during a stroke adds a stroke point and recalculates the curve | no | :704-721 |
| `endDrag()` | release: end of drag; a stroke shorter than 3 points is cancelled (the curve stays as it was, `undo.pop()`) | | :775-781 |
| `cancelSketch()` | Escape during a stroke: the curve stays as it was, `undo.pop()` | | :1620 |
| `curveRemove(k, i)` | double click on a point: the first and last stay (`false`), otherwise `before()` and removal | yes | :787-791 |
| `curveAdd(x, y, shift)` | double click in the wave area: 8 points already exist (`false`), otherwise `before()` and a new point on `curveSel` | yes | :792-800 |
| `setShape(k, name)` | `before()`, curve = `SHAPES[name]()`, `curveSel = k` | yes | :1237 |

A double click in the browser is press, release, press, release, dblclick. So on the page `sketchDown` and `endDrag` run twice
before `curveAdd` (a one-point stroke is cancelled, but `redo` is already cleared), and `curveDown` and `endDrag` run twice before
`curveRemove` (two undo steps with no change). The caller makes these calls: this is how the self-check is built.

### Panels

| Method | What it does | undo | rand | Lines |
|---|---|---|---|---|
| `sliceKindSource(i)` | alt-click on a slice in the source panel: next class in the cycle; if it equals `auto`, then `cls = null`. The kit is NOT picked again | yes | 0 | :1178 |
| `sliceKind(i)` | alt-click in the kit panel: the same and `repickKit(true)` | yes | 1 | :1206 |
| `sliceOff(i)` | shift-click in the kit panel: `off` is toggled, when `off` is set `fav` is cleared, `repickKit(true)` | yes | 1 | :1207 |
| `sliceFav(i)` | double click in the kit panel: `fav` is toggled, when `fav` is set `off` is cleared, `repickKit(true)` | yes | 1 | :1210 |
| `setKitSize(v)` | `before()`, `S.kitSize = v`, `repickKit()` with the same `kitSeed` | yes | 0 | :1215, :1064 |
| `setGenre(g)` | genre chip: `before()` always; if the genre is different, `applyStyle(first style of the genre, false)` | yes | see below | :1222-1223 |
| `setStyle(name)` | style chip: `before()`, `applyStyle(name, false)`. `T.SOURCE` without `srcRhythm`: the button is disabled, `false` | yes | see below | :1224-1226 |
| `hatStep(d)` | `d` = -1 or 1: the neighboring hat figure, cycling through the list `Object.keys(T.HATS)` | yes | 0 | :1228-1231 |
| `freeSteps()` | all `forced` to `null` | yes | 0 | :1230 |

Index `i` is the index in `slices`. In the kit panel the page shows the first 6 slices of each class by descending `score`
(:1198-1201); in the source panel the slice is found by its position in the signal (:1166).

### Other panel controls (no method: `before()`, a write to `S`, `dirtyP()` or `dirtyM()`)

Rule of the slider row `frow` (:1116-1136): `before()` once per gesture, at the moment of the first move of 2 pixels or more;
then a write on every move; the value is clamped to the range and rounded to `step` (`Math.round(v / step) * step`); with shift
the movement is 5 times finer; double click: `before()` and the default value. Rule of the chips (:1144): `before()` on every click,
even when nothing changes. The panel icon (:1081-1098) is the same slider: threshold 4 pixels, travel 160 pixels for the
whole range.

| Control | Field | Range, step, default | Recalculation | Lines |
|---|---|---|---|---|
| sensitivity | `S.sens` | 0..1, 0.55 | `reslice` on release | :1187, :1062 |
| kit size | `S.kitSize` | 3..8, step 1, 8 | `repickKit()` on every move | :1215, :1064 |
| push (groove icon) | `S.push` | 0..2, 1 | P | :1066 |
| rolls | `S.rolls` | 0..1, 0.5 | P | :1233 |
| lane busy | `S.lanes[l].busy` | 0..2, 1 | P | :1240 |
| tempo | `S.bpm` | 60..180, step 1, 92 | P | :1247 |
| tight | `S.tight` | 0..1, 1 | P | :1248 |
| swing | `S.swing` | 0..1, 0.18 | P | :1249, :1068 |
| swing on | `S.swingGrid` | 16 or 8 | P | :1250 |
| bars | `S.bars` | 1, 2, 4 | P | :1251 |
| tempo: locked | `S.tempoLock` | yes, no | no | :1252 |
| lane of the sound panel | `soundLane` (not in the session) | 0..4 | no, but `before()` is called | :1258 |
| pitch | `S.snd[l].pitch` | -12..12, step 1, 0 | P | :1260 |
| decay | `S.snd[l].decay` | 0.1..1, 1 | P | :1261 |
| tone | `S.snd[l].tone` | -1..1, 0 | P | :1262 |
| space | `S.snd[l].space` | 0..1, 0 | M | :1263 |
| tape | `S.tape.amt` | 0..1, 0.6 | P | :1265, :1070 |
| reverse | `S.tape.rev` | 0..1, 0.12 | P | :1266 |
| stutter | `S.tape.rat` | 0..1, 0.12 | P | :1267 |
| pitch spread | `S.tape.pitch` | 0..12, step 1, 0 | P | :1268 |
| tape on | `S.tape.lanes[l]` | toggle | P | :1269 |
| dirt amount | `S.dirt.amt` | 0..1, 0 | M | :1276, :1072 |
| dirt character | `S.dirt.ch` | soft, hard, fold | M | :1277 |
| mix level | `S.lanes[l].db` | -36..6, `Math.round(v * 10) / 10`, 0 | M | :1341-1348 |

P is `dirtyP()` (pattern and sound), M is `dirtyM()` (mix only). For the mix level `before()` is already called on press,
even without movement (:1341).

### Views and reading

| Method | What it does | Lines |
|---|---|---|
| `dirtyP()`, `dirtyM()` | mark: pattern is stale, mix is stale | :340-341 |
| `flush()` | if `dirty`: at 2 (or while there is no view) the main view `M = { pat, pools }` is rebuilt, `famDirty = true`; `dirty = 0` | :343-355 |
| `main()` | `flush()` and the main view `{ pat, pools }`, or `null` before the first source | :312, :346 |
| `tables()` | `T.styleTables(S.style, srcRhythm)` | :332 |
| `viewPat(Rx)` | `{ pat, pools }` for the given `R`, without sound | :336 |
| `view(Rx, fast, cache)` | the full page view `{ pat, stems, mix, pools, fast }` | :335-338 |
| `render(fast)` | `view(R, fast, stemCache)`: the main view with sound | :346, :360 |
| `baseName()` | export name without extension | :969 |
| `exportPlan()` | export contents (see `exportPlan` below) or `null` without a view | :969-995, :1009-1018 |
| `takeText()`, `metaText()` | the caption above the logo and the meta line | :1055-1056 |
| `dump()` | the whole state as plain data (deep copy): `S`, `R`, `sl`, `slices` (id, start, end, auto, cls, off, fav), `srcName`, `srcLength`, `srcRhythm`, `kitSeed`, `family`, lengths of `undo` and `redo`, `curveSel`, `snap`, `hostTempo`, `randCalls` | |

## Pure functions (module export, no session)

Where the prototype is needed, it is the first argument `T`. `M` is `{ pat, pools }`.

| Function | What it does | Lines |
|---|---|---|
| `clamp(v, a, b)`, `cp(o)` | clamp; copy through JSON | :273-274 |
| `snapOn(snap, shift)` | `snap !== 'off' && !shift` | :582 |
| `stepName(s)` | `bar.beat.sixteenth`, counting from one | :583 |
| `simplify(pts, max)` | removes the points with the smallest deviation from the line between their neighbors while there are more than `max`; the ends stay; on a tie the first one | :667-679 |
| `applySketch(T, sketch, bars, snap)` | `sketch = { raw, orig, free }`. A new curve from the stroke (at most 8 points), or `null` if the stroke has fewer than 2 points | :680-699 |
| `dragStart(pts, i, x, y)` | drag state `{ i, lx, ly, rx, ry, snapped }` | :741-742 |
| `dragMove(T, pts, drag, x, y, bars, snap, shift)` | one move: changes `drag` and the point in place. Shift: no snap and 5 times finer. An inner point is kept 0.005 away from its neighbors, the end points move only vertically | :705-711 |
| `removePoint(pts, i)` | remove a point; the end points stay (`false`) | :788-790 |
| `addPoint(T, pts, x, y, bars, snap, shift)` | add a point (in place, with sorting); with 8 points `false`; if there is already a point closer than 0.004 on the line, the new one is shifted 0.005 to the right (for `x >= 0.99` by 0.01 to the left) | :793-798 |
| `SHAPES` | `flat`, `rise`, `fall`, `arc`, `break`, `steps`: functions, each returns a new curve | :1149-1156 |
| `prepareFile(T, ch, rate, SR)` | file channels to mono at rate `SR`: the first 90 s, mean of the channels, linear resample, `T.normalize`. Returns `{ x, cut }`, `cut` = the file is longer than 90 s | :1584-1586, :1589 |
| `sourceName(fileName)` | file name without extension | :1587 |
| `baseName(srcName, S)` | `tupstaps-<name>-<bpm>bpm`; in the name everything except Latin letters and digits is replaced with a hyphen, lower case; an empty name gives `beat` | :969 |
| `fileName(srcName, S)` | `baseName + '.wav'` | :970 |
| `noteMode` | `'pads'`: kit notes and MIDI from C1 in pad order | :976 |
| `outKit(T, M)` | `T.kitMap(M.pools, noteMode)` | :979 |
| `stemLive(M, l)` | the lane is live: its pool has slices and the pattern has hits | :985 |
| `stemLanes(T, S, M)` | numbers of live lanes without mute | :986 |
| `plural(n, w)`, `pct(v)` | `1 bar`, `2 bars`; `Math.round(v * 100) + '%'` | :1008, :1148 |
| `exportPlan(T, srcName, S, M)` | export contents without bytes, see below | :987-995, :1009-1018 |
| `takeText(srcName)` | the source name or `tupstaps` | :1055 |
| `metaText(S, slices)` | `92 bpm · 4 bars · 14 hits` | :1056 |

`exportPlan` returns:
- `base`: the common start of the names;
- `live[l]`: the lane is live (including muted);
- `beat`: `{ name: '<base>.wav', mime }`;
- `stems`: `{ name: '<base>-stems.zip', mime, n, files: [{ name: '<base>-<l+1>-<lane>.wav', mime, lane }] }`, only live
  lanes without mute;
- `kit`: `{ name: '<base>-kit.zip', mime, n, files }`: a file for each kit pad (`name` from `T.kitMap`, `lane`, `note`,
  `slice` = slice id), `<base>.mid` comes last;
- `midi`: `{ name: '<base>.mid', mime }`;
- `tiles`: four tiles `wav`, `stems`, `kit`, `midi` with fields `file` and `sub`: `4 bars · 6.81 s`, `5 lanes · zip`,
  `8 hits + mid`, `102 notes`.

What the page puts into the files: the beat `T.wav24(M.mix.out, SR)` after the full mix; a stem
`T.wav24(T.laneStems(M.stems, S, SR).stems[l], SR)`; a hit `T.wav24(T.renderHit(k.slice, S.snd[k.lane], SR), SR)`; midi
`T.midiFile(T.midiNotes(M.pat, outKit()), S.bpm, baseName())`; zip `T.zipStore(files, new Date())`.

## Order of random numbers

`rnd32() = (rand() * 4294967296) >>> 0` (:275): one `rand` call. The internal generators (`T.rng(kitSeed)` in
`pickKit`, `T.rng(rnd32())` in `randLane`, `soundDice`, `nudge`) are seeded with this number and do not touch the session `rand` any more.

`applyStyle(name, reseed)`, in order:
1. tempo: 1 call, only if not `S.tempoLock` and not `hostTempo`: `S.bpm = Math.round(lo + rand() * (hi - lo))`;
2. `S.skel = rand()`: always 1 call;
3. hat figure: 1 call, only if percs (lane 2) is not locked: `info.hats[Math.floor(rand() * info.hats.length)]`;
4. with `reseed`: 1 call per unlocked lane, in lane order;
5. `makeLitter()`: 8 children, each with 1 call per unlocked lane (first the child, then the lane).

Without locks and flags: 3 + 5 + 40 = 48 with `reseed`, 43 without it.

`pickStyle(avoid)`: if the genre of `avoid` is not `free` and the genre has other styles, 1 call for the comparison with 0.7; then 1 call
for the pick from the list. With `avoid = null` or a style of genre `free` (`loose`, source) there is one call.

| Action | `rand` calls in order |
|---|---|
| `kitDice`, `soundDiceBtn`, `nudge`, `sliceKind`, `sliceOff`, `sliceFav` | 1 |
| `grooveDice` | `pickStyle`, then `applyStyle(.., true)` |
| `dice` | 1 (kit), `pickStyle`, `applyStyle(.., true)`, 1 (sound) |
| `setSource` | 1 (kit), `pickStyle(null)` = 1 (none if the source rhythm is chosen), `applyStyle(.., true)` = 48, 1 (sound) |
| `setGenre` (different genre), `setStyle` | `applyStyle(.., false)` |
| `makeLitter` | 8 per unlocked lane |
| `reslice`, `setKitSize`, `takeChild`, steps, curves, undo | 0 |

`pickStyle` is called before `applyStyle` (it is an argument), and `repickKit(true)` in `dice` is before both.

## Where the logic depended on the DOM or on time, and what replaced it

1. `Math.random` (:275, :1446, :1449, :1450, :1460, :1461) is replaced with the session `rand = T.rng(seed)`. The other
   `Math.random` calls of the page (particles, :828, :838, :867) are not logic and are not ported.
2. The page recalculates the main view `M` in `flush` on the next frame (`requestAnimationFrame`, :342). In the session
   `flush` is called before every read of `M` (`main`, `stepClick`, `stepOn`, `curveDown`, `sketchDown`, `childPattern`,
   `exportPlan`). This equals the page when a frame passes between two user actions. `stepClick` reads
   `stepOn` from this view, so the result of a click depends on how fresh `M` is.
3. The session `M` holds only `pat` and `pools`. The page computes stems and mix in the same `flush` (:346) and finishes the
   full mix 160 ms after the last change (`fullQuality`, :356-362). In the session the sound is computed on request by
   `render(fast)` and `view(...)`. The stem cache `stemCache` is reset in the same places as on the page (:1508, :1522).
4. On the page `reslice` is delayed by 120 ms (`setTimeout`, :1519), which merges frequent calls. In the session the body runs
   at once.
5. Pointer: the page computes pixels (`lp`, :308), geometry (`ix`, `iy`, :578) and hit testing (`hitDot` :630-637,
   `nearCurve` :638-642, `laneAt` :643-649). The session accepts the ready values: lane and step number, curve name and point
   number, coordinates 0..1.
6. The shift and alt keys from the event (`e.shiftKey`, `e.altKey`) became the `shift` argument and separate methods
   (`sliceKind`, `sliceOff`).
7. Blocking undo during a drag (:326-327) reads the session `drag`: `curveDown` sets it and `endDrag` clears it.
8. The `!M` check in the stage press handler (:736) is kept in `stepClick`, `curveDown`, `sketchDown`. A click
   on the lane name has it on the page too, the lock in the mix does not; `toggleLock` does not do it.
9. The disabled source style button (`sb.disabled`, :1226) became a check in `setStyle`.
10. `if (panel === 'slice') buildPanel()` and similar panel rebuilds (:1441, :1452, :1467) are removed: this is drawing.
11. Preview: alt-click on a step (:752-756), click on a slice (:1179, :1208), a held family slot (:1398-1410) are
    sound only. Of the slot only `childView(i)` is left in the session.
12. The `msg(...)` messages and `readout` hints are removed together with the computations needed only for them (:712-713,
    :750, :764, :799, :1474-1475, :1512-1513, :1525).
13. The animations `morph`, `spin`, `rain`, `flash`, `sparkle` are removed (:871-890, :1488).
14. Time in the zip: `T.zipStore(files, new Date())` (:995). `exportPlan` does not make bytes; whoever builds the zip sets the date.
15. Name on drag-and-drop: the page replaces `:` with `-` in the name for `DownloadURL` (:1035). This is a browser
    quirk, it is not in `exportPlan`.
16. File decoding (`decodeBrowser` :1533-1540, the own WAV reader `parseWav` :1541-1565) is not ported:
    `prepareFile` accepts already decoded channels and the rate.
17. Page start: `loadDemo('kitchen')` (:1628). The session does not load a source itself.

## Addition to the prototype

`hostTempo` (parameter of `createSession` and a session property, `false` by default). When `true`, `applyStyle` does not touch
`S.bpm` and does not make the random call for the tempo, as with `S.tempoLock` (:1446). The flag is not part of the undo snapshot. There are no other
differences from the prototype.

## Prototype quirks (kept as they are)

- A press in the wave area starts a stroke and calls `before()`: the `redo` stack is cleared even if the stroke is cancelled later
  (:770, :778). A single click on the wave erases redo.
- A press on a curve point calls `before()` at once: a click without movement leaves an undo step with no change (:740).
- Undo and redo are blocked only during a point drag; during a stroke they work (:326-327).
- Chips call `before()` on every click, even on the already selected value (:1144), and so does the lane chip in the sound panel,
  although it changes only the interface (:1258).
- Alt-click on a slice in the source panel does not pick the kit again (:1178); the same click in the kit panel does (:1206).
- `restore` after `reslice`: if the number of slices changed, the slice flags are not restored, and `S.kit` from the snapshot holds
  the ids of the old slicing (:323). `T.pools` drops only the ids that do not exist.
- `reslice` does not reset locks and undo stacks, `setSource` does (:1503, :1507).
- `setSource` does not reset the whole `S`: `bars`, `sens`, `forced`, `tempoLock`, the mix and the sound stay from the previous
  source (:1498-1514).
- `kitSeed` is not part of undo: after undo `setKitSize` picks the kit with the last seed, not the one that was in the snapshot.
- `takeChild` takes a copy of the whole child, including the rows of the locked lanes as they were when the litter was born (:1414).
- `prepareFile`: for the last sample the interpolation reads the sample beyond the 90 s limit (if there is one), and `|| 0` replaces
  both a missing sample and NaN with zero (:1585).
- `info.swingGrid || 16` (:1447): no style has a `swingGrid` field, so every `applyStyle` returns the swing grid to 16th notes,
  even if 8th notes are selected in the feel panel.

## Not ported (out of scope)

Drawing, sound and transport, hit effects, building the export bytes, file decoding, message texts, the key map
(:1606-1622: D, K, G, S, N, Cmd-Z, Shift-Cmd-Z, Cmd-Y, Escape are `dice`, `kitDice`, `grooveDice`, `soundDiceBtn`,
`nudge`, `doUndo`, `doRedo`, `doRedo`, `cancelSketch`).
