// session: user action scenarios (dice, locks, family, undo, ...) run through the ready module ref/session.mjs.
// The module is the verbatim logic of proto/index.html; this stage only drives it and records the state after each action.
// W4-A checks the C++ Session against these files. See ref/docs/session.md.
import crypto from 'node:crypto';
import { createSession } from '../session.mjs';
import { writeSignal } from '../lib/srcfiles.mjs';

const SR = 48000;
const sha = (buf) => crypto.createHash('sha256').update(buf).digest('hex');

// R (and a family child) is 5 lanes of 9 arrays of 64 numbers (T.RK order); hashed as one Float64 vector, lanes in order, keys in RK order
const flatR = (T, R) => {
  const out = new Float64Array(R.length * T.RK.length * T.MAXSTEPS);
  let p = 0;
  for (const lane of R) for (const k of T.RK) for (let i = 0; i < T.MAXSTEPS; i++) out[p++] = lane[k][i];
  return out;
};
const hashR = (T, R) => sha(Buffer.from(flatR(T, R).buffer));

// scenario actions: [method, ...args]. Methods of the session, plus the stage's own:
//   setSource(name): s.setSource(signal of ctx.source(name, 48000), name + ' demo'), like loadDemo
//   chip(field, value): a chip of the panels (index.html:1144): before(), S[field] = value, dirtyP() (not for tempoLock, :1252)
//   setHostTempo(on): s.hostTempo = on
const A = (m, ...a) => [m, ...a];
const rep = (n, ...act) => Array.from({ length: n }, () => act);

// 200 limit of the undo stack: 205 steps that each take one undo step, then 203 undos (the last 3 find the stack empty)
const overflow = [A('setSource', 'kitchen')];
for (let k = 0; k < 205; k++) overflow.push(k % 41 === 40 ? A('nudge') : A('toggleMute', k % 5));
overflow.push(...rep(203, 'doUndo'));

const SCENARIOS = [
  { id: 'fresh-kitchen-1', source: ['kitchen'], seed: 1, actions: [A('setSource', 'kitchen')] },
  { id: 'dice3', source: ['kitchen'], seed: 2, actions: [A('setSource', 'kitchen'), A('dice'), A('dice'), A('dice')] },
  {
    id: 'locks-dice', source: ['junk drawer', 'kitchen'], seed: 3, actions: [
      A('setSource', 'junk drawer'), A('toggleLock', 0), A('toggleLock', 2), A('dice'), A('dice'),
      A('setLock', 2, false), A('setLock', 2, false), A('dice'), A('toggleLock', 4), A('grooveDice'), A('kitDice'),
      A('setSource', 'kitchen'), A('dice'),   // setSource drops all locks and both stacks
    ],
  },
  {
    id: 'kitdice-fav-off', source: ['kitchen'], seed: 4, actions: [
      A('setSource', 'kitchen'), A('sliceFav', 2), A('kitDice'), A('sliceOff', 4), A('kitDice'),
      A('sliceFav', 4), A('sliceOff', 2), A('sliceFav', 2), A('sliceFav', 2), A('sliceKind', 3), A('setKitSize', 5), A('kitDice'),
      A('toggleLock', 0), A('kitDice'),   // the kit of a locked lane stays
    ],
  },
  { id: 'groove10', source: ['kitchen'], seed: 5, actions: [A('setSource', 'kitchen'), ...rep(10, 'grooveDice')] },
  {
    id: 'sound-dice-lock', source: ['junk drawer'], seed: 6, actions: [
      A('setSource', 'junk drawer'), A('soundDiceBtn'), A('soundDiceBtn'), A('toggleLock', 1), A('toggleLock', 3),
      A('soundDiceBtn'), A('soundDiceBtn'), A('dice'), A('toggleLock', 1), A('soundDiceBtn'),
    ],
  },
  {
    id: 'nudge3', source: ['kitchen'], seed: 7, actions: [
      A('setSource', 'kitchen'), A('nudge'), A('nudge'), A('nudge'), A('toggleLock', 0), A('toggleLock', 3), A('nudge'), A('doUndo'),
    ],
  },
  {
    id: 'take-child', source: ['kitchen'], seed: 8, actions: [
      A('setSource', 'kitchen'), A('takeChild', 0), A('takeChild', 0), A('takeChild', 5), A('takeChild', 7), A('dice'), A('takeChild', 7),
      A('toggleLock', 1), A('grooveDice'), A('takeChild', 2), A('takeChild', 2), A('doUndo'), A('doUndo'), A('doRedo'),
    ],
  },
  {
    id: 'undo-redo', source: ['kitchen'], seed: 9, actions: [
      A('doUndo'), A('doRedo'), A('setSource', 'kitchen'), A('dice'), A('nudge'), A('kitDice'), A('doUndo'), A('doUndo'), A('doRedo'),
      A('grooveDice'), A('doRedo'), A('doUndo'), A('doUndo'), A('doUndo'), A('doUndo'), A('doRedo'), A('doRedo'),
      A('takeChild', 3), A('soundDiceBtn'), A('doUndo'), A('doRedo'), A('toggleMute', 1), A('toggleLock', 2), A('doUndo'), A('doUndo'),
    ],
  },
  { id: 'undo-overflow-200', source: ['kitchen'], seed: 10, actions: overflow },
  {
    id: 'reslice', source: ['kitchen'], seed: 11, actions: [
      A('setSource', 'kitchen'), A('sliceKind', 3), A('sliceOff', 5), A('sliceFav', 1), A('setLock', 1, true),
      A('reslice', 0.3), A('reslice', 0.8), A('doUndo'), A('doUndo'), A('doRedo'), A('reslice'), A('setKitSize', 6), A('reslice', 0.55),
    ],
  },
  {
    id: 'tempo', source: ['kitchen'], seed: 12, actions: [
      A('setSource', 'kitchen'), A('chip', 'tempoLock', true), A('grooveDice'), A('dice'), A('chip', 'tempoLock', false), A('grooveDice'),
      A('setHostTempo', true), A('grooveDice'), A('dice'), A('chip', 'tempoLock', true), A('grooveDice'), A('setHostTempo', false), A('grooveDice'),
      A('chip', 'tempoLock', false), A('setHostTempo', true), A('setStyle', 'house'), A('setGenre', 'edm'), A('setHostTempo', false), A('setStyle', 'trap'),
    ],
  },
  {
    id: 'forced-steps', source: ['junk drawer'], seed: 13, actions: [
      A('setSource', 'junk drawer'), A('stepClick', 0, 0), A('stepClick', 0, 4), A('stepClick', 1, 4), A('stepClick', 2, 3),
      A('stepClick', 2, 3, true), A('stepClick', 2, 3, true), A('stepClick', 3, 17), A('stepClick', 0, 0), A('stepClick', 0, 0, true),
      A('stepClick', 4, 63), A('stepClick', 0, 200), A('doUndo'), A('doUndo'), A('freeSteps'), A('doUndo'), A('stepClick', 1, 8), A('grooveDice'),
    ],
  },
  {
    id: 'slice-class', source: ['kitchen'], seed: 14, actions: [
      A('setSource', 'kitchen'), ...rep(5, 'sliceKindSource', 2), A('sliceKind', 3), A('sliceKind', 3), A('sliceKindSource', 3),
      A('doUndo'), A('doUndo'), A('sliceKind', 6), A('sliceOff', 6), A('sliceKindSource', 6), A('doUndo'),
    ],
  },
  {
    // the source with a clear rhythm (fit > 0.6: style "the source itself", 50 random calls in setSource), hostTempo from the start
    id: 'panels-source-rhythm', source: ['tempo100'], seed: 15, hostTempo: true, actions: [
      A('setSource', 'tempo100'), A('setStyle', 'the source itself'), A('setGenre', 'trap'), A('setStyle', 'the source itself'), A('hatStep', 1), A('hatStep', 1),
      A('hatStep', -1), A('setKitSize', 4), A('chip', 'bars', 2), A('chip', 'swingGrid', 8), A('grooveDice'), A('setGenre', 'free'), A('setGenre', 'free'),
      A('dice'), A('doUndo'), A('doUndo'), A('doUndo'),
    ],
  },
];

function runScenario(ctx, sc) {
  const T = ctx.T;
  const s = createSession({ T, seed: sc.seed, sr: SR, hostTempo: !!sc.hostTempo });
  const steps = [];
  let lastSrc = null;
  sc.actions.forEach(([m, ...a], i) => {
    let ret;
    if (m === 'setSource') ret = s.setSource(ctx.source(a[0], SR).x, a[0] + ' demo');
    else if (m === 'chip') { s.before(); s.S[a[0]] = a[1]; if (a[0] !== 'tempoLock') s.dirtyP(); }
    else if (m === 'setHostTempo') s.hostTempo = a[0];
    else if (typeof s[m] === 'function') ret = s[m](...a);
    else throw new Error('session scenario ' + sc.id + ': unknown action ' + m);
    const d = s.dump();
    const step = {
      i, m, a,
      ret: typeof ret === 'boolean' || typeof ret === 'number' || typeof ret === 'string' ? ret : null,
      S: d.S,
      Rsha: hashR(T, s.R),
      kit: d.S.kit,
      kitSeed: d.kitSeed,
      sl: d.sl,
      family: s.family.map((c) => (c ? hashR(T, c) : null)),
      undo: d.undo, redo: d.redo,
      randCalls: d.randCalls,
      hostTempo: d.hostTempo,
    };
    // slices and the source rhythm change only in setSource and reslice: written when they differ from the previous step
    const src = JSON.stringify({ slices: d.slices, srcRhythm: d.srcRhythm, srcName: d.srcName, srcLength: d.srcLength });
    if (src !== lastSrc) { step.src = JSON.parse(src); lastSrc = src; }
    steps.push(step);
  });
  return { steps, R: flatR(T, s.R) };
}

export default {
  kind: 'session',
  run(ctx) {
    for (const sc of SCENARIOS) {
      const files = { src: writeSignal(ctx, sc.source[0], SR) };
      if (sc.source[1]) files.src2 = writeSignal(ctx, sc.source[1], SR);
      const res = runScenario(ctx, sc);
      const input = { id: sc.id, seed: sc.seed, sr: SR, hostTempo: !!sc.hostTempo, sources: sc.source, actions: sc.actions };
      files.input = ctx.writeJson('session.' + sc.id + '.input.json', input);
      files.result = ctx.writeJson('session.' + sc.id + '.json', { steps: res.steps });
      files.R = ctx.writeF64('session.' + sc.id + '.R.f64', res.R);
      ctx.addCase({
        id: 'session-' + sc.id,
        params: { scenario: sc.id, seed: sc.seed, sr: SR, hostTempo: !!sc.hostTempo, sources: sc.source, steps: sc.actions.length },
        files,
      });
    }
  },
};
