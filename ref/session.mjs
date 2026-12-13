// session: the logic of the prototype page (proto/index.html) without the page. Dice, locks, the family, undo, the
// source, the curve edits and what an export is made of, moved here word for word so that a reference can be recorded
// from it and the C++ Session can be ported against it.
//
// Rules of this file:
// - every function carries the lines of proto/index.html it was taken from ("index.html:NNN");
// - only the DOM, the sound, the drawing and the messages are cut out; nothing is simplified or fixed;
// - Math.random of the page is rand() = T.rng(seed) of the session, in the same call order;
// - the one addition to the prototype is the hostTempo flag (see applyStyle).
// The API and every place where the page depended on the DOM or on time: ref/docs/session-api.md.

// ---------------------------------------------------------------------------------------------------------------
// helpers (index.html:273-274)
// ---------------------------------------------------------------------------------------------------------------
export const clamp = (v, a, b) => v < a ? a : v > b ? b : v;   // index.html:273
export const cp = o => JSON.parse(JSON.stringify(o));          // index.html:274

// ---------------------------------------------------------------------------------------------------------------
// pure: curves (index.html:581-583, 667-699, 705-711, 741-742, 788-798, 1149-1156)
// All x and y here are curve units 0..1: what ix(px) and iy(py) of the page return (index.html:578, both clamp
// to 0..1). The pixel geometry (TL, TW, WY0, WY1) and the hit tests in pixels (hitDot, nearCurve) stay in the UI.
// ---------------------------------------------------------------------------------------------------------------

// index.html:582  const snapOn = e => snap !== 'off' && !(e && e.shiftKey);
export const snapOn = (snap, shift) => snap !== 'off' && !shift;

// index.html:583
export const stepName = s => `${Math.floor(s / 16) + 1}.${Math.floor(s % 16 / 4) + 1}.${s % 4 + 1}`;

// index.html:667-679
export function simplify(pts, max) {
  pts = pts.slice();
  while (pts.length > max) {
    let bi = 1, bd = Infinity;
    for (let i = 1; i < pts.length - 1; i++) {
      const a = pts[i - 1], b = pts[i + 1], u = (pts[i].x - a.x) / ((b.x - a.x) || 1);
      const d = Math.abs(a.y + (b.y - a.y) * u - pts[i].y);
      if (d < bd) { bd = d; bi = i; }
    }
    pts.splice(bi, 1);
  }
  return pts;
}

// index.html:680-699. sketch = { raw: [{x, y}...], orig: the curve before the stroke, free: no snap }.
// Returns the new curve, or null where the page returns early (fewer than 2 raw points: the curve stays sketch.orig).
// As on the page the first and the last point of the result may be the very objects of sketch.orig (their x is set).
export function applySketch(T, sketch, bars, snap) {
  const raw = sketch.raw.slice().sort((a, b) => a.x - b.x);
  if (raw.length < 2) return null;
  let x0 = raw[0].x, x1 = raw[raw.length - 1].x;
  const su = sketch.free ? 0 : T.snapUnit(bars, snap), l0 = su ? Math.round(x0 / su) : 0, l1 = su ? Math.round(x1 / su) : 0;
  if (su) { x0 = l0 * su; x1 = l1 * su; }   // with snap on the new dots sit on the lines between the two ends of the stroke
  const keep = sketch.orig.filter(p => p.x < x0 - 0.01 || p.x > x1 + 0.01);
  const n = clamp(8 - keep.length, 2, 6), add = [], xs = [];
  for (let j = 0; j < n; j++) xs.push(su ? (l0 + Math.round((l1 - l0) * j / (n - 1))) * su : x0 + (x1 - x0) * j / (n - 1));
  for (const x of [...new Set(xs)]) {
    let k = 0; while (k + 1 < raw.length && raw[k + 1].x < x) k++;
    const a = raw[k], b = raw[Math.min(raw.length - 1, k + 1)], u = (x - a.x) / ((b.x - a.x) || 1);
    add.push({ x, y: clamp(a.y + (b.y - a.y) * clamp(u, 0, 1), 0, 1) });
  }
  let pts = keep.concat(add).sort((a, b) => a.x - b.x);
  if (pts[0].x > 0) pts.unshift({ x: 0, y: pts[0].y }); else pts[0].x = 0;
  if (pts[pts.length - 1].x < 1) pts.push({ x: 1, y: pts[pts.length - 1].y }); else pts[pts.length - 1].x = 1;
  return simplify(pts, 8);
}

// index.html:741-742: the drag state at pointerdown on dot i (x, y = ix, iy of the pointer)
export function dragStart(pts, i, x, y) {
  const p = pts[i];
  return { i, lx: x, ly: y, rx: p.x, ry: p.y, snapped: false };
}

// index.html:705-711: one pointermove of a dot drag. Changes drag (rx, ry, lx, ly, snapped) and pts[drag.i] in place,
// as the page does. rx, ry = where the dot would be without snap; the dot itself lands on the nearest line
// (shift: free and fine). The end dots only move up and down.
export function dragMove(T, pts, drag, x, y, bars, snap, shift) {
  const p = pts[drag.i], f = shift ? 0.2 : 1, inner = drag.i > 0 && drag.i < pts.length - 1;
  drag.rx = clamp(drag.rx + (x - drag.lx) * f, 0, 1); drag.ry = clamp(drag.ry + (y - drag.ly) * f, 0, 1);
  drag.lx = x; drag.ly = y;
  drag.snapped = inner && snapOn(snap, shift);
  if (inner) p.x = clamp(drag.snapped ? T.snapX(drag.rx, bars, snap) : drag.rx, pts[drag.i - 1].x + 0.005, pts[drag.i + 1].x - 0.005);
  p.y = drag.ry;
  return pts;
}

// index.html:788-790: double click on dot i. false = the first and the last dot stay (nothing changes).
export function removePoint(pts, i) {
  if (i === 0 || i === pts.length - 1) return false;
  pts.splice(i, 1);
  return true;
}

// index.html:793-798: double click on the wave zone. false = 8 dots at most (nothing changes). Changes pts in place.
export function addPoint(T, pts, x, y, bars, snap, shift) {
  if (pts.length >= 8) return false;
  let nx = snapOn(snap, shift) ? T.snapX(x, bars, snap) : x;
  while (pts.some(q => Math.abs(q.x - nx) < 0.004)) nx += nx < 0.99 ? 0.005 : -0.01;   // a dot is on this line already: sit right next to it
  pts.push({ x: nx, y }); pts.sort((a, b) => a.x - b.x);
  return true;
}

// index.html:1149-1156
export const SHAPES = {
  flat: () => [{ x: 0, y: .5 }, { x: 1, y: .5 }],
  rise: () => [{ x: 0, y: .15 }, { x: 1, y: .9 }],
  fall: () => [{ x: 0, y: .9 }, { x: 1, y: .15 }],
  arc: () => [{ x: 0, y: .2 }, { x: .5, y: .85 }, { x: 1, y: .2 }],
  break: () => [{ x: 0, y: .55 }, { x: .7, y: .6 }, { x: .74, y: .08 }, { x: .86, y: .08 }, { x: .9, y: .95 }, { x: 1, y: .95 }],
  steps: () => [{ x: 0, y: .3 }, { x: .24, y: .3 }, { x: .26, y: .55 }, { x: .49, y: .55 }, { x: .51, y: .75 }, { x: .74, y: .75 }, { x: .76, y: .95 }, { x: 1, y: .95 }],
};

// ---------------------------------------------------------------------------------------------------------------
// pure: a dropped file (index.html:1583-1587)
// ---------------------------------------------------------------------------------------------------------------

// index.html:1584-1586: mono, resampled to the page's rate SR, the first 90 s. ch = the channels (Float32Array each),
// rate = the file's sample rate. cut = "only the first 90 s are used" (index.html:1589).
export function prepareFile(T, ch, rate, SR) {
  const len = Math.min(ch[0].length, Math.round(rate * 90)), k = rate / SR, n = Math.floor(len / k), x = new Float32Array(n);
  for (const d of ch) for (let i = 0; i < n; i++) { const p = i * k, i0 = p | 0, f2 = p - i0; x[i] += ((d[i0] || 0) + ((d[i0 + 1] || 0) - (d[i0] || 0)) * f2) / ch.length; }
  T.normalize(x);
  return { x, cut: ch[0].length > len };
}

// index.html:1587: the name of the source = the file name without its extension
export const sourceName = fileName => fileName.replace(/\.[^.]+$/, '');

// ---------------------------------------------------------------------------------------------------------------
// pure: names and what an export is made of (index.html:969-995, 1008-1018), the meta line (index.html:1053-1057)
// M = { pat, pools } of the main view.
// ---------------------------------------------------------------------------------------------------------------

// index.html:969
export function baseName(srcName, S) { return `tupstaps-${(srcName || 'beat').replace(/[^a-z0-9]+/gi, '-').replace(/^-+|-+$/g, '').toLowerCase()}-${S.bpm}bpm`; }
// index.html:970
export function fileName(srcName, S) { return baseName(srcName, S) + '.wav'; }
// index.html:976: the notes of the kit and the MIDI: C1 and up, pad by pad ('gm' = General MIDI drums, no UI)
export const noteMode = 'pads';
// index.html:979
export function outKit(T, M) { return T.kitMap(M.pools, noteMode); }
// index.html:985
export const stemLive = (M, l) => M.pools[l].length > 0 && M.pat.lanes[l].hits.length > 0;
// index.html:986
export const stemLanes = (T, S, M) => T.LANES.map((n, l) => l).filter(l => stemLive(M, l) && !S.lanes[l].mute);
// index.html:1008
export const plural = (n, w) => `${n} ${w}${n === 1 ? '' : 's'}`;
// index.html:1148
export const pct = v => Math.round(v * 100) + '%';

// index.html:987-995 (XF, zipOf) and 1009-1018 (XI: file and sub of every tile), without the bytes.
// What the bytes are on the page: beat = T.wav24(M.mix.out, SR) after the full quality mix; stem l =
// T.wav24(T.laneStems(M.stems, S, SR).stems[l], SR); hit i = T.wav24(T.renderHit(k.slice, S.snd[k.lane], SR), SR);
// midi = T.midiFile(T.midiNotes(M.pat, outKit()), S.bpm, baseName()); a zip = T.zipStore(files, new Date()).
export function exportPlan(T, srcName, S, M) {
  const LN = T.LANES, base = baseName(srcName, S), kit = outKit(T, M);
  const stem = l => ({ name: `${base}-${l + 1}-${LN[l]}.wav`, mime: 'audio/wav', lane: l });
  const midi = { name: base + '.mid', mime: 'audio/midi' };
  const hit = i => { const k = kit[i]; return { name: k.name, mime: 'audio/wav', lane: k.lane, note: k.note, slice: k.slice.id }; };
  const zipOf = (tag, files) => ({ name: `${base}-${tag}.zip`, mime: 'application/zip', files, n: files.length });
  const lanes = stemLanes(T, S, M);
  const notes = T.midiNotes(M.pat, kit).notes.length;
  return {
    base,
    live: LN.map((n, l) => stemLive(M, l)),
    beat: { name: fileName(srcName, S), mime: 'audio/wav' },
    stems: zipOf('stems', lanes.map(l => stem(l))),
    kit: zipOf('kit', kit.map((k, i) => hit(i)).concat([midi])),
    midi,
    tiles: [
      { id: 'wav', file: fileName(srcName, S), sub: `${plural(S.bars, 'bar')} · ${M.pat.dur.toFixed(2)} s` },
      { id: 'stems', file: `${base}-stems.zip`, sub: `${plural(lanes.length, 'lane')} · zip` },
      { id: 'kit', file: `${base}-kit.zip`, sub: `${plural(kit.length, 'hit')} + mid` },
      { id: 'midi', file: base + '.mid', sub: plural(notes, 'note') },
    ],
  };
}

// index.html:1055: the name over the logo
export const takeText = srcName => srcName || 'tupstaps';
// index.html:1056
export const metaText = (S, slices) => `${S.bpm} bpm · ${S.bars} bar${S.bars > 1 ? 's' : ''} · ${slices.length} hits`;

// ---------------------------------------------------------------------------------------------------------------
// the session
// ---------------------------------------------------------------------------------------------------------------
export function createSession({ T, seed, sr, hostTempo = false }) {
  const LN = T.LANES;                                   // index.html:257
  const SR = sr;                                        // index.html:369 (the page: the rate of its AudioContext, or 48000)

  // Math.random of the page. One generator for the whole session; randCalls counts the calls.
  const rand0 = T.rng(seed);
  let randCalls = 0;
  const rand = () => { randCalls++; return rand0(); };
  const rnd32 = () => (rand() * 4294967296) >>> 0;      // index.html:275

  // ---------- state (index.html:311-316) ----------
  let S = T.defaultState(), R = T.randAll(2), slices = [], srcX = null, srcName = '';
  let M = null;          // main view: { pat, pools } (the page also keeps stems and mix in it: see render())
  let family = [];
  let curveSel = 'density';
  const undo = [], redoS = [];
  let drag = null, sketch = null;                       // index.html:579
  let snap = 'beat';       // where curve dots land: off, bar, beat, 16th (shift while dragging = free and fine); index.html:581

  // index.html:318
  function snapshot() { return JSON.stringify({ S, R, sl: slices.map(s => [s.cls, s.off, s.fav]) }); }
  // index.html:319
  function before() { undo.push(snapshot()); if (undo.length > 200) undo.shift(); redoS.length = 0; }
  // index.html:320-325
  function restore(js) {
    const o = JSON.parse(js);
    S = o.S; R = o.R;
    if (o.sl.length === slices.length) o.sl.forEach(([c, f, v], i) => { slices[i].cls = c; slices[i].off = f; slices[i].fav = !!v; });
    dirtyP();
  }
  // index.html:326. true = something was undone.
  function doUndo() { if (drag) return false; if (!undo.length) return false; redoS.push(snapshot()); restore(undo.pop()); return true; }
  // index.html:327
  function doRedo() { if (drag) return false; if (!redoS.length) return false; undo.push(snapshot()); restore(redoS.pop()); return true; }

  // ---------- engine glue (index.html:330-355) ----------
  let srcRhythm = null, kitSeed = 1;                    // index.html:331
  function tables() { return T.styleTables(S.style, srcRhythm); }   // index.html:332
  let stemCache = [], famDirty = false;                 // index.html:333
  // index.html:335-338. The whole view with the sound (the session itself never calls it: see flush).
  // fast = no room (reverb) yet
  function view(Rx, fast, cache) {
    const pl = T.pools(slices, S), pat = T.buildPattern(S, Rx, pl, tables()), stems = T.renderStems(pat, SR, S, cache);
    return { pat, stems, mix: T.mix(stems, S, SR, fast), pools: pl, fast: !!fast };
  }
  // the first half of view (index.html:336): the pattern and the pools, no sound
  function viewPat(Rx) {
    const pl = T.pools(slices, S), pat = T.buildPattern(S, Rx, pl, tables());
    return { pat, pools: pl };
  }
  let dirty = 0;                                        // index.html:339
  function dirtyP() { dirty = 2; }                      // index.html:340 (the page also asks for an animation frame)
  function dirtyM() { dirty = Math.max(dirty, 1); }     // index.html:341
  // index.html:343-355. The page runs it on the next animation frame after a change; here it runs when M is read
  // (main(), stepClick, takes of the export), so between two actions M is always fresh, as it is on the page when
  // a frame passes between two clicks. Without the sound: M = { pat, pools }; a change of the mix alone (dirty 1)
  // leaves M as it is.
  function flush() {
    if (!dirty) return;
    if (dirty === 2 || !M) M = viewPat(R);
    if (dirty === 2) famDirty = true;
    dirty = 0;
  }
  function main() { flush(); return M; }

  // ---------- curves and steps on the stage (index.html:657, 701-800) ----------
  // index.html:657
  function selectCurve(k) { curveSel = k; }
  // index.html:664: the snap buttons of the legend
  function setSnap(m) { snap = m; }
  // is there a hit on this step right now (whatever put it there: the style, the curves, a roll, a forced step)
  // index.html:734
  function stepOn(l, s) { const ln = M && M.pat.lanes[l]; return !!ln && (!!ln.on[s] || ln.hits.some(q => q.s === s)); }

  // index.html:739-745: pointerdown on dot i of curve k (x, y = ix, iy of the pointer)
  function curveDown(k, i, x, y) {
    flush(); if (!M) return false;                      // index.html:736
    before(); curveSel = k;
    drag = { k, ...dragStart(S.curves[k], i, x, y) };
    return true;
  }
  // index.html:757-765: pointerdown on a step cell. click = the step on or off (it stays that way through every
  // dice); shift-click = free again, the groove decides. Returns false when nothing changes.
  function stepClick(l, s, shift) {
    flush(); if (!M) return false;                      // index.html:736
    if (!(s >= 0 && s < M.pat.steps)) return false;     // index.html:647-648 (laneAt)
    const f = S.forced[l][s], free = f === null || f === undefined;
    if (shift) {
      if (free) return false;
      before(); S.forced[l][s] = null;
    } else { before(); S.forced[l][s] = stepOn(l, s) ? 0 : 1; }
    dirtyP(); return true;
  }
  // index.html:749 (click on the name of a lane) and index.html:1339 (the lock of the mix row): the same change
  function toggleLock(l) { before(); S.lanes[l].lock = !S.lanes[l].lock; dirtyP(); }
  // toggleLock when the lock is not `on` yet; nothing (and no undo step) when it is
  function setLock(l, on) { if (S.lanes[l].lock === !!on) return false; toggleLock(l); return true; }
  // index.html:1338: click on the glyph of a mix row
  function toggleMute(l) { before(); S.lanes[l].mute = !S.lanes[l].mute; dirtyM(); }

  // index.html:767-773: pointerdown on the wave zone, not on a dot: a stroke starts. (On the page a press near
  // another curve only selects it: index.html:768-769, a hit test in pixels, call selectCurve for it.)
  function sketchDown(x, y, shift) {
    flush(); if (!M) return false;                      // index.html:736
    before();
    sketch = { k: curveSel, orig: cp(S.curves[curveSel]), raw: [{ x, y }], free: !snapOn(snap, shift) };
    return true;
  }
  // index.html:704-721: pointermove while a dot is dragged or a stroke is drawn
  function curveMove(x, y, shift) {
    if (drag) {
      dragMove(T, S.curves[drag.k], drag, x, y, S.bars, snap, shift);
      dirtyP(); return;
    }
    if (sketch) {
      sketch.free = !snapOn(snap, shift);
      sketch.raw.push({ x, y });
      S.curves[sketch.k] = sketch.orig;
      const pts = applySketch(T, sketch, S.bars, snap); if (pts) S.curves[sketch.k] = pts;
      dirtyP(); return;
    }
  }
  // index.html:775-781: pointerup, pointercancel
  function endDrag() {
    if (drag) { drag = null; }
    if (sketch) {
      if (sketch.raw.length < 3) { S.curves[sketch.k] = sketch.orig; undo.pop(); }
      sketch = null; dirtyP();
    }
  }
  // index.html:1620: Escape while a stroke is drawn
  function cancelSketch() { if (sketch) { S.curves[sketch.k] = sketch.orig; sketch = null; undo.pop(); dirtyP(); } }
  // index.html:787-791: double click on dot i of curve k. (The two pointerdowns of the double click each started
  // and ended a drag of this dot: curveDown + endDrag, twice, are the caller's.)
  function curveRemove(k, i) {
    const pts = S.curves[k];
    if (i === 0 || i === pts.length - 1) return false;
    before(); removePoint(pts, i); dirtyP(); return true;
  }
  // index.html:792-800: double click on the wave zone. (The pointerdown of this double-click started a sketch of
  // one point: it was already undone in endDrag; sketchDown + endDrag, twice, are the caller's.)
  function curveAdd(x, y, shift) {
    const pts = S.curves[curveSel];
    if (pts.length >= 8) return false;
    before(); addPoint(T, pts, x, y, S.bars, snap, shift); dirtyP(); return true;
  }
  // index.html:1237: a shape button of the groove panel
  function setShape(k, name) { before(); S.curves[k] = SHAPES[name](); selectCurve(k); dirtyP(); }

  // ---------- panels: the controls that do more than set one value (index.html:1178, 1206-1215, 1222-1237) ----------
  // index.html:1178: alt-click on a hit in the source panel: the next kind (the kit is NOT picked again here)
  function sliceKindSource(i) {
    const s = slices[i]; if (!s) return false;          // index.html:1176
    before(); s.cls = LN[(LN.indexOf(T.classOf(s)) + 1) % LN.length]; if (s.cls === s.auto) s.cls = null; dirtyP();
    return true;
  }
  // index.html:1206: alt-click on a hit in the kit panel
  function sliceKind(i) {
    const s = slices[i]; if (!s) return false;
    before(); s.cls = LN[(LN.indexOf(T.classOf(s)) + 1) % LN.length]; if (s.cls === s.auto) s.cls = null; repickKit(true);
    return true;
  }
  // index.html:1207: shift-click on a hit in the kit panel: skip (never in the kit)
  function sliceOff(i) {
    const s = slices[i]; if (!s) return false;
    before(); s.off = !s.off; if (s.off) s.fav = false; repickKit(true);
    return true;
  }
  // index.html:1210: double click on a hit in the kit panel: favourite (always in the kit)
  function sliceFav(i) {
    const s = slices[i]; if (!s) return false;
    before(); s.fav = !s.fav; if (s.fav) s.off = false; repickKit(true);
    return true;
  }
  // index.html:1215 with frow (index.html:1126, 1134): one gesture of the kit size row = before() once, then
  // set for every move. This is the gesture with one move (or the icon's: index.html:1064, there v is rounded first).
  function setKitSize(v) { before(); S.kitSize = v; repickKit(); }
  // index.html:1223: a genre chip (chips call before() on every click: index.html:1144, also when nothing changes)
  function setGenre(v) {
    const cur = genreOf(S.style), inG = g => Object.keys(T.STYLES).filter(n => T.STYLES[n].genre === g).concat(g === 'free' ? [T.SOURCE] : []);   // index.html:1222
    before(); if (v !== cur) { applyStyle(inG(v)[0], false); }
  }
  // index.html:1224: a style chip. The chip of the source's own rhythm is disabled without srcRhythm (index.html:1226).
  function setStyle(v) {
    if (v === T.SOURCE && !srcRhythm) return false;
    before(); applyStyle(v, false); return true;
  }
  // index.html:1231: the < and > of the hats row, d = -1 or 1
  function hatStep(d) {
    const hn = Object.keys(T.HATS);                     // index.html:1228
    before(); S.hat = hn[(hn.indexOf(S.hat) + +d + hn.length) % hn.length]; dirtyP();
  }
  // index.html:1230: "free steps"
  function freeSteps() { before(); S.forced = LN.map(() => new Array(T.MAXSTEPS).fill(null)); dirtyP(); }

  // ---------- family (index.html:1383-1431) ----------
  // index.html:1383-1388
  function makeLitter() {
    family = [];
    for (let i = 0; i < 8; i++) family.push(R.map((lane, l) => S.lanes[l].lock ? lane : T.randLane(T.rng(rnd32()))));
  }
  // index.html:1412-1416: double click on slot i (i = 0..7)
  function takeChild(i) {
    if (!family[i]) return false;
    before(); R = cp(family[i]); family[i] = null;
    dirtyP(); return true;
  }
  // index.html:1420-1422 (drawChild): the pattern a slot draws; null where the slot is empty ("taken") or there is no main view
  function childPattern(i) {
    const ch = family[i];
    flush();
    if (!ch || !M) return null;
    return T.buildPattern(S, ch, M.pools, tables());
  }
  // index.html:1401: what plays while slot i is held (the whole view with the sound, full quality, no cache)
  function childView(i) { return family[i] ? view(family[i], false, null) : null; }

  // ---------- dice and nudge (index.html:1436-1487) ----------
  const lockedOr = (arr, fresh) => arr.map((v, l) => S.lanes[l].lock ? v : fresh(l));   // index.html:1437
  // index.html:1438-1442
  function repickKit(fresh) {
    if (fresh) kitSeed = rnd32();
    S.kit = T.pickKit(slices, S, T.rng(kitSeed), S.kit.map((k, l) => S.lanes[l].lock && k.length ? k : null));
    dirtyP();
  }
  // index.html:1443-1453. hostTempo is the one addition to the prototype: the tempo is the host's, a style does not
  // touch it (the same as tempoLock: the random call for the tempo is not made either).
  function applyStyle(name, reseed) {
    S.style = name;
    const info = T.styleInfo(name, srcRhythm);
    if (!S.tempoLock && !hostTempo) S.bpm = Math.round(info.bpm[0] + rand() * (info.bpm[1] - info.bpm[0]));
    S.swing = info.swing; S.swingGrid = info.swingGrid || 16;   // tight is the player's own setting: a style does not touch it
    S.curves = T.styleCurves(name, srcRhythm);
    S.skel = rand();   // which variant of the style's kick and snare skeleton
    if (!S.lanes[2].lock) { S.hat = info.hats[Math.floor(rand() * info.hats.length)]; S.rolls = info.rolls; }
    if (reseed) R = lockedOr(R, () => T.randLane(T.rng(rnd32())));
    makeLitter(); dirtyP();
  }
  const genreOf = n => T.styleInfo(n, srcRhythm).genre;   // index.html:1454
  // the dice stay in the genre of the current style most of the time and jump to another now and then
  // index.html:1456-1462
  function pickStyle(avoid) {
    const names = Object.keys(T.STYLES).filter(n => n !== 'loose').concat(srcRhythm ? [T.SOURCE] : []);
    let pool = names.filter(n => n !== avoid);
    const g = avoid ? genreOf(avoid) : 'free', same = pool.filter(n => genreOf(n) === g);
    if (g !== 'free' && same.length && rand() < 0.7) pool = same;
    return pool[Math.floor(rand() * pool.length)];
  }
  function kitDice() { before(); repickKit(true); }                               // index.html:1463
  function grooveDice() { before(); applyStyle(pickStyle(S.style), true); }       // index.html:1464
  // index.html:1465-1468
  function soundDice(amt) {
    S.snd = T.soundDice(T.rng(rnd32()), amt, S.snd.map((v, l) => S.lanes[l].lock ? v : null));
    dirtyP();
  }
  function soundDiceBtn() { before(); soundDice(0.8); }                           // index.html:1469
  // index.html:1470-1476
  function dice() {
    before();
    repickKit(true); applyStyle(pickStyle(S.style), true); soundDice(0.6);
  }
  // index.html:1477-1487
  function nudge() {
    before();
    const r = T.rng(rnd32());
    R = R.map((lane, l) => {
      if (S.lanes[l].lock) return lane;
      const o = cp(lane);
      for (const k of T.RK) for (let s = 0; s < T.MAXSTEPS; s++) if (r() < 0.12) o[k][s] = r();
      return o;
    });
    dirtyP();
  }

  // ---------- sources (index.html:1496-1527) ----------
  // one drop = a finished beat: cut, score, pick a kit, pick a style (its own rhythm when the sound has one), shape the sound
  // index.html:1498-1514
  function setSource(x, name) {
    srcX = x; srcName = name;
    S.tape.rat = 0.12;   // a new sound starts with the stutter of a new beat (defaultState)
    slices = T.analyze(x, SR, S.sens);
    srcRhythm = T.sourceRhythm(slices, SR);
    slices.forEach(s => { s.fav = false; });
    S.kit = LN.map(() => []); S.lanes.forEach(L => { L.lock = false; });
    repickKit(true);
    applyStyle(srcRhythm && srcRhythm.fit > 0.6 ? T.SOURCE : pickStyle(null), true);
    soundDice(0.5);
    undo.length = 0; redoS.length = 0;
    stemCache = [];
    M = null; dirtyP(); flush();
  }
  function loadDemo(name) { setSource(T.demoSource(name, SR).x, name + ' demo'); }   // index.html:1515
  // index.html:1517-1527, without the 120 ms timer: the body runs at once. On the page reslice is the end of the
  // sensitivity row (index.html:1187): the row did before() and S.sens = v first (index.html:1126, 1134). With an
  // argument this is that whole gesture; without one only the body of the page's reslice.
  function reslice(sens) {
    if (sens !== undefined) { before(); S.sens = sens; }
    if (!srcX) return;
    slices = T.analyze(srcX, SR, S.sens);
    srcRhythm = T.sourceRhythm(slices, SR); stemCache = [];
    S.kit = LN.map(() => []); repickKit(false);
  }

  // ---------- reading the session ----------
  // the whole main view with the sound, as the page keeps it: index.html:346 (fast, with the stem cache) and
  // index.html:360 (the full mix that follows 160 ms after the last change)
  function render(fast) { return view(R, !!fast, stemCache); }
  // everything that is state, as plain data (a deep copy; the sound of the slices is left out)
  function dump() {
    return cp({
      S, R,
      sl: slices.map(s => [s.cls, s.off, s.fav]),
      slices: slices.map(s => ({ id: s.id, start: s.start, end: s.end, auto: s.auto, cls: s.cls, off: s.off, fav: s.fav })),
      srcName, srcLength: srcX ? srcX.length : 0, srcRhythm, kitSeed, family,
      undo: undo.length, redo: redoS.length, curveSel, snap, hostTempo, randCalls,
    });
  }

  return {
    // state (live objects: S and R are replaced by undo, read them again after every call)
    get S() { return S; }, get R() { return R; }, get slices() { return slices; },
    get srcX() { return srcX; }, get srcName() { return srcName; }, get srcRhythm() { return srcRhythm; },
    get kitSeed() { return kitSeed; }, get family() { return family; },
    get undo() { return undo; }, get redo() { return redoS; },
    get curveSel() { return curveSel; }, get snap() { return snap; },
    get drag() { return drag; }, get sketch() { return sketch; },
    get dirty() { return dirty; }, get famDirty() { return famDirty; }, set famDirty(v) { famDirty = !!v; },
    get hostTempo() { return hostTempo; }, set hostTempo(v) { hostTempo = !!v; },
    get randCalls() { return randCalls; },
    sr: SR,
    // undo
    snapshot, before, restore, doUndo, doRedo,
    // views
    tables, view, viewPat, dirtyP, dirtyM, flush, main, render, stepOn: (l, s) => { flush(); return stepOn(l, s); },
    // the stage
    selectCurve, setSnap, stepClick, toggleLock, setLock, toggleMute,
    curveDown, sketchDown, curveMove, endDrag, cancelSketch, curveRemove, curveAdd, setShape,
    // panels
    sliceKindSource, sliceKind, sliceOff, sliceFav, setKitSize, setGenre, setStyle, hatStep, freeSteps,
    // family
    makeLitter, takeChild, childPattern, childView,
    // dice
    repickKit, applyStyle, genreOf, pickStyle, kitDice, grooveDice, soundDice, soundDiceBtn, dice, nudge,
    // sources
    setSource, loadDemo, reslice,
    // export and meta of the session as it is now
    baseName: () => baseName(srcName, S),
    exportPlan: () => { flush(); return M ? exportPlan(T, srcName, S, M) : null; },
    takeText: () => takeText(srcName),
    metaText: () => metaText(S, slices),
    dump,
  };
}
