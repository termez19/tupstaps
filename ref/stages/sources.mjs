// sources: input signals of the analysis and render stages. kind demo = prototype demoSource, kind source = synthetic.
// See ref/docs/sources.md.
import { writeSignal } from '../lib/srcfiles.mjs';
import { slug } from '../lib/synth.mjs';

const DEMO = [['kitchen', 48000], ['junk drawer', 48000], ['kitchen', 44100]];
const SYNTH = [['impulses', 48000], ['tempo100', 48000]];

export default {
  kind: ['demo', 'source'],
  run(ctx) {
    for (const [kind, list] of [['demo', DEMO], ['source', SYNTH]]) {
      for (const [name, sr] of list) {
        const s = ctx.source(name, sr), id = kind + '-' + slug(name) + '-' + sr;
        const signal = writeSignal(ctx, name, sr);
        const truth = ctx.writeJson('src.' + slug(name) + '.' + sr + '.truth.json', { name, sr, length: s.x.length, meta: s.meta, truth: s.truth });
        ctx.addCase({ id, kind, params: { name, sr, length: s.x.length }, files: { signal, truth } });
      }
    }
  },
};
