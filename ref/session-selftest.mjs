// Self-check of ref/session.mjs, no golden data. Exit code 0 = all passed, 1 = something failed.
//   node ref/session-selftest.mjs
// Part 1: the session alone (two runs give the same JSON, undo brings S and R back, the count of random calls).
// Part 2: the session against the page itself. The script of proto/index.html is run in node with a stub DOM and
// with Math.random = T.rng(seed), the same actions go to the page (its own functions and event handlers) and to
// the session, and the state has to be the same after every action. Skipped when proto/index.html is not there.
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { loadDsp, sha256 } from './load-dsp.mjs';
import * as SS from './session.mjs';

const here = path.dirname(fileURLToPath(import.meta.url));
const PAGE = path.join(here, '..', 'proto', 'index.html');
const T = loadDsp(), LN = T.LANES, SR = 48000;
const J = o => JSON.stringify(o);
let fails = 0, passes = 0;
function ok(cond, name, note) {
  if (cond) passes++; else fails++;
  if (!cond || process.argv.includes('-v')) console.log((cond ? 'PASS ' : 'FAIL ') + name + (note && !cond ? ': ' + note : ''));
}

// ---------------------------------------------------------------------------------------------------------------
// part 1: the session alone
// ---------------------------------------------------------------------------------------------------------------
function scenario(seed, check) {
  const s = SS.createSession({ T, seed, sr: SR }), log = [];
  s.loadDemo('kitchen');
  log.push(['loadDemo', s.dump()]);
  const acts = [
    ['dice', () => s.dice()], ['kitDice', () => s.kitDice()], ['grooveDice', () => s.grooveDice()],
    ['soundDiceBtn', () => s.soundDiceBtn()], ['nudge', () => s.nudge()], ['takeChild', () => s.takeChild(3)],
  ];
  for (const [name, fn] of acts) {
    const b = J([s.S, s.R]), n = s.undo.length;
    fn();
    const a = J([s.S, s.R]);
    log.push([name, s.dump()]);
    if (!check) continue;
    ok(s.undo.length === n + 1 && s.redo.length === 0, `${name}: one undo step`);
    ok(a !== b, `${name}: changes S or R`);
    s.doUndo();
    ok(J([s.S, s.R]) === b, `${name}: undo brings S and R back`);
    s.doRedo();
    ok(J([s.S, s.R]) === a, `${name}: redo brings them again`);
    ok(s.undo.length === n + 1 && s.redo.length === 0, `${name}: the stacks after undo and redo`);
  }
  s.doUndo(); log.push(['undo', s.dump()]);
  s.doUndo(); log.push(['undo', s.dump()]);
  s.doRedo(); log.push(['redo', s.dump()]);
  log.push(['export', s.exportPlan(), s.metaText(), s.takeText()]);
  return { s, json: J(log) };
}

function part1() {
  const a = scenario(1, true), b = scenario(1, false), c = scenario(2, false);
  ok(a.json === b.json, 'two runs with seed 1 give the same JSON');
  ok(a.json !== c.json, 'seed 2 gives another JSON');
  ok(a.json.length > 100000 && !/NaN|undefined/.test(a.json), 'the JSON is whole');

  // the count of random calls (index.html:1383-1487)
  const s = SS.createSession({ T, seed: 1, sr: SR });
  ok(s.main() === null && s.exportPlan() === null, 'no main view before a source');
  s.loadDemo('kitchen');
  const calls = fn => { const n = s.randCalls; fn(); return s.randCalls - n; };
  ok(s.undo.length === 0 && s.redo.length === 0 && s.family.length === 8, 'a new source: empty undo, eight children');
  ok(calls(() => s.kitDice()) === 1, 'kitDice: 1 random call');
  ok(calls(() => s.soundDiceBtn()) === 1, 'soundDiceBtn: 1 random call');
  ok(calls(() => s.nudge()) === 1, 'nudge: 1 random call');
  ok(calls(() => s.makeLitter()) === 40, 'makeLitter: 40 random calls');
  ok(calls(() => s.applyStyle('boom bap', true)) === 3 + 5 + 40, 'applyStyle with reseed: 48 random calls');
  ok(calls(() => s.applyStyle('boom bap', false)) === 3 + 40, 'applyStyle without reseed: 43 random calls');
  // a locked lane stays
  s.setLock(2, true);
  ok(s.setLock(2, true) === false && s.S.lanes[2].lock, 'setLock twice: the second call changes nothing');
  const r2 = J(s.R[2]), hat = s.S.hat, rolls = s.S.rolls, kit2 = J(s.S.kit[2]), snd2 = J(s.S.snd[2]);
  ok(calls(() => s.dice()) === 1 + 2 + 2 + 4 + 32 + 1, 'dice with the percs locked: 42 random calls');   // kit, pickStyle, bpm and skel, 4 lanes, litter, sound
  ok(J(s.R[2]) === r2 && s.S.hat === hat && s.S.rolls === rolls && J(s.S.kit[2]) === kit2 && J(s.S.snd[2]) === snd2, 'dice leaves a locked lane alone');
  ok(s.family.every(ch => J(ch[2]) === r2), 'the children keep the locked lane');
  s.nudge();
  ok(J(s.R[2]) === r2, 'nudge leaves a locked lane alone');
  s.setLock(2, false);
  // hostTempo: the one addition to the prototype
  s.hostTempo = true; s.S.bpm = 111;
  const n = calls(() => { for (let i = 0; i < 6; i++) s.grooveDice(); });
  ok(s.S.bpm === 111, 'hostTempo: grooveDice does not touch the tempo');
  ok(n === 6 * (2 + 2 + 5 + 40), 'hostTempo: no random call for the tempo');
  s.hostTempo = false; s.S.tempoLock = true;
  ok(calls(() => s.grooveDice()) === 2 + 2 + 5 + 40 && s.S.bpm === 111, 'tempoLock does the same');
  s.S.tempoLock = false;
  ok(calls(() => s.grooveDice()) === 2 + 3 + 5 + 40, 'without both the tempo takes one random call');
  // a step: click = on or off, shift-click = free again
  const M = s.main(), l = 0, st = M.pat.lanes[l].on.findIndex(v => !v), was = s.stepOn(l, st);
  ok(s.stepClick(l, st, true) === false, 'shift-click on a free step changes nothing');
  s.stepClick(l, st, false);
  ok(s.S.forced[l][st] === (was ? 0 : 1) && s.stepOn(l, st) === !was, 'a click turns the step');
  s.stepClick(l, st, true);
  ok(s.S.forced[l][st] === null, 'shift-click frees it');
  // undo keeps 200 steps
  for (let i = 0; i < 205; i++) s.toggleMute(1);
  ok(s.undo.length === 200, 'undo keeps 200 steps');

  // pure functions
  const S0 = T.defaultState();
  ok(SS.baseName('My Loop (2).final', S0) === 'tupstaps-my-loop-2-final-92bpm' && SS.baseName('', S0) === 'tupstaps-beat-92bpm', 'baseName');
  ok(SS.sourceName('a.b.wav') === 'a.b' && SS.takeText('') === 'tupstaps', 'sourceName, takeText');
  ok(SS.metaText({ bpm: 92, bars: 1 }, [1, 2]) === '92 bpm · 1 bar · 2 hits', 'metaText');
  const ch = [Float32Array.from({ length: 1000 }, (v, i) => Math.sin(i / 7) * 0.5), new Float32Array(1000)];
  const f = SS.prepareFile(T, ch, 24000, 48000);
  ok(f.x.length === 2000 && !f.cut && Math.abs(Math.max(...f.x.map(Math.abs)) - 1) < 1e-6, 'prepareFile: length and peak');
  ok(SS.prepareFile(T, [new Float32Array(100 * 1000).fill(0.5)], 1000, 500).x.length === 45000, 'prepareFile: the first 90 s');
  const many = Array.from({ length: 20 }, (v, i) => ({ x: i / 19, y: (i * 7 % 5) / 5 }));
  const sm = SS.simplify(many, 8);
  ok(sm.length === 8 && sm[0].x === 0 && sm[7].x === 1 && many.length === 20, 'simplify keeps 8 dots and both ends');
  const pts = SS.SHAPES.arc();
  ok(SS.removePoint(pts, 0) === false && SS.removePoint(pts, 2) === false && pts.length === 3, 'the first and the last dot stay');
  ok(SS.addPoint(T, pts, 0.5, 0.3, 4, 'beat', false) && pts.length === 4 && pts[2].x === 0.505, 'a new dot sits next to the dot on its line');
  ok(SS.addPoint(T, SS.SHAPES.steps(), 0.6, 0.3, 4, 'beat', false) === false, '8 dots at most');
  const d = SS.dragStart(pts, 1, 0.5, 0.85);
  SS.dragMove(T, pts, d, 0.9, 0.4, 4, 'off', false);
  ok(pts[1].x === pts[2].x - 0.005 && pts[1].y === 0.4, 'a dragged dot stops before its neighbour');
  const sk = SS.applySketch(T, { raw: [{ x: 0.2, y: 0.1 }, { x: 0.4, y: 0.9 }, { x: 0.6, y: 0.2 }], orig: SS.SHAPES.flat(), free: false }, 4, 'beat');
  ok(sk.length <= 8 && sk[0].x === 0 && sk[sk.length - 1].x === 1 && sk.every(p => Math.abs(p.x * 16 - Math.round(p.x * 16)) < 1e-12), 'a stroke with snap lands on beats');
  ok(SS.applySketch(T, { raw: [{ x: 0.2, y: 0.1 }], orig: SS.SHAPES.flat(), free: true }, 4, 'off') === null, 'a stroke of one point is no curve');
}

// ---------------------------------------------------------------------------------------------------------------
// part 2: the page itself, in node
// ---------------------------------------------------------------------------------------------------------------
function loadPage(seed) {
  const lines = fs.readFileSync(PAGE, 'utf8').split('\n');
  const a = lines.findIndex(l => l.trim() === '<script>'), b = lines.findIndex((l, i) => i > a && l.trim() === '</script>');
  if (a < 0 || b < 0) throw new Error('index.html: the script was not found');
  // the names of the page the test reads or calls
  const out = `;return { get S() { return S; }, get R() { return R; }, get slices() { return slices; }, get family() { return family; },
    get kitSeed() { return kitSeed; }, get srcRhythm() { return srcRhythm; }, get srcX() { return srcX; }, get M() { return M; },
    get curveSel() { return curveSel; }, get snap() { return snap; }, set snap(v) { snap = v; }, get drag() { return drag; },
    undo, redoS, dice, kitDice, grooveDice, soundDiceBtn, nudge, doUndo, doRedo, makeLitter, repickKit, applyStyle, loadDemo,
    setSource, reslice, baseName, stemLanes, outKit, XI, XF, openPanel, hitDot, nearCurve, selectCurve, ix, iy, cx, cy,
    geo: { TL, TW, TR, WY0, WY1, LY0, LH } };`;
  const created = [], byId = {}, frames = [], timers = [], winLs = {};
  // An element of the stub DOM: remembers what is set on it and its listeners, answers anything else with another
  // stub. The tags of its innerHTML (with their class and data-* attributes) are real children for querySelector(All).
  const tagsOf = html => [...html.matchAll(/<(\w+)((?:\s+[\w-]+(?:="[^"]*")?)*)\s*>/g)].map(m => {
    const at = Object.fromEntries([...m[2].matchAll(/([\w-]+)(?:="([^"]*)")?/g)].map(q => [q[1], q[2] ?? '']));
    const e = el(m[1]);
    e.className = at.class || ''; e.dataset = Object.fromEntries(Object.keys(at).filter(k => k.startsWith('data-')).map(k => [k.slice(5), at[k]]));
    return e;
  });
  const fits = (e, sel) => sel.split(',').some(q => {
    const m = /^(\w+)?((?:\.[\w-]+)*)((?:\[[^\]]+\])*)$/.exec(q.trim());
    return !!m && (!m[1] || e.tag === m[1]) && m[2].split('.').filter(Boolean).every(c => e.className.split(' ').includes(c))
      && [...m[3].matchAll(/\[data-([\w-]+)(?:="([^"]*)")?\]/g)].every(([, k, v]) => k in e.dataset && (v === undefined || e.dataset[k] === v));
  });
  function el(tag) {
    const store = { tag }, kids = new Map(), ls = {};
    let html = null, tags = [];
    return new Proxy(function () {}, {
      get(_, k) {
        if (k === Symbol.toPrimitive) return () => 0;
        if (k === 'addEventListener') return (t, fn) => { (ls[t] ||= []).push(fn); };
        if (k === 'fire') return (t, e) => { for (const fn of ls[t] || []) fn(e); };
        if (k === 'hears') return t => !!ls[t];
        if (k === 'getBoundingClientRect') return () => ({ left: 0, top: 0, right: 100, bottom: 100, width: 100, height: 100 });
        if (k === 'querySelectorAll' || k === 'querySelector') return sel => {
          const h = typeof store.innerHTML === 'string' ? store.innerHTML : '';
          if (h !== html) { html = h; tags = tagsOf(h); }
          const hit = tags.filter(e => fits(e, sel));
          return k === 'querySelectorAll' ? hit : hit[0] || el('none');
        };
        if (k in store) return store[k];
        if (!kids.has(k)) kids.set(k, el(String(k)));
        return kids.get(k);
      },
      set(_, k, v) { store[k] = v; return true; },
      apply() { return el('()'); },
    });
  }
  const document = { getElementById: id => byId[id] ||= el('#' + id), createElement: tag => { const e = el(tag); created.push(e); return e; }, body: el('body'), fonts: null };
  const window = { TT: T, devicePixelRatio: 1 };
  const r = T.rng(seed), MathX = Object.create(Math);
  MathX.random = () => r();
  let tid = 0;
  const env = {
    window, document, Math: MathX, innerWidth: 1280, innerHeight: 800,
    matchMedia: () => ({ matches: true }),   // reduced motion: no particles, so Math.random is the logic's alone
    addEventListener: (t, fn) => { (winLs[t] ||= []).push(fn); },
    requestAnimationFrame: fn => { frames.push(fn); return frames.length; },
    setTimeout: (fn, ms) => { timers.push({ id: ++tid, fn, ms }); return tid; },
    clearTimeout: id => { const i = timers.findIndex(t => t.id === id); if (i >= 0) timers.splice(i, 1); },
    Path2D: function () { return el('path'); },
  };
  window.matchMedia = env.matchMedia;
  const P = new Function(...Object.keys(env), lines.slice(a + 1, b).join('\n') + out)(...Object.values(env));
  return {
    P, created, $: document.getElementById,
    frame() { for (const fn of frames.splice(0)) if (fn.name === 'flush') fn(); },           // the animation frame after a change
    fire(ms) { for (const t of timers.filter(t => t.ms === ms)) { timers.splice(timers.indexOf(t), 1); t.fn(); } },
    key(key, o) { for (const fn of winLs.keydown) fn({ target: { tagName: 'BODY' }, key, code: 'Key' + key.toUpperCase(), preventDefault() {}, ...o }); },
  };
}

function part2() {
  const seed = 7, pg = loadPage(seed), P = pg.P, s = SS.createSession({ T, seed, sr: SR });
  s.loadDemo('kitchen');                                 // the page did the same at its start (index.html:1628)
  pg.frame();
  const hits = M => M && M.pat.lanes.map(ln => ln.hits.map(h => [h.s, h.t, h.gain, h.slice ? h.slice.id : -1, h.rev, h.rat, h.semis]));
  const stateP = () => ({ S: P.S, R: P.R, sl: P.slices.map(x => [x.cls, x.off, x.fav]), ids: P.slices.map(x => [x.start, x.end, x.auto]), family: P.family,
    kitSeed: P.kitSeed, srcRhythm: P.srcRhythm, undo: sha256(J(P.undo)), redo: sha256(J(P.redoS)), curveSel: P.curveSel, snap: P.snap, hits: hits(P.M),
    base: P.baseName(), tiles: P.XI.map(it => [it.id, it.file(), it.sub()]), stems: P.stemLanes(), kit: P.outKit().map(k => k.name) });
  const stateS = () => { const x = s.exportPlan(); return { S: s.S, R: s.R, sl: s.slices.map(x => [x.cls, x.off, x.fav]), ids: s.slices.map(x => [x.start, x.end, x.auto]), family: s.family,
    kitSeed: s.kitSeed, srcRhythm: s.srcRhythm, undo: sha256(J(s.undo)), redo: sha256(J(s.redo)), curveSel: s.curveSel, snap: s.snap, hits: hits(s.main()),
    base: x.base, tiles: x.tiles.map(t => [t.id, t.file, t.sub]), stems: SS.stemLanes(T, s.S, s.main()), kit: x.kit.files.slice(0, -1).map(k => k.name) }; };
  let prev = '';
  function same(name, mustChange) {
    pg.frame();
    const a = stateP(), b = stateS(), ja = J(a), jb = J(b);
    const diff = Object.keys(a).filter(k => J(a[k]) !== J(b[k]));
    ok(ja === jb, `page = session after ${name}`, 'differs in ' + diff.join(', '));
    if (mustChange) ok(ja !== prev, `${name} changes the page`);
    prev = ja;
  }
  const both = (name, fp, fs2, mustChange = true) => { fp(); fs2(); same(name, mustChange); };
  const G = P.geo, ev = (x, y, o) => ({ button: 0, clientX: x, clientY: y, pointerId: 1, shiftKey: false, altKey: false, ...o });
  const sc = pg.$('sCurve');
  same('loadDemo kitchen', true);

  // the dice, by their keys (index.html:1606-1622)
  both('dice', () => pg.key('d'), () => s.dice());
  both('kit dice', () => pg.key('k'), () => s.kitDice());
  both('groove dice', () => pg.key('g'), () => s.grooveDice());
  both('sound dice', () => pg.key('s'), () => s.soundDiceBtn());
  both('nudge', () => pg.key('n'), () => s.nudge());
  both('undo', () => pg.key('z', { metaKey: true }), () => s.doUndo());
  both('undo 2', () => pg.key('z', { ctrlKey: true }), () => s.doUndo());
  both('redo', () => pg.key('z', { metaKey: true, shiftKey: true }), () => s.doRedo());
  both('redo 2', () => pg.key('y', { metaKey: true }), () => s.doRedo());
  both('redo with nothing to redo', () => pg.key('y', { metaKey: true }), () => s.doRedo(), false);

  // family (index.html:1383-1433)
  both('new litter', () => pg.$('bLitter').onclick(), () => s.makeLitter());
  const slots = pg.created.filter(e => e.className === 'slot');
  ok(slots.length === 8, 'the page has eight slots');
  both('take child 6', () => slots[5].fire('dblclick', {}), () => s.takeChild(5));
  both('take child 6 again', () => slots[5].fire('dblclick', {}), () => s.takeChild(5), false);
  ok(J(hits({ pat: P.M && T.buildPattern(P.S, P.family[1], P.M.pools, T.styleTables(P.S.style, P.srcRhythm)) })) === J(hits({ pat: s.childPattern(1) })) && s.childPattern(5) === null, 'childPattern');

  // lock by the name of a lane, then every dice (index.html:749, 1437-1487)
  const laneY = l => G.LY0 + (l + 0.5) * G.LH, stepX = st => G.TL + (st + 0.5) / P.M.pat.steps * G.TW;
  both('lock taps', () => sc.fire('pointerdown', ev(G.TL - 20, laneY(1))), () => s.toggleLock(1));
  both('lock percs', () => sc.fire('pointerdown', ev(G.TL - 20, laneY(2))), () => s.setLock(2, true));
  both('dice with locks', () => P.dice(), () => s.dice());
  both('kit dice with locks', () => P.kitDice(), () => s.kitDice());
  both('groove dice with locks', () => P.grooveDice(), () => s.grooveDice());
  both('sound dice with locks', () => P.soundDiceBtn(), () => s.soundDiceBtn());
  both('nudge with locks', () => P.nudge(), () => s.nudge());
  both('new litter with locks', () => P.makeLitter(), () => s.makeLitter());
  both('unlock taps', () => sc.fire('pointerdown', ev(G.TL - 20, laneY(1))), () => s.setLock(1, false));

  // steps (index.html:757-765)
  for (const [l, st] of [[0, 1], [0, 0], [1, 4], [2, 7], [3, 33], [4, 63]]) {
    both(`click step ${l}.${st}`, () => sc.fire('pointerdown', ev(stepX(st), laneY(l))), () => s.stepClick(l, st, false));
    both(`click step ${l}.${st} again`, () => sc.fire('pointerdown', ev(stepX(st), laneY(l))), () => s.stepClick(l, st, false));
  }
  both('shift-click a forced step', () => sc.fire('pointerdown', ev(stepX(4), laneY(1), { shiftKey: true })), () => s.stepClick(1, 4, true));
  both('shift-click a free step', () => sc.fire('pointerdown', ev(stepX(5), laneY(1), { shiftKey: true })), () => s.stepClick(1, 5, true), false);
  both('dice keeps the forced steps', () => P.dice(), () => s.dice());

  // curves: drag a dot (index.html:704-715, 739-745)
  const dot = (k, i) => { const p = P.S.curves[k][i]; return [P.cx(p.x), P.cy(p.y)]; };
  function dragDot(name, k, i, dx, dy, o) {
    P.selectCurve(k); s.selectCurve(k);
    const [x, y] = dot(k, i), h = P.hitDot(x, y);
    ok(h && h.k === k && h.i === i, `${name}: the dot is under the pointer`);
    both(name, () => { sc.fire('pointerdown', ev(x, y)); for (let j = 1; j <= 4; j++) sc.fire('pointermove', ev(x + dx * j / 4, y + dy * j / 4, o)); },
      () => { s.curveDown(k, i, P.ix(x), P.iy(y)); for (let j = 1; j <= 4; j++) s.curveMove(P.ix(x + dx * j / 4), P.iy(y + dy * j / 4), !!(o && o.shiftKey)); });
    both(name + ': undo while dragging does nothing', () => pg.key('z', { metaKey: true }), () => s.doUndo(), false);
    both(name + ': release', () => sc.fire('pointerup', ev(x + dx, y + dy)), () => s.endDrag(), false);
  }
  dragDot('drag the first dot of density', 'density', 0, 60, -25);
  both('shape arc on offbeat', () => { P.S.curves.offbeat = SS.SHAPES.arc(); P.selectCurve('offbeat'); }, () => { s.S.curves.offbeat = SS.SHAPES.arc(); s.selectCurve('offbeat'); });
  dragDot('drag the middle dot with snap', 'offbeat', 1, 133, 31);
  dragDot('drag the middle dot far right', 'offbeat', 1, 900, -40);
  dragDot('drag the middle dot far left', 'offbeat', 1, -1200, 300);
  dragDot('drag the middle dot with shift', 'offbeat', 1, 77, 13, { shiftKey: true });
  for (const m of ['16th', 'bar', 'off']) {
    P.snap = m; s.setSnap(m);
    dragDot(`drag the middle dot, snap ${m}`, 'offbeat', 1, -211, 9);
  }
  ok(J(P.S.curves.offbeat) !== J(SS.SHAPES.arc()), 'the drags moved the dot');
  both('undo the drags', () => { P.doUndo(); P.doUndo(); }, () => { s.doUndo(); s.doUndo(); });

  // curves: draw a stroke (index.html:716-721, 767-781), double click (index.html:784-800), Escape (index.html:1620)
  const onCurve = u => { const x = G.TL + u * G.TW; return [x, P.cy(T.evalCurve(P.S.curves[P.curveSel], P.ix(x)))]; };
  function stroke(name, k, us, dys, o, end, shape) {
    P.selectCurve(k); s.selectCurve(k);
    if (shape) { P.S.curves[k] = SS.SHAPES[shape](); s.S.curves[k] = SS.SHAPES[shape](); pg.frame(); }   // no dot under the start of the stroke
    const [x0, y0] = onCurve(us[0]);
    ok(!P.hitDot(x0, y0) && P.nearCurve(x0, y0) === k, `${name}: the stroke starts on the curve, not on a dot`);
    const pts = us.slice(1).map((u, j) => [G.TL + u * G.TW, y0 + dys[j]]);
    both(name, () => { sc.fire('pointerdown', ev(x0, y0, o)); for (const [x, y] of pts) sc.fire('pointermove', ev(x, y, o)); },
      () => { s.sketchDown(P.ix(x0), P.iy(y0), !!(o && o.shiftKey)); for (const [x, y] of pts) s.curveMove(P.ix(x), P.iy(y), !!(o && o.shiftKey)); }, pts.length > 0);
    if (end === 'esc') both(name + ': Escape', () => pg.key('Escape'), () => s.cancelSketch());
    both(name + ': release', () => sc.fire('pointerup', ev(0, 0)), () => s.endDrag(), false);
  }
  for (const m of ['beat', '16th', 'bar', 'off']) {
    P.snap = m; s.setSnap(m);
    stroke(`a stroke on repeat, snap ${m}`, 'repeat', [0.31, 0.36, 0.47, 0.52, 0.66, 0.61], [-30, 22, -41, 8, -15], null, null, 'arc');
    stroke(`a stroke on a curve of 6 dots, snap ${m}`, 'repeat', [0.2, 0.4, 0.45, 0.8, 0.82], [12, -17, 31, -9], null, null, 'break');
  }
  P.snap = 'beat'; s.setSnap('beat');
  stroke('a stroke with shift', 'density', [0.12, 0.2, 0.33, 0.5, 0.9], [14, -33, 40, -8], { shiftKey: true }, null, 'rise');
  stroke('a stroke of two points is undone', 'density', [0.6, 0.63], [5], null, null, 'rise');
  stroke('a stroke, then Escape', 'density', [0.4, 0.5, 0.6, 0.7], [-20, 20, -20], null, 'esc', 'fall');
  stroke('a stroke over the whole width', 'offbeat', [0.02, 0.3, 0.7, 0.999], [30, -30, 12], null, null, 'steps');
  stroke('a stroke between two dots that stay', 'offbeat', [0.275, 0.33, 0.4, 0.475], [-35, 40, -12], { shiftKey: true }, null, 'steps');
  stroke('a stroke from right to left', 'offbeat', [0.8, 0.6, 0.41, 0.2], [-10, 25, -30], null, null, 'flat');
  both('undo a stroke, redo it', () => { P.doUndo(); P.doRedo(); }, () => { s.doUndo(); s.doRedo(); }, false);
  function dbl(name, k, u, dy, o, mustChange) {
    P.selectCurve(k); s.selectCurve(k);
    const [x, y0] = onCurve(u), y = y0 + dy, sh = !!(o && o.shiftKey);
    ok(!P.hitDot(x, y) && P.nearCurve(x, y) === k, `${name}: on the curve, not on a dot`);
    both(name, () => { for (let j = 0; j < 2; j++) { sc.fire('pointerdown', ev(x, y, o)); sc.fire('pointerup', ev(x, y, o)); } sc.fire('dblclick', ev(x, y, o)); },
      () => { for (let j = 0; j < 2; j++) { s.sketchDown(P.ix(x), P.iy(y), sh); s.endDrag(); } s.curveAdd(P.ix(x), P.iy(y), sh); }, mustChange);
  }
  both('shape flat on density', () => { P.S.curves.density = SS.SHAPES.flat(); }, () => { s.S.curves.density = SS.SHAPES.flat(); });
  dbl('double click: a dot', 'density', 0.3, 3);
  dbl('double click: a dot next to it, on the same line', 'density', 0.335, -4);
  dbl('double click with shift: no snap', 'density', 0.71, 2, { shiftKey: true });
  for (const u of [0.11, 0.45, 0.58]) dbl(`double click at ${u}`, 'density', u, 1);
  ok(P.S.curves.density.length === 8, 'density has 8 dots now');
  dbl('double click on a full curve: only the redo is gone', 'density', 0.95, 2, null, false);
  function dblDot(name, k, i, mustChange) {
    P.selectCurve(k); s.selectCurve(k);
    const [x, y] = dot(k, i), h = P.hitDot(x, y);
    ok(h && h.k === k && h.i === i, `${name}: the dot is under the pointer`);
    both(name, () => { for (let j = 0; j < 2; j++) { sc.fire('pointerdown', ev(x, y)); sc.fire('pointerup', ev(x, y)); } sc.fire('dblclick', ev(x, y)); },
      () => { for (let j = 0; j < 2; j++) { s.curveDown(k, i, P.ix(x), P.iy(y)); s.endDrag(); } s.curveRemove(k, i); }, mustChange);
  }
  dblDot('double click on a dot removes it', 'density', 5);
  dblDot('double click on the last dot', 'density', P.S.curves.density.length - 1);

  // panels: genre, style, hats, free steps, shapes (index.html:1144, 1222-1237), the mix rows (index.html:1338-1339)
  const mark = () => pg.created.length;
  function groove() { const m = mark(); P.openPanel('groove'); return pg.created.slice(m); }
  const chip = (row, v) => groove().filter(e => e.className === 'chips')[row].querySelectorAll('button').find(q => q.dataset.v === v);
  for (const g of ['edm', 'edm', 'reggaeton', 'free', 'boom bap']) both(`genre ${g}`, () => chip(0, g).onclick(), () => s.setGenre(g));
  both('style dusty', () => chip(1, 'dusty').onclick(), () => s.setStyle('dusty'));
  both('style dusty again', () => chip(1, 'dusty').onclick(), () => s.setStyle('dusty'));
  both('genre free', () => chip(0, 'free').onclick(), () => s.setGenre('free'));
  const own = chip(1, T.SOURCE);
  ok(own && own.disabled === !P.srcRhythm, 'the chip of the source itself is there');
  both('style: the source itself', () => { const q = chip(1, T.SOURCE); if (!q.disabled) q.onclick(); }, () => s.setStyle(T.SOURCE), !!P.srcRhythm);
  both('genre trap', () => chip(0, 'trap').onclick(), () => s.setGenre('trap'));
  const hats = d => groove().filter(e => e.className === 'chips')[2].querySelectorAll('[data-d]')[d < 0 ? 0 : 2];
  for (const d of [1, 1, -1, -1, -1]) both(`hats ${d}`, () => hats(d).onclick(), () => s.hatStep(d));
  both('hats: the middle button', () => groove().filter(e => e.className === 'chips')[2].querySelectorAll('[data-d]')[1].onclick(), () => s.hatStep(1));
  both('dice with the percs locked keeps the hat', () => P.dice(), () => s.dice());
  both('free steps', () => groove().filter(e => e.className === 'chips')[2].querySelector('.tbtn').onclick(), () => s.freeSteps());
  const shape = (k, n) => groove().filter(e => e.className === 'crow')[['density', 'offbeat', 'repeat'].indexOf(k)].querySelectorAll('[data-s]').find(q => q.dataset.s === n);
  for (const [k, n] of [['density', 'break'], ['repeat', 'steps'], ['offbeat', 'rise'], ['offbeat', 'rise']]) both(`shape ${n} on ${k}`, () => shape(k, n).onclick(), () => s.setShape(k, n));
  const mrow = l => pg.created.filter(e => typeof e.className === 'string' && e.className.startsWith('mrow')).slice(-5)[l];
  both('mute tones', () => mrow(3).querySelector('.gl').onclick(), () => s.toggleMute(3));
  both('lock tones in the mix', () => { const q = mrow(3).querySelector('.lk'); q.onclick({ currentTarget: q }); }, () => s.toggleLock(3));
  both('unlock percs in the mix', () => { const q = mrow(2).querySelector('.lk'); q.onclick({ currentTarget: q }); }, () => s.setLock(2, false));
  both('undo four', () => { for (let j = 0; j < 4; j++) P.doUndo(); }, () => { for (let j = 0; j < 4; j++) s.doUndo(); });
  both('redo three', () => { for (let j = 0; j < 3; j++) P.doRedo(); }, () => { for (let j = 0; j < 3; j++) s.doRedo(); });

  // panels: the kind of a hit, skip, favourite (index.html:1178, 1206-1210), kit size and sensitivity (index.html:1187, 1215)
  function sourceClick(i) {
    const m = mark(); P.openPanel('source');
    const c = pg.created.slice(m).find(e => e.className === 'mini' && e.hears('click')), q = P.slices[i];
    c.fire('click', ev((q.start + q.end) / 2 / P.srcX.length * 384, 10, { altKey: true }));
  }
  for (const i of [0, 3, 3, 3, 3, 3, 5]) both(`alt-click hit ${i} in source`, () => sourceClick(i), () => s.sliceKindSource(i));
  function kitMini(i) {      // the mini of slice i in the kit panel: lane by lane, best first, six a lane (index.html:1198-1201)
    const m = mark(); P.openPanel('slice');
    const cs = pg.created.slice(m).filter(e => e.className === 'mini' && e.hears('dblclick'));
    const order = LN.flatMap(name => P.slices.filter(q => T.classOf(q) === name).sort((x, y) => (y.score || 0) - (x.score || 0)).slice(0, 6));
    ok(cs.length === order.length, 'the kit panel has a mini per hit');
    return cs[order.indexOf(P.slices[i])];
  }
  const shown = () => LN.flatMap(name => P.slices.filter(q => T.classOf(q) === name).sort((x, y) => (y.score || 0) - (x.score || 0)).slice(0, 6)).map(q => q.id);
  const i1 = shown()[0], i2 = shown()[2], i3 = shown()[5];
  both('alt-click a hit in the kit', () => kitMini(i1).fire('click', ev(0, 0, { altKey: true })), () => s.sliceKind(i1));
  both('shift-click a hit in the kit: skip', () => kitMini(i2).fire('click', ev(0, 0, { shiftKey: true })), () => s.sliceOff(i2));
  both('double click a skipped hit: favourite', () => kitMini(i2).fire('dblclick', ev(0, 0)), () => s.sliceFav(i2));
  both('double click a hit: favourite', () => kitMini(i3).fire('dblclick', ev(0, 0)), () => s.sliceFav(i3));
  both('shift-click a favourite: skip', () => kitMini(i3).fire('click', ev(0, 0, { shiftKey: true })), () => s.sliceOff(i3));
  both('shift-click again: not skipped', () => kitMini(i3).fire('click', ev(0, 0, { shiftKey: true })), () => s.sliceOff(i3));
  both('double click again: no longer a favourite', () => kitMini(i2).fire('dblclick', ev(0, 0)), () => s.sliceFav(i2));
  both('undo the slice edits', () => { for (let j = 0; j < 5; j++) P.doUndo(); }, () => { for (let j = 0; j < 5; j++) s.doUndo(); });
  both('redo two of them', () => { P.doRedo(); P.doRedo(); }, () => { s.doRedo(); s.doRedo(); });
  function row(panel, dx) {  // the one slider row of a panel: a drag by dx (index.html:1116-1133), the track is 100 wide here
    const m = mark(); P.openPanel(panel);
    const f = pg.created.slice(m).find(e => e.className === 'frow');
    f.fire('pointerdown', ev(0, 0)); f.fire('pointermove', ev(dx, 0)); f.fire('pointerup', ev(dx, 0));
    pg.fire(120);            // the timer of reslice (index.html:1519)
  }
  both('kit size 5', () => row('slice', -60), () => s.setKitSize(Math.round(P.S.kitSize)));
  ok(s.S.kitSize === 5, 'the kit size is 5');
  both('sensitivity up', () => row('source', 30), () => s.reslice(clampSens(s.S.sens + 30 / 100 * (1 - 0))));
  both('dice after a reslice', () => P.dice(), () => s.dice());
  both('undo over a reslice', () => { P.doUndo(); P.doUndo(); P.doUndo(); }, () => { s.doUndo(); s.doUndo(); s.doUndo(); });
  both('sensitivity down', () => row('source', -55), () => s.reslice(clampSens(s.S.sens + -55 / 100 * (1 - 0))));

  // sources (index.html:1498-1515)
  both('demo junk drawer', () => P.loadDemo('junk drawer'), () => s.loadDemo('junk drawer'));
  both('dice on the new source', () => P.dice(), () => s.dice());
  const x = T.demoSource('kitchen', 44100).x;
  both('a source by setSource', () => P.setSource(x, 'My Loop (2)'), () => s.setSource(x, 'My Loop (2)'));
  ok(s.baseName().startsWith('tupstaps-my-loop-2-') && s.undo.length === 0, 'the name of the export, an empty undo');
  // tempoLock (index.html:1446, 1251)
  both('dice with the tempo locked', () => { P.S.tempoLock = true; P.dice(); P.grooveDice(); }, () => { s.S.tempoLock = true; s.dice(); s.grooveDice(); });
  // the stems and the kit of the export (index.html:987-995), with the bytes on the page side
  const xp = s.exportPlan();
  ok(J(P.stemLanes().map(l => P.XF.stem(l).name)) === J(xp.stems.files.map(f => f.name)), 'the names of the stems');
  const zs = P.XF.stems(), zk = P.XF.kit();
  ok(zs.name === xp.stems.name && zs.n === xp.stems.n && zk.name === xp.kit.name && zk.n === xp.kit.n, 'the names and the counts of the zips');
  ok(P.XF.midi().name === xp.midi.name && P.XF.beat().name === xp.beat.name, 'the names of the beat and the midi');
  both('mute a live lane', () => { P.S.lanes[xp.stems.files[0].lane].mute = true; }, () => { s.S.lanes[xp.stems.files[0].lane].mute = true; s.dirtyM(); });
  ok(s.exportPlan().stems.n === xp.stems.n - 1 && s.exportPlan().live[xp.stems.files[0].lane] === true, 'a muted lane is live but not in the stems');
}
const clampSens = v => SS.clamp(v, 0, 1);

part1();
const n1 = passes + fails;
console.log(`part 1, the session alone: ${n1} checks`);
if (fs.existsSync(PAGE)) { part2(); console.log(`part 2, the session against proto/index.html: ${passes + fails - n1} checks`); }
else console.log('part 2 skipped: no proto/index.html');
console.log(fails ? `FAIL ${fails} of ${passes + fails}` : `PASS ${passes} checks`);
process.exit(fails ? 1 : 0);
