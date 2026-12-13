// export: what an export is made of (names of the files, the live lanes, tile counters, the meta line), taken from
// ref/session.mjs (index.html:969-995, 1008-1018, 1055-1056). No sound and no bytes. See ref/docs/export.md.
import { createSession, exportPlan, takeText, metaText, baseName, fileName, sourceName, cp } from '../session.mjs';

const SEED = 1, SR = 48000, SOURCE = ['kitchen', 'kitchen demo'];

// the pattern as plain data: every hit keeps its fields, the slice is its id (null where the hit has none)
const patData = (pat) => ({
  steps: pat.steps, sd: pat.sd, dur: pat.dur,
  lanes: pat.lanes.map((ln) => ({ on: ln.on, rep: ln.rep, hits: ln.hits.map((h) => ({ ...h, slice: h.slice ? h.slice.id : null })) })),
});

export default {
  kind: 'export',
  run(ctx) {
    const T = ctx.T;
    const fresh = () => { const s = createSession({ T, seed: SEED, sr: SR }); s.loadDemo(SOURCE[0]); return s; };

    // one state: S, the pattern, the pools (ids of the slices of every lane), the name of the source and the number of
    // slices (the meta line counts them); result = what the page makes of it
    function stateCase(id, why, s, srcName = s.srcName) {
      const M = s.main(), S = s.S;
      const input = { srcName, sliceCount: s.slices.length, S: cp(S), pat: patData(M.pat), pools: M.pools.map((p) => p.map((q) => q.id)) };
      const plan = exportPlan(T, srcName, S, M);
      const result = { plan, takeText: takeText(srcName), metaText: metaText(S, s.slices) };
      ctx.addCase({
        id: 'export-' + id, params: { state: why, source: SOURCE[0], seed: SEED, sr: SR, srcName, live: plan.live, hits: M.pat.lanes.map((l) => l.hits.length) },
        files: { input: ctx.writeJson('export.' + id + '.input.json', input), result: ctx.writeJson('export.' + id + '.json', result) },
      });
      return { M, plan };
    }

    // 1. the usual state of a fresh source
    stateCase('normal', 'fresh source', fresh());

    // 2. a lane switched off (mute): it stays live, but its stem is not in the zip (index.html:985-986)
    {
      const s = fresh(); s.toggleMute(1);
      const { plan } = stateCase('muted', 'taps muted', s);
      if (!plan.live[1] || plan.stems.files.some((f) => f.lane === 1)) throw new Error('export: muted case does not show a muted lane');
    }

    // 3. a lane without hits: the pool is not empty but every step is forced off, so the lane is not live
    {
      const s = fresh(); s.S.forced[3].fill(0); s.dirtyP();
      const { M, plan } = stateCase('nohits', 'tones: every step forced off', s);
      if (M.pat.lanes[3].hits.length !== 0 || M.pools[3].length === 0 || plan.live[3]) throw new Error('export: nohits case does not show a lane without hits');
    }

    // 4. one bar: "1 bar" in the tile and in the meta line
    {
      const s = fresh(); s.S.bars = 1; s.dirtyP();
      const { M } = stateCase('1bar', 'one bar', s);
      if (M.pat.steps !== 16) throw new Error('export: 1bar case has ' + M.pat.steps + ' steps');
    }

    // 5. a name with spaces and dots (a file name without its last extension, index.html:1587)
    {
      const s = fresh();
      stateCase('name', 'source name with spaces and dots', s, sourceName('My Loop. v2.1 (take 3).final.wav'));
    }

    // names: sourceName, baseName and the beat file name for odd names (empty name = 'beat'); bpm only goes into the name
    {
      const FILES = ['kitchen.wav', 'My Loop v2.1 (take 3).final.mp3', '  spaced out  .wav', 'UPPER_lower-Mixed.WAV', 'a..b...c.wav', 'drums 100%.wav',
        '(((brackets))).flac', 'Бит.wav', 'beat один 2.wav', '---.wav', '.wav', 'noext', 'x.y.z.w', 'ÀÉ-ü.ogg', 'tab\tand\nnewline.wav', 'a_b+c=d.wav'];
      const BPMS = [92, 140];
      const rows = [];
      for (const file of FILES) for (const bpm of BPMS) {
        const src = sourceName(file);
        rows.push({ file, bpm, srcName: src, baseName: baseName(src, { bpm }), fileName: fileName(src, { bpm }), takeText: takeText(src) });
      }
      for (const bpm of BPMS) rows.push({ file: null, bpm, srcName: '', baseName: baseName('', { bpm }), fileName: fileName('', { bpm }), takeText: takeText('') });
      ctx.addCase({ id: 'export-names', params: { files: FILES.length, bpms: BPMS, rows: rows.length }, files: { result: ctx.writeJson('export.names.json', rows) } });
    }
  },
};
