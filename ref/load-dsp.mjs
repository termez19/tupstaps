// Loads the prototype engine ref/js/dsp.js into node and returns TT with an extra TT.__int (internal helpers).
// The file on disk is not changed: the text is patched in memory ("G.TT = {" gets __int in front) and run with new Function.
import fs from 'node:fs';
import path from 'node:path';
import crypto from 'node:crypto';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
export const DSP_PATH = path.join(here, 'js', 'dsp.js');
export const PROTO_PATH = path.join(here, '..', 'proto', 'dsp.js');

// internal names of dsp.js (not exported by the prototype itself)
export const INTERNALS = [
  'clamp01', 'fft', 'hann', 'detectOnsets', 'percentile', 'LOWF', 'lowBands', 'BAND', 'LOWB', 'GROW', 'bandEnergy', 'newBands',
  'ACC', 'SOURCE_CURVES', 'prob', 'tightOf', 'LEN', 'fvec', 'dist', 'PERC', 'playInto', 'tilt', 'room', 'biquad', 'bq',
  'NOTE_NAMES', 'GM', 'KIT_HINT',
];

export const sha256 = (buf) => crypto.createHash('sha256').update(buf).digest('hex');

export function dspSha() { return sha256(fs.readFileSync(DSP_PATH)); }

// ref/js/dsp.js must be a byte copy of proto/dsp.js (when proto/ exists); throws otherwise
export function checkProto() {
  if (!fs.existsSync(PROTO_PATH)) return;
  if (dspSha() !== sha256(fs.readFileSync(PROTO_PATH))) throw new Error('ref/js/dsp.js differs from proto/dsp.js (it must be a byte copy)');
}

export function loadDsp() {
  const src = fs.readFileSync(DSP_PATH, 'utf8');
  const mark = 'G.TT = {';
  if (src.split(mark).length !== 2) throw new Error('dsp.js: expected exactly one "' + mark + '"');
  const patched = src.replace(mark, () => 'G.TT = { __int: { ' + INTERNALS.join(', ') + ' },');
  const win = {};   // dsp.js picks `window` when it exists: the engine goes into this object, not into globalThis
  new Function('window', patched)(win);
  if (!win.TT || !win.TT.__int) throw new Error('dsp.js did not export TT');
  return win.TT;
}
