#!/usr/bin/env node
// Golden data generator: runs the prototype (ref/js/dsp.js) on fixed inputs and writes reference data for the C++ tests.
// Usage: node ref/make-golden.mjs --out DIR [--only kind] [--write-lock] [--check-lock]
//   (no lock flag)  generate every stage into DIR (DIR/manifest.json lists the cases)
//   --only kind     run only the stage(s) of this kind (stage file name or kind); the manifest then lists only those cases
//   --write-lock    generate, then write ref/lock/<kind>.json (v8 version + sha256 of every .json/.bin/.f64 file of the kind)
//   --check-lock    do not generate: compare the files already in DIR with ref/lock/<kind>.json
// Deterministic: no clocks, no Math.random. Exit codes: 0 ok, 1 self-check or lock failure, 2 usage.
// Stage interface (ref/README.md): export default { kind, run(ctx) }.
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { loadDsp, checkProto, dspSha, sha256 } from './load-dsp.mjs';
import { makeSource } from './lib/synth.mjs';

const here = path.dirname(fileURLToPath(import.meta.url));
const STAGES_DIR = path.join(here, 'stages');
const LOCK_DIR = path.join(here, 'lock');
const HASHED = new Set(['.json', '.bin', '.f64']);   // .f32 (audio, slice data) is not hashed into the lock

const args = process.argv.slice(2);
const flag = (n) => args.includes(n);
const arg = (n) => { const i = args.indexOf(n); return i >= 0 ? args[i + 1] : null; };
const outDir = arg('--out'), only = arg('--only');
const writeLock = flag('--write-lock'), checkLock = flag('--check-lock');
const usage = () => { console.error('usage: node ref/make-golden.mjs --out DIR [--only kind] [--write-lock | --check-lock]'); process.exit(2); };
if (!outDir || (writeLock && checkLock)) usage();
if (os.endianness() !== 'LE') { console.error('little-endian host required'); process.exit(2); }

const failures = [];
const fail = (msg) => { failures.push(msg); console.error('SELF-CHECK FAILED: ' + msg); };
const NAME_RE = /^[A-Za-z0-9._+-]+$/;
const v8 = process.versions.v8;

/* ---------------- check-lock: no generation ---------------- */
function readManifest() {
  const p = path.join(outDir, 'manifest.json');
  if (!fs.existsSync(p)) { console.error('no manifest.json in ' + outDir + ' (generate first)'); process.exit(2); }
  return JSON.parse(fs.readFileSync(p, 'utf8'));
}
const collectFiles = (files, acc = []) => {
  if (typeof files === 'string') acc.push(files);
  else if (Array.isArray(files)) files.forEach((f) => collectFiles(f, acc));
  else if (files && typeof files === 'object') Object.values(files).forEach((f) => collectFiles(f, acc));
  return acc;
};
// kind -> sorted unique list of hashed files of that kind (from a manifest)
function hashedFilesByKind(manifest) {
  const m = {};
  for (const c of manifest.cases) {
    const set = (m[c.kind] ||= new Set());
    for (const f of collectFiles(c.files)) if (HASHED.has(path.extname(f))) set.add(f);
  }
  return Object.fromEntries(Object.keys(m).sort().map((k) => [k, [...m[k]].sort()]));
}

if (checkLock) {
  const manifest = readManifest();
  let bad = 0;
  if (manifest.dspSha !== dspSha()) { console.error('FAIL lock: ' + outDir + ' was made from another dsp.js (regenerate)'); process.exit(1); }
  const byKind = hashedFilesByKind(manifest);
  for (const kind of Object.keys(byKind)) {
    if (only && kind !== only) continue;
    const lp = path.join(LOCK_DIR, kind + '.json');
    if (!fs.existsSync(lp)) { console.error('FAIL lock ' + kind + ': no ref/lock/' + kind + '.json'); bad++; continue; }
    const lock = JSON.parse(fs.readFileSync(lp, 'utf8'));
    if (lock.v8 !== v8) { console.log('SKIP lock: another node version (' + kind + ': lock v8 ' + lock.v8 + ', current ' + v8 + ')'); continue; }
    const got = {};
    for (const f of byKind[kind]) {
      const fp = path.join(outDir, f);
      got[f] = fs.existsSync(fp) ? sha256(fs.readFileSync(fp)) : 'MISSING';
    }
    const names = new Set([...Object.keys(got), ...Object.keys(lock.files)]);
    const diffs = [];
    for (const f of [...names].sort()) if (got[f] !== lock.files[f]) diffs.push(f + (lock.files[f] === undefined ? ' (not in lock)' : got[f] === undefined ? ' (not generated)' : ''));
    if (diffs.length) { console.error('FAIL lock ' + kind + ': ' + diffs.length + ' file(s) differ: ' + diffs.slice(0, 8).join(', ') + (diffs.length > 8 ? ' ...' : '')); bad++; }
    else console.log('PASS lock ' + kind + ' (' + names.size + ' files)');
  }
  if (only && !byKind[only]) { console.error('FAIL lock: no cases of kind ' + only + ' in the manifest'); bad++; }
  process.exit(bad ? 1 : 0);
}

/* ---------------- generation ---------------- */
checkProto();
const T = loadDsp();
const dsp = dspSha();
const t0 = Date.now();
fs.mkdirSync(outDir, { recursive: true });

const written = new Map();   // file name -> sha256 of its bytes
const cases = [];
let currentStage = null;

const putBytes = (name, buf) => {
  if (typeof name !== 'string' || !NAME_RE.test(name) || name === 'manifest.json') throw new Error('bad file name: ' + name);
  const h = sha256(buf);
  if (written.has(name)) {   // the same file may be written by two stages (a shared input); different bytes are an error
    if (written.get(name) !== h) fail('file ' + name + ' written twice with different bytes (' + currentStage + ')');
    return name;
  }
  written.set(name, h);
  fs.writeFileSync(path.join(outDir, name), buf);
  return name;
};
const asBuf = (typed) => Buffer.from(typed.buffer, typed.byteOffset, typed.byteLength);
const finite = (name, a) => { for (let i = 0; i < a.length; i++) if (!Number.isFinite(a[i])) { fail(name + ': not finite at ' + i); return; } };
const ctx = {
  T, outDir,
  addCase(c) {
    const kind = c.kind ?? (typeof currentStage.kind === 'string' ? currentStage.kind : null);
    if (!kind) throw new Error('addCase: kind is required (stage ' + currentStage.file + ' writes several kinds)');
    if (!c.id || !NAME_RE.test(c.id)) throw new Error('addCase: bad id ' + c.id);
    if (!c.files || !c.params) throw new Error('addCase ' + c.id + ': params and files are required');
    cases.push({ id: c.id, kind, params: c.params, files: c.files, _stage: currentStage.file });
  },
  writeJson: (name, obj) => putBytes(name, Buffer.from(JSON.stringify(obj) + '\n', 'utf8')),
  writeF32(name, arr) { const f = arr instanceof Float32Array ? arr : Float32Array.from(arr); finite(name, f); return putBytes(name, asBuf(f)); },
  writeF64(name, arr) { const f = arr instanceof Float64Array ? arr : Float64Array.from(arr); finite(name, f); return putBytes(name, asBuf(f)); },
  writeBytes: (name, u8) => putBytes(name, Buffer.from(u8.buffer, u8.byteOffset, u8.byteLength)),
  source: (() => {
    const cache = new Map();
    return (name, sr) => {
      const key = name + '@' + sr;
      if (!cache.has(key)) cache.set(key, makeSource(T, name, sr));
      return cache.get(key);   // shared between stages: do not modify .x
    };
  })(),
};

const stageFiles = fs.readdirSync(STAGES_DIR).filter((f) => f.endsWith('.mjs') && !f.startsWith('_')).sort();
const kindsOf = (st) => (Array.isArray(st.kind) ? st.kind : [st.kind]);
const stages = [];
for (const f of stageFiles) {
  const st = (await import(pathToFileURL(path.join(STAGES_DIR, f)).href)).default;
  if (!st || !st.kind || typeof st.run !== 'function') { fail('stage ' + f + ': default export must be { kind, run }'); continue; }
  stages.push({ ...st, file: f.replace(/\.mjs$/, '') });
}
const selected = stages.filter((st) => !only || st.file === only || kindsOf(st).includes(only));
if (only && !selected.length) { console.error('no stage for --only ' + only); process.exit(2); }

for (const st of selected) {
  currentStage = st;
  const t1 = Date.now(), n0 = cases.length;
  await st.run(ctx);
  console.log('stage ' + st.file + ': ' + (cases.length - n0) + ' cases, ' + (Date.now() - t1) + ' ms');
  if (cases.length === n0) fail('stage ' + st.file + ' added no cases');
}

/* ---- self-checks on the case list */
{
  const ids = new Set();
  for (const c of cases) { if (ids.has(c.id)) fail('duplicate case id ' + c.id); ids.add(c.id); }
  const referenced = new Set();
  for (const c of cases) for (const f of collectFiles(c.files)) {
    referenced.add(f);
    if (!written.has(f)) fail('case ' + c.id + ' refers to a file that was not written: ' + f);
  }
  for (const f of written.keys()) if (!referenced.has(f)) fail('file ' + f + ' is not referenced by any case');
  for (const st of selected) for (const k of kindsOf(st)) {
    if (!cases.some((c) => c.kind === k)) fail('stage ' + st.file + ': no cases of kind ' + k);
  }
}

const manifest = { version: 1, node: process.version, v8, dspSha: dsp, cases: cases.map(({ id, kind, params, files }) => ({ id, kind, params, files })) };
fs.writeFileSync(path.join(outDir, 'manifest.json'), JSON.stringify(manifest, null, 1) + '\n');

if (writeLock && !failures.length) {
  fs.mkdirSync(LOCK_DIR, { recursive: true });
  for (const [kind, files] of Object.entries(hashedFilesByKind(manifest))) {
    const lock = { kind, v8, files: Object.fromEntries(files.map((f) => [f, written.get(f)])) };
    fs.writeFileSync(path.join(LOCK_DIR, kind + '.json'), JSON.stringify(lock, null, 1) + '\n');
    console.log('lock ' + kind + ': ' + files.length + ' files');
  }
}
console.log((failures.length ? 'FAIL' : 'OK') + ': ' + cases.length + ' cases, ' + written.size + ' files, ' + (Date.now() - t0) + ' ms');
process.exit(failures.length ? 1 : 0);
