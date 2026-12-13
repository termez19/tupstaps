# kind curve_edit

Stage `ref/stages/curve_edit.mjs`. Editing groove curves with the pointer: stroke, dragging a point, adding, removing, shape buttons.
The reference was captured through `ref/session.mjs` (`applySketch`, `dragMove`, `addPoint`, `removePoint`, `SHAPES` and the session gestures
`sketchDown`/`curveMove`/`endDrag`, `curveDown`, `curveAdd`, `curveRemove`, `setShape`), that is the logic of `index.html:667-800`, `1149-1156`, `1237` in the original browser prototype (not part of this repository).
The comparison is exact: structure and flags verbatim, numbers are the same doubles (any order of operations in C++ must give the same result bit for bit; a tolerance of 1e-12
is enough if the order of operations is the same as in JS). The lock hashes all `.json` files. 59 cases, each with its own id, one file.

General. A curve is an array `[ { x, y } ]`, `x` and `y` in 0..1 (what the page functions `ix` and `iy` return). Curve names: `density`, `offbeat`, `repeat`.
`snap`: `off`, `bar`, `beat`, `16th`. `bars`: number of bars (`S.bars`). `shift`: Shift is held (no snap, movement 5 times finer).
`undoDelta`: how much the undo stack grew during the gesture (0 = no undo step). Session: source kitchen, seed 1; before a case
`S.bars`, the curve, snap and the selected curve are set from the input.

## Case file
`params.op` and `files.case`: `curve_edit.<id>.json`: `{ op, input, result }`, case id `curve_edit-<op>-<name>`.

### op `sketch` (30 cases `curve_edit-sketch-*`)
A stroke into a curve (function `applySketch`, `index.html:680-699`, and the whole gesture).
- `input`: `{ curve, bars, snap, shift, orig, raw }`. `raw`: the stroke points in the order they were sampled, the first one is the press. `orig`: the curve before the stroke.
- `result.applied`: `applySketch({ raw, orig, free: !(snap !== 'off' && !shift) }, bars, snap)`: the new curve (up to 8 points) or `null` if the stroke has fewer than 2 points.
  `raw` is sorted by x inside the function (a stroke from right to left is a normal input). The ends of the result: x = 0 and x = 1.
- `result.final`: the curve after the pointer is released (`sketchDown`, `curveMove` for each next point, `endDrag`). If the stroke has fewer than 3 points, the stroke
  is cancelled: `final` equals `orig` and `undoDelta` is 0 (`index.html:777`). With 3 or more, `final` equals `applied` and `undoDelta` is 1.
  On every `curveMove` the curve is recomputed from `orig`, so `final` depends on Shift at the last move (in the cases Shift is the same for the whole stroke).
- Groups: short strokes (1, 2, 3 points), all four snap values in both directions (`ltr-*`, `rtl-*`, 2 bars), 1 and 4 bars (`b1-*`, `b4-*`), Shift
  (`shift-*`), a stroke over a curve with 8 points and over shapes (`mid8-*`, `mid-steps-16th`), a narrow stroke (`narrow-*`), a full-width stroke (`full-*`),
  extreme y (`edges-y`), a vertical stroke and a zigzag (`vertical`, `zigzag`).

### op `drag` (10 cases `curve_edit-drag-*`)
Dragging point `i` of a curve (`dragStart`, `dragMove`, `index.html:705-711`, `739-745`).
- `input`: `{ curve, bars, snap, orig, i, down: { x, y }, moves: [ { x, y, shift } ] }`. `down` is `curveDown(curve, i, x, y)`, then `curveMove` for each `moves[j]`, then `endDrag`.
- `result`: `{ trace, final, curveSel, undoDelta, dragEnded }`. `trace[j]` after move j: point `i` (`x`, `y`) and the drag state (`rx`, `ry` where the point would be without snap,
  `lx`, `ly` the last pointer position, `snapped`). `final` is the curve after release, `curveSel` = `curve` (`repeat` was selected before the gesture), `undoDelta` 1, `dragEnded` true.
- Rules: an inner point stays within 0.005 of its neighbours, end points move only vertically, Shift: no snap and movement 5 times finer.
  Cases: end points (`first-up`, `last-down`), snap beat, bar, 16th, off, Shift, going past the neighbours on the left and on the right, 1 bar with bar snap on a curve of 8 points.

### op `add` (11 cases `curve_edit-add-*`)
A double click in the wave zone: `curveAdd(x, y, shift)` on the selected curve (`addPoint`, `index.html:792-800`).
- `input`: `{ curve, bars, snap, shift, orig, x, y }`. `result`: `{ ok, final, undoDelta }`. When 8 points already exist: `ok` is false, the curve is unchanged, `undoDelta` is 0 (`ninth-refused`).
- A point closer than 0.004 in x to an existing one is moved 0.005 to the right, or 0.01 to the left when `x >= 0.99`, until the place is free (`too-close`, `too-close-chain`, `snap-onto-dot`, `near-end`, `near-end-0.99`).
  The curve is sorted by x after the add.

### op `remove` (7 cases `curve_edit-remove-*`)
A double click on point `i`: `curveRemove(curve, i)` (`removePoint`, `index.html:787-791`).
- `input`: `{ curve, orig, i }`. `result`: `{ ok, final, undoDelta }`. The first and last points stay: `ok` is false, `undoDelta` is 0.

### op `shapes` (1 case `curve_edit-shapes`)
The shape buttons of the groove panel (`SHAPES`, `index.html:1149-1156`, `setShape`, `1237`): six shapes (`flat`, `rise`, `fall`, `arc`, `break`, `steps`) for three curves.
- `input`: `{ curves, shapes }` (order: curve is the outer loop, shape the inner one). `result`: an array of 18 `{ curve, shape, curveSelBefore, result, curveSel, undoDelta }`.
  `result` is the curve after the button, `curveSel` = `curve`, `undoDelta` 1.

## Out of scope
Pixels and point hit testing (`hitDot`, `nearCurve`, `laneAt`) stay in the UI. A double click in a browser is also a press and release twice
(`sketchDown`+`endDrag` or `curveDown`+`endDrag`): the `add` and `remove` cases do not contain these calls, only `curveAdd` and `curveRemove` themselves are recorded.
