// curve_edit: editing of the groove curves with the pointer, taken from ref/session.mjs (index.html:667-800, 1149-1156,
// 1237). Every case is one gesture: the input (curve, snap, bars, pointer path) and the curve after it, with the undo step
// count. See ref/docs/curve_edit.md.
import { createSession, applySketch, snapOn, cp, SHAPES } from '../session.mjs';

const KEYS = ['density', 'offbeat', 'repeat'];

export default {
  kind: 'curve_edit',
  run(ctx) {
    const T = ctx.T;
    // one session with a source: the gestures need a view (index.html:736); every case sets the curve, bars and snap itself
    const s = createSession({ T, seed: 1, sr: 48000 });
    s.loadDemo('kitchen');
    const R = T.rng(20260101);
    const P = (a) => a.map(([x, y]) => ({ x, y }));
    const round = (v) => Math.round(v * 1e6) / 1e6;    // the inputs are short decimals, not whole 53-bit numbers
    const cl = (v) => Math.min(1, Math.max(0, v));

    // a stroke of n pointer samples from x0 to x1 (x0 > x1 = right to left), a smooth random line, a little noise in x
    function stroke(n, x0, x1, { noise = 0.004, y0 = null } = {}) {
      const out = [];
      let y = y0 === null ? 0.2 + R() * 0.6 : y0, vy = 0;
      for (let i = 0; i < n; i++) {
        const u = n > 1 ? i / (n - 1) : 0;
        vy = vy * 0.7 + (R() - 0.5) * 0.18; y = cl(y + vy);
        out.push({ x: round(cl(x0 + (x1 - x0) * u + (i > 0 && i < n - 1 ? (R() - 0.5) * 2 * noise : 0))), y: round(y) });
      }
      return out;
    }

    const cases = [];     // { id, op, input, result }
    const baseCurve = T.defaultState().curves;     // the three curves of the default style
    const eight = P([[0, 0.3], [0.14, 0.6], [0.27, 0.2], [0.4, 0.8], [0.55, 0.5], [0.7, 0.9], [0.86, 0.4], [1, 0.7]]);

    // ---------- sketch: a raw stroke + snap + the curve before it -> the new curve ----------
    // applied = applySketch(...) (null for fewer than 2 points: index.html:682); final = the curve after the pointer is up
    // (fewer than 3 points: the stroke is undone, index.html:777), undoDelta = growth of the undo stack
    function sketchCase(id, { bars, snap, shift = false, k = 'density', orig, raw }) {
      const input = { curve: k, bars, snap, shift, orig: cp(orig), raw };
      const applied = applySketch(T, { raw: cp(raw), orig: cp(orig), free: !snapOn(snap, shift) }, bars, snap);
      s.S.bars = bars; s.S.curves[k] = cp(orig); s.setSnap(snap); s.selectCurve(k);
      const u0 = s.undo.length;
      s.sketchDown(raw[0].x, raw[0].y, shift);
      for (let i = 1; i < raw.length; i++) s.curveMove(raw[i].x, raw[i].y, shift);
      s.endDrag();
      cases.push({ id: 'sketch-' + id, op: 'sketch', input, result: { applied, final: cp(s.S.curves[k]), undoDelta: s.undo.length - u0 } });
    }
    const arc = SHAPES.arc(), flat = SHAPES.flat(), brk = SHAPES.break(), steps = SHAPES.steps();
    // A: short strokes (fewer than 3 points)
    sketchCase('1pt-off', { bars: 4, snap: 'off', orig: arc, raw: P([[0.4, 0.6]]) });
    sketchCase('2pt-off', { bars: 4, snap: 'off', orig: arc, raw: P([[0.2, 0.7], [0.6, 0.3]]) });
    sketchCase('2pt-beat', { bars: 4, snap: 'beat', orig: flat, raw: P([[0.31, 0.7], [0.72, 0.2]]) });
    sketchCase('3pt-beat', { bars: 2, snap: 'beat', orig: flat, raw: P([[0.1, 0.4], [0.35, 0.9], [0.8, 0.5]]) });
    // B: every snap mode, left to right and right to left, 2 bars, a stroke over an arc
    for (const snap of ['off', 'bar', 'beat', '16th']) {
      sketchCase('ltr-' + snap, { bars: 2, snap, orig: arc, raw: stroke(24, 0.07, 0.93) });
      sketchCase('rtl-' + snap, { bars: 2, snap, orig: arc, raw: stroke(24, 0.93, 0.07) });
    }
    // C: 1 and 4 bars
    for (const bars of [1, 4]) for (const snap of ['bar', 'beat', '16th']) {
      sketchCase('b' + bars + '-' + snap, { bars, snap, k: bars === 1 ? 'offbeat' : 'repeat', orig: bars === 1 ? baseCurve.offbeat : baseCurve.repeat, raw: stroke(20, 0.05, 0.96) });
    }
    // D: shift held (free and fine), snap on
    sketchCase('shift-ltr', { bars: 4, snap: 'beat', shift: true, orig: arc, raw: stroke(18, 0.12, 0.88) });
    sketchCase('shift-rtl', { bars: 4, snap: '16th', shift: true, orig: arc, raw: stroke(18, 0.88, 0.12) });
    // E: a stroke over a part of a curve that has 8 dots already (the dots outside the stroke stay, then simplify), a narrow stroke
    sketchCase('mid8-off', { bars: 4, snap: 'off', orig: eight, raw: stroke(16, 0.3, 0.62) });
    sketchCase('mid8-beat', { bars: 4, snap: 'beat', orig: eight, raw: stroke(16, 0.3, 0.62) });
    sketchCase('mid-steps-16th', { bars: 4, snap: '16th', orig: steps, raw: stroke(16, 0.2, 0.55) });
    sketchCase('narrow-off', { bars: 4, snap: 'off', orig: brk, raw: stroke(8, 0.5, 0.505, { noise: 0 }) });
    sketchCase('narrow-bar', { bars: 4, snap: 'bar', orig: brk, raw: stroke(8, 0.51, 0.52, { noise: 0 }) });
    // F: a stroke over the whole curve (the first and the last dot of the stroke are on 0 and 1)
    sketchCase('full-off', { bars: 4, snap: 'off', orig: brk, raw: stroke(30, 0, 1, { noise: 0 }) });
    sketchCase('full-16th', { bars: 4, snap: '16th', orig: brk, raw: stroke(30, 0, 1, { noise: 0 }) });
    // G: y on the edges of 0..1
    sketchCase('edges-y', { bars: 4, snap: 'beat', orig: flat, raw: P([[0.1, 0], [0.3, 1], [0.5, 0], [0.7, 1], [0.9, 0]]) });
    // H: all samples at one x (a vertical stroke); a stroke that goes back and forth in x
    sketchCase('vertical', { bars: 4, snap: 'off', orig: arc, raw: P([[0.5, 0.1], [0.5, 0.5], [0.5, 0.9], [0.5, 0.3]]) });
    sketchCase('zigzag', { bars: 4, snap: 'beat', orig: arc, raw: P([[0.2, 0.3], [0.6, 0.8], [0.35, 0.2], [0.8, 0.9], [0.45, 0.4], [0.9, 0.6]]) });

    // ---------- drag: a dot is dragged (curveDown, curveMove ..., endDrag) ----------
    // trace[j] = the state after the move j: the dot and the drag state (rx, ry = where the dot is without snap)
    function dragCase(id, { bars = 4, snap, k = 'density', orig, i, down, moves }) {
      const input = { curve: k, bars, snap, orig: cp(orig), i, down, moves };
      s.S.bars = bars; s.S.curves[k] = cp(orig); s.setSnap(snap); s.selectCurve('repeat');
      const u0 = s.undo.length;
      s.curveDown(k, i, down.x, down.y);
      const trace = [];
      for (const m of moves) {
        s.curveMove(m.x, m.y, !!m.shift);
        const d = s.drag, p = s.S.curves[k][i];
        trace.push({ x: p.x, y: p.y, rx: d.rx, ry: d.ry, lx: d.lx, ly: d.ly, snapped: d.snapped });
      }
      s.endDrag();
      cases.push({ id: 'drag-' + id, op: 'drag', input, result: { trace, final: cp(s.S.curves[k]), curveSel: s.curveSel, undoDelta: s.undo.length - u0, dragEnded: s.drag === null } });
    }
    const mv = (x, y, shift = false) => ({ x, y, shift });
    const four = P([[0, 0.3], [0.3, 0.7], [0.62, 0.4], [1, 0.8]]);
    dragCase('first-up', { snap: 'beat', orig: four, i: 0, down: { x: 0.01, y: 0.3 }, moves: [mv(0.2, 0.5), mv(0.3, 0.9), mv(0.3, 1.4)] });
    dragCase('last-down', { snap: 'bar', orig: four, i: 3, down: { x: 0.99, y: 0.8 }, moves: [mv(0.7, 0.6), mv(0.5, 0.2), mv(0.5, -0.3)] });
    dragCase('mid-beat', { snap: 'beat', orig: four, i: 1, down: { x: 0.3, y: 0.7 }, moves: [mv(0.33, 0.68), mv(0.37, 0.6), mv(0.43, 0.55), mv(0.44, 0.55)] });
    dragCase('mid-bar', { snap: 'bar', orig: four, i: 2, down: { x: 0.62, y: 0.4 }, moves: [mv(0.66, 0.45), mv(0.7, 0.5), mv(0.77, 0.52)] });
    dragCase('mid-16th', { snap: '16th', bars: 2, orig: four, i: 1, down: { x: 0.3, y: 0.7 }, moves: [mv(0.312, 0.7), mv(0.34, 0.71), mv(0.371, 0.72), mv(0.4, 0.72)] });
    dragCase('mid-off', { snap: 'off', orig: four, i: 1, down: { x: 0.3, y: 0.7 }, moves: [mv(0.311, 0.66), mv(0.4375, 0.61), mv(0.46, 0.5)] });
    dragCase('mid-shift', { snap: 'beat', orig: four, i: 2, down: { x: 0.62, y: 0.4 }, moves: [mv(0.7, 0.5, true), mv(0.8, 0.6, true), mv(0.9, 0.7, false), mv(0.95, 0.7, true)] });
    dragCase('past-left-neighbour', { snap: 'off', orig: four, i: 2, down: { x: 0.62, y: 0.4 }, moves: [mv(0.5, 0.4), mv(0.2, 0.4), mv(0.05, 0.4)] });
    dragCase('past-right-neighbour', { snap: 'beat', orig: four, i: 1, down: { x: 0.3, y: 0.7 }, moves: [mv(0.5, 0.7), mv(0.8, 0.7), mv(1.0, 0.7)] });
    dragCase('b1-bar-8dots', { snap: 'bar', bars: 1, orig: eight, i: 4, down: { x: 0.55, y: 0.5 }, moves: [mv(0.58, 0.5), mv(0.62, 0.45), mv(0.66, 0.4)] });

    // ---------- add: a double click in the wave zone ----------
    function addCase(id, { bars = 4, snap, shift = false, k = 'density', orig, x, y }) {
      const input = { curve: k, bars, snap, shift, orig: cp(orig), x, y };
      s.S.bars = bars; s.S.curves[k] = cp(orig); s.setSnap(snap); s.selectCurve(k);
      const u0 = s.undo.length;
      const ok = s.curveAdd(x, y, shift);
      cases.push({ id: 'add-' + id, op: 'add', input, result: { ok, final: cp(s.S.curves[k]), undoDelta: s.undo.length - u0 } });
    }
    addCase('off', { snap: 'off', orig: four, x: 0.45, y: 0.9 });
    addCase('beat', { snap: 'beat', orig: four, x: 0.46, y: 0.2 });
    addCase('16th', { snap: '16th', bars: 2, orig: four, x: 0.78, y: 0.55 });
    addCase('shift', { snap: 'beat', shift: true, orig: four, x: 0.46, y: 0.2 });
    addCase('too-close', { snap: 'off', orig: four, x: 0.3015, y: 0.1 });
    addCase('too-close-chain', { snap: 'off', orig: P([[0, 0.3], [0.5, 0.7], [0.505, 0.4], [0.51, 0.2], [1, 0.8]]), x: 0.5, y: 0.9 });
    addCase('snap-onto-dot', { snap: 'beat', orig: four, x: 0.77, y: 0.3 });
    addCase('near-end', { snap: 'off', orig: four, x: 0.995, y: 0.3 });
    addCase('near-end-0.99', { snap: 'off', orig: four, x: 0.99, y: 0.5 });
    addCase('ninth-refused', { snap: 'off', orig: eight, x: 0.5, y: 0.5 });
    addCase('other-curve', { snap: 'bar', k: 'offbeat', orig: baseCurve.offbeat, x: 0.74, y: 0.35 });

    // ---------- remove: a double click on a dot ----------
    function removeCase(id, { k = 'density', orig, i }) {
      const input = { curve: k, orig: cp(orig), i };
      s.S.curves[k] = cp(orig); s.selectCurve('density');
      const u0 = s.undo.length;
      const ok = s.curveRemove(k, i);
      cases.push({ id: 'remove-' + id, op: 'remove', input, result: { ok, final: cp(s.S.curves[k]), undoDelta: s.undo.length - u0 } });
    }
    removeCase('first', { orig: four, i: 0 });
    removeCase('last', { orig: four, i: 3 });
    removeCase('mid-of-3', { orig: SHAPES.arc(), i: 1 });
    removeCase('mid-of-8', { orig: eight, i: 4 });
    removeCase('second-of-6', { k: 'repeat', orig: brk, i: 1 });
    removeCase('last-but-one-of-8', { k: 'offbeat', orig: SHAPES.steps(), i: 6 });
    removeCase('two-dots-first', { orig: flat, i: 0 });

    // ---------- shapes: a shape button of the groove panel for each of the three curves ----------
    {
      const items = [];
      for (const k of KEYS) for (const name of Object.keys(SHAPES)) {
        s.selectCurve(k === 'density' ? 'repeat' : 'density');    // curveSel before the click differs from k
        const before = s.curveSel, u0 = s.undo.length;
        s.setShape(k, name);
        items.push({ curve: k, shape: name, curveSelBefore: before, result: cp(s.S.curves[k]), curveSel: s.curveSel, undoDelta: s.undo.length - u0 });
      }
      cases.push({ id: 'shapes', op: 'shapes', input: { curves: KEYS, shapes: Object.keys(SHAPES) }, result: items });
    }

    for (const c of cases) {
      ctx.addCase({ id: 'curve_edit-' + c.id, params: { op: c.op }, files: { case: ctx.writeJson('curve_edit.' + c.id + '.json', { op: c.op, input: c.input, result: c.result }) } });
    }
  },
};
